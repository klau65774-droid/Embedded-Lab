#pragma once
#include <stdint.h>

typedef struct {
    uint16_t samples[8];
    uint32_t sum;
    unsigned next, count;
} AdcFilter;

int16_t adc_push(AdcFilter *filter, uint16_t raw);
