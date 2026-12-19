/* Same four probes before and after the fixes. Only intercept Mem_Write for D. */
#include "hal_bus_port.h"
#include "mock_w25q.h"
#include <stdio.h>
#define HAL_I2C_Mem_Write stub_write
#include "hal_stub/hal_stub.c"
#undef HAL_I2C_Mem_Write

static unsigned busy_calls;
static bool inject_busy;
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t addr, uint16_t reg,
                                    uint16_t width, uint8_t *data, uint16_t n, uint32_t ms)
{
    if (!inject_busy) return stub_write(h, addr, reg, width, data, n, ms);
    ++busy_calls;
    return HAL_BUSY;
}

static int failures;
static const char *result(bool passed)
{
    if (!passed) ++failures;
    return passed ? "PASS" : "FAIL";
}

int main(void)
{
    GPIO_TypeDef gpio = {3};
    I2C_TypeDef regs = {.SR2 = I2C_SR2_MSL};
    I2C_HandleTypeDef i2c = {&regs};
    SPI_HandleTypeDef spi = {0};
    board_bus_t pins = {&i2c, &spi, &gpio, &gpio, &gpio, 1, 2, 4};
    logger_t app = {0};
    int start = logger_start(&app, &pins, 0x77, 0, 2, NULL);
    int sample = logger_sample(&app, 123);
    printf("%s A logger_start=%d SPI_calls=%u mounted=%d sample=%d next=%lu\n",
           result(!start && spi.calls && !sample && app.log.next_seq == 2),
           start, spi.calls, app.log.state == STORAGE_READY, sample, (unsigned long)app.log.next_seq);

    static mock_w25q_t nor;
    w25q_t chip;
    datalog_t log;
    assert(!w25q_init(&chip, mock_flash_init(&nor, 0x17)));
    for (unsigned i = 0; i < 2; ++i) {
        log_record_t r = {.seq = i ? 10 : 50};
        log_bytes_t bytes;
        log_encode(bytes, &r);
        assert(!w25q_write_bytes(&chip, 16 * i, bytes, 16));
    }
    assert(!log_mount(&log, &chip, 0, 2, NULL));
    printf("%s B valid CRC 50->10 last=%lu next=%lu expected=51 corrupt=%lu\n",
           result(log.last_valid_seq == 50 && log.next_seq == 51 && log.corrupt_cnt == 1),
           (unsigned long)log.last_valid_seq, (unsigned long)log.next_seq,
           (unsigned long)log.corrupt_cnt);

    /* Small T2 isolates high-bit leakage without overflowing the old multiply. */
    bme280_t sensor = {.dig_T1 = 27504, .dig_T2 = 100};
    int32_t limit = bme280_compensate_temp_int32(&sensor, 0x000fffffu);
    int32_t high = bme280_compensate_temp_int32(&sensor, 0xffffffffu);
    printf("%s C ADC FFFFFFFF T=%ld expected low20 T=%ld\n",
           result(high == limit), (long)high, (long)limit);

    /* Isolate the running application from A, with a real mounted mock NOR. */
    app.log = log;
    app.sensor = (bme280_t){.addr = 0x77, .bus = board_i2c(&pins), .mode = BME_FORCED};
    gpio.levels &= (uint16_t)~pins.sda;
    inject_busy = true;
    int rc = logger_sample(&app, 456);
    int released = !!(gpio.levels & pins.sda);
    printf("%s D persistent HAL_BUSY rc=%d attempts=%u SDA_released=%d expected=2/1\n",
           result(rc && busy_calls == 2 && released), rc, busy_calls, released);
    printf("defects=%d/4\n", failures);
    return failures;
}
