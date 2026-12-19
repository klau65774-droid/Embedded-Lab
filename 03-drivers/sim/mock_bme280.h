#ifndef MOCK_BME280_H
#define MOCK_BME280_H
#include "hal_bus.h"
typedef struct {
    uint8_t reg[256], addr7;
    uint32_t elapsed_ms, copy_ms, measure_ms;
    unsigned copy_busy_reads, measure_busy_reads;
    bool gpio, scl, sda, stuck_scl;
    unsigned release_after, pulses, stops, nacks, reinit, manual_stops, transfers;
    uint32_t timeout;
    int fault;
} mock_bme_t;
hal_i2c_bus_t mock_bme_init(mock_bme_t *m);
void mock_adc(mock_bme_t *m, uint32_t adc);
#endif
