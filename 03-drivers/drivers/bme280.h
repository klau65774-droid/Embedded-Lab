#ifndef BME280_H
#define BME280_H
#include "hal_bus.h"
enum { BME_ERR_ID = 10, BME_ERR_SAMPLE };
typedef enum { BME_FORCED = 1, BME_NORMAL = 3 } bme_mode_t;
typedef struct {
    hal_i2c_bus_t bus;
    uint8_t addr;
    uint16_t dig_T1;
    int16_t dig_T2, dig_T3;
    int32_t t_fine;
    bme_mode_t mode;
} bme280_t;

int bme280_init(bme280_t *d, hal_i2c_bus_t bus, uint8_t addr, bme_mode_t mode);
/* ADC contract: use only bits 19..0, ignoring any high bits. */
int32_t bme280_compensate_temp_int32(bme280_t *d, uint32_t adc_T);
int bme280_sample(bme280_t *d, int32_t *temp);
#endif
