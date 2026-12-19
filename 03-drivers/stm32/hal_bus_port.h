#ifndef HAL_BUS_PORT_H
#define HAL_BUS_PORT_H
/* UNVERIFIED_HW: board supplies Cube initialization and pin assignments. */
#include "stm32f4xx_hal.h"
#include "bme280.h"
#include "datalog.h"

typedef struct {
    I2C_HandleTypeDef *i2c;
    SPI_HandleTypeDef *spi;
    GPIO_TypeDef *scl_port, *sda_port, *cs_port;
    uint16_t scl, sda, cs;
} board_bus_t;
typedef struct {
    bme280_t sensor;
    w25q_t flash;
    datalog_t log;
} logger_t;
hal_i2c_bus_t board_i2c(board_bus_t *p);
hal_spi_bus_t board_spi(board_bus_t *p);
int logger_start(logger_t *l, board_bus_t *p, uint8_t addr7, uint32_t start,
                 uint32_t sectors, corrupt_fn report);
int logger_sample(logger_t *l, uint32_t timestamp_s);
#endif
