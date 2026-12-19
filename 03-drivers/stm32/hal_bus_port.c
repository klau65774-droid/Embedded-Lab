/* UNVERIFIED_HW: STM32F407, blocking HAL, single bus owner. */
#include "hal_bus_port.h"

static int transfer(void *ctx, uint8_t addr, uint8_t reg, bool read,
                    uint8_t *data, size_t n, uint32_t ms)
{
    I2C_HandleTypeDef *h = ((board_bus_t *)ctx)->i2c;
    if (!n || n > UINT16_MAX || addr > 127 || !ms) return BUS_IO;
    uint16_t device = (uint16_t)addr << 1;
    HAL_StatusTypeDef rc = read
        ? HAL_I2C_Mem_Read(h, device, reg, I2C_MEMADD_SIZE_8BIT, data, (uint16_t)n, ms)
        : HAL_I2C_Mem_Write(h, device, reg, I2C_MEMADD_SIZE_8BIT, data, (uint16_t)n, ms);
    if (rc == HAL_OK) return BUS_OK;
    if (rc == HAL_BUSY) return BUS_BUSY;
    if (rc == HAL_ERROR && (HAL_I2C_GetError(h) & HAL_I2C_ERROR_AF)) {
        /* HAL can already have requested STOP. Only drive it while still master. */
        if (h->Instance->SR2 & I2C_SR2_MSL) h->Instance->CR1 |= I2C_CR1_STOP;
        return BUS_NACK;
    }
    return rc == HAL_TIMEOUT ? BUS_TIMEOUT : BUS_IO;
}

static int gpio_mode(void *ctx, bool enable)
{
    board_bus_t *p = ctx;
    if (!enable) {
        HAL_GPIO_DeInit(p->scl_port, p->scl);
        HAL_GPIO_DeInit(p->sda_port, p->sda);
        return HAL_I2C_Init(p->i2c) == HAL_OK ? BUS_OK : BUS_IO;
    }
    if (HAL_I2C_DeInit(p->i2c) != HAL_OK) return BUS_IO;
    GPIO_InitTypeDef io = {.Mode = GPIO_MODE_OUTPUT_OD, .Pull = GPIO_NOPULL,
                           .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_WritePin(p->scl_port, p->scl, GPIO_PIN_SET);
    HAL_GPIO_WritePin(p->sda_port, p->sda, GPIO_PIN_SET);
    io.Pin = p->scl;
    HAL_GPIO_Init(p->scl_port, &io);
    io.Pin = p->sda;
    HAL_GPIO_Init(p->sda_port, &io);
    return BUS_OK;
}

static void drive(void *ctx, bool scl, bool sda)
{
    board_bus_t *p = ctx;
    HAL_GPIO_WritePin(p->scl_port, p->scl, scl ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(p->sda_port, p->sda, sda ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_Delay(1);
}

static bool level(void *ctx, bool scl)
{
    board_bus_t *p = ctx;
    return HAL_GPIO_ReadPin(scl ? p->scl_port : p->sda_port,
                            scl ? p->scl : p->sda) == GPIO_PIN_SET;
}

static void delay(void *ctx, uint32_t ms);

hal_i2c_bus_t board_i2c(board_bus_t *p)
{
    return (hal_i2c_bus_t){p, transfer, delay, gpio_mode, drive, level};
}

static int transaction(void *ctx, const uint8_t *cmd, size_t len,
                       const uint8_t *tx, uint8_t *rx, size_t n, uint32_t ms)
{
    board_bus_t *p = ctx;
    if (!len || len > UINT16_MAX || n > UINT16_MAX || !ms ||
        (n && (!!tx == !!rx))) return BUS_IO;
    HAL_GPIO_WritePin(p->cs_port, p->cs, GPIO_PIN_RESET);
    HAL_StatusTypeDef rc = HAL_SPI_Transmit(p->spi, (uint8_t *)cmd, (uint16_t)len, ms);
    if (rc == HAL_OK && n) {
        rc = tx ? HAL_SPI_Transmit(p->spi, (uint8_t *)tx, (uint16_t)n, ms)
                : HAL_SPI_Receive(p->spi, rx, (uint16_t)n, ms);
    }
    HAL_GPIO_WritePin(p->cs_port, p->cs, GPIO_PIN_SET);
    if (rc == HAL_TIMEOUT) return BUS_TIMEOUT;
    return rc == HAL_OK ? BUS_OK : BUS_IO;
}

static uint32_t tick(void *ctx) { (void)ctx; return HAL_GetTick(); }
static void delay(void *ctx, uint32_t ms) { (void)ctx; HAL_Delay(ms); }

hal_spi_bus_t board_spi(board_bus_t *p)
{
    HAL_GPIO_WritePin(p->cs_port, p->cs, GPIO_PIN_SET);
    return (hal_spi_bus_t){p, transaction, tick, delay};
}
