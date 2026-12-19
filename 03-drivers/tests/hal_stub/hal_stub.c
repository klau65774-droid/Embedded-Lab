#include "hal_bus_port.h"
#include "mock_bme280.h"
#include "mock_w25q.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

/* One virtual board. The shared GPIO bank uses bit 2 for active-low CS. */
enum { STUB_CS = 4 };
typedef struct {
    HAL_StatusTypeDef status;
    unsigned remaining;
} injection_t;

static mock_bme_t bme;
static mock_w25q_t flash_model;
static hal_i2c_bus_t i2c_bus;
static hal_spi_bus_t spi_bus;
static injection_t i2c_fault, spi_fault;
static uint32_t error_flags;
static unsigned init_count, od_count, i2c_calls;
static uint8_t command_bytes[4];
static size_t command_len;
static bool selected;

static void setup(uint8_t address)
{
    i2c_bus = mock_bme_init(&bme);
    bme.addr7 = address;
    spi_bus = mock_flash_init(&flash_model, 0x17);
    i2c_fault = spi_fault = (injection_t){HAL_OK, 0};
    init_count = od_count = i2c_calls = 0;
    command_len = 0;
    selected = false;
}

static HAL_StatusTypeDef take(injection_t *fault)
{
    if (!fault->remaining) return HAL_OK;
    if (fault->remaining != UINT_MAX) --fault->remaining;
    return fault->status;
}

uint32_t HAL_GetTick(void) { return flash_model.now; }
void HAL_Delay(uint32_t ms)
{
    spi_bus.delay_ms(spi_bus.ctx, ms);
    i2c_bus.delay_ms(i2c_bus.ctx, ms);
}

HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h)
{
    assert(h);
    ++init_count;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h)
{
    assert(h);
    return HAL_OK;
}

uint32_t HAL_I2C_GetError(I2C_HandleTypeDef *h)
{
    assert(h);
    return error_flags;
}

static HAL_StatusTypeDef mem_access(I2C_HandleTypeDef *h, uint16_t addr, uint16_t reg,
                                    uint16_t width, uint8_t *data, uint16_t n,
                                    uint32_t ms, bool read)
{
    assert(h && !(addr & 1u) && addr <= 0xfe && reg <= 255 && width == 1);
    assert(data && n && ms == BUS_MS);
    ++i2c_calls;
    error_flags = 0;
    HAL_StatusTypeDef fault = take(&i2c_fault);
    if (fault != HAL_OK) return fault;
    int rc = i2c_bus.transfer(i2c_bus.ctx, (uint8_t)(addr >> 1), (uint8_t)reg,
                              read, data, n, ms);
    if (rc == BUS_NACK) error_flags = HAL_I2C_ERROR_AF;
    if (rc == BUS_TIMEOUT) return HAL_TIMEOUT;
    return rc == BUS_OK ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t addr, uint16_t reg,
                                   uint16_t width, uint8_t *data, uint16_t n, uint32_t ms)
{
    return mem_access(h, addr, reg, width, data, n, ms, true);
}

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t addr, uint16_t reg,
                                    uint16_t width, uint8_t *data, uint16_t n, uint32_t ms)
{
    return mem_access(h, addr, reg, width, data, n, ms, false);
}

void HAL_GPIO_Init(GPIO_TypeDef *p, GPIO_InitTypeDef *io)
{
    assert(p && io->Mode == GPIO_MODE_OUTPUT_OD);
    ++od_count;
}
void HAL_GPIO_DeInit(GPIO_TypeDef *p, uint32_t pin) { assert(p && pin); }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin)
{
    return p->levels & pin ? GPIO_PIN_SET : GPIO_PIN_RESET;
}
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState value)
{
    if (pin == STUB_CS) {
        if (!spi_bus.ctx) setup(0x77);
        selected = value == GPIO_PIN_RESET;
        command_len = 0;
    }
    if (value) p->levels |= pin;
    else p->levels &= (uint16_t)~pin;
}

/* The HAL splits a CS interval into command and optional payload calls. */
static HAL_StatusTypeDef exchange(const uint8_t *tx, uint8_t *rx, size_t n, uint32_t ms)
{
    int rc = spi_bus.transaction(spi_bus.ctx, command_bytes, command_len, tx, rx, n, ms);
    command_len = 0;
    return rc == BUS_OK ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *data, uint16_t n, uint32_t ms)
{
    assert(selected && data && n && ms == BUS_MS);
    ++h->calls;
    HAL_StatusTypeDef fault = take(&spi_fault);
    if (fault != HAL_OK) return fault;
    if (command_len) return exchange(data, NULL, n, ms);
    if (n > sizeof command_bytes) return HAL_ERROR;
    memcpy(command_bytes, data, n);
    command_len = n;
    if (*data == 0x06 || *data == 0x20) return exchange(NULL, NULL, 0, ms);
    return HAL_OK;
}

HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *data, uint16_t n, uint32_t ms)
{
    assert(h && selected && command_len && data && n && ms == BUS_MS);
    return exchange(NULL, data, n, ms);
}

static void check_record(logger_t *l, uint32_t seq, uint32_t ts, int16_t temp)
{
    log_record_t r;
    assert(log_read(&l->log, (seq - 1) * LOG_SIZE, &r) == SLOT_VALID);
    assert(r.seq == seq && r.timestamp_s == ts && r.temp_c_x100 == temp && r.flags == 0);
}

static void busy_test(logger_t *l, GPIO_TypeDef *gpio)
{
    unsigned calls = i2c_calls, resets = init_count;
    gpio->levels &= (uint16_t)~2u;
    i2c_fault = (injection_t){HAL_BUSY, 1};
    assert(logger_sample(l, 200) == LOG_OK);
    assert(init_count == resets + 1 && i2c_calls == calls + 4);
    assert(l->log.next_seq == 21 && flash_model.programs == 20);
    check_record(l, 20, 200, -1264);
    puts("PASS HAL_BUSY once: clear=1 retry=1 seq=20 committed once");

    calls = i2c_calls;
    resets = init_count;
    gpio->levels &= (uint16_t)~2u;
    i2c_fault = (injection_t){HAL_BUSY, UINT_MAX};
    assert(logger_sample(l, 201) == BUS_BUSY);
    assert(i2c_calls == calls + 2 && init_count == resets + 1);
    assert(l->log.next_seq == 21 && flash_model.programs == 20);
    puts("PASS HAL_BUSY persistent: BUS_BUSY attempts=2 clear=1 no append");
    i2c_fault = (injection_t){HAL_ERROR, 1};
    assert(logger_sample(l, 202) == BUS_IO && init_count == resets + 1);
    i2c_fault = (injection_t){HAL_TIMEOUT, 1};
    assert(logger_sample(l, 203) == BUS_TIMEOUT && init_count == resets + 1);
    assert(l->log.next_seq == 21 && flash_model.programs == 20);
    puts("PASS HAL_ERROR and HAL_TIMEOUT no BUSY retry or append");
}

void hal_stub_test(void)
{
    setup(0x76);
    GPIO_TypeDef gpio = {1};
    I2C_TypeDef regs = {.SR2 = I2C_SR2_MSL};
    I2C_HandleTypeDef i2c = {&regs};
    SPI_HandleTypeDef spi = {0};
    board_bus_t pins = {&i2c, &spi, &gpio, &gpio, &gpio, 1, 2, STUB_CS};
    logger_t logger;
    assert(logger_start(&logger, &pins, 0x77, 0, 2, NULL) == BUS_NACK);
    assert((regs.CR1 & I2C_CR1_STOP) && init_count == 1 && od_count == 2);
    assert(logger_sample(&logger, 1) == LOG_ERR_IO);
    hal_i2c_bus_t b = board_i2c(&pins);
    uint8_t data = 0x21, cmd = 5;
    i2c_fault = (injection_t){HAL_TIMEOUT, 1};
    assert(b.transfer(&pins, 0x76, 0xf4, false, &data, 1, BUS_MS) == BUS_TIMEOUT);
    hal_spi_bus_t s = board_spi(&pins);
    spi_fault = (injection_t){HAL_TIMEOUT, 1};
    assert(s.transaction(&pins, &cmd, 1, NULL, &data, 1, BUS_MS) == BUS_TIMEOUT);
    assert(gpio.levels & STUB_CS);
    puts("PASS HAL stub: OD/reinit address shift AF/STOP offline guard I2C/SPI timeout CS high");

    regs.CR1 = 0;
    assert(!logger_start(&logger, &pins, 0x76, 0, 2, NULL));
    assert(logger.flash.capacity == (1u << 23) && logger.log.state == STORAGE_READY);
    for (unsigned i = 1; i <= 18; ++i) assert(!logger_sample(&logger, 100 + i));
    assert(flash_model.programs == 18 && logger.log.write_addr == 288);
    flash_model.powered = false;
    mock_power_on(&flash_model);
    logger_t restart = {0};
    assert(!logger_start(&restart, &pins, 0x76, 0, 2, NULL));
    assert(restart.log.next_seq == 19 && !restart.log.corrupt_cnt && restart.log.write_addr == 288);
    mock_adc(&bme, 400000);
    assert(!logger_sample(&restart, 119));
    for (unsigned i = 1; i <= 19; ++i) check_record(&restart, i, 100 + i, i == 19 ? -1264 : 2508);
    assert(flash_model.programs == 19 && !flash_model.erases && !selected);
    puts("PASS HAL E2E logger_start -> 18 samples -> reset -> seq=19@288 -> 19 records verified");
    busy_test(&restart, &gpio);
}
