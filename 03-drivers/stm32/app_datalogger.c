/* UNVERIFIED_HW: call after Cube GPIO, I2C, SPI and tick initialization. */
#include "hal_bus_port.h"

int logger_start(logger_t *l, board_bus_t *p, uint8_t addr7, uint32_t start,
                 uint32_t sectors, corrupt_fn report)
{
    l->log.state = STORAGE_OFFLINE;
    hal_spi_bus_t spi = board_spi(p);
    int rc = bme280_init(&l->sensor, board_i2c(p), addr7, BME_FORCED);
    if (rc) return rc;
    rc = w25q_init(&l->flash, spi);
    if (rc) return rc;
    return log_mount(&l->log, &l->flash, start, sectors, report);
}

int logger_sample(logger_t *l, uint32_t timestamp_s)
{
    if (l->log.state == STORAGE_FULL) return LOG_ERR_FULL;
    if (l->log.state != STORAGE_READY) return LOG_ERR_IO;
    int32_t temp;
    int rc = bme280_sample(&l->sensor, &temp);
    if (rc == BUS_BUSY) {
        rc = hal_i2c_clear(&l->sensor.bus);
        if (rc) return rc;
        rc = bme280_sample(&l->sensor, &temp);
    }
    if (rc) return rc;
    if (temp < INT16_MIN || temp > INT16_MAX) return BME_ERR_SAMPLE;
    return log_append(&l->log, timestamp_s, (int16_t)temp, 0);
}
