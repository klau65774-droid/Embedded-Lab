#include "adc_filter.h"

int16_t adc_push(AdcFilter *f, uint16_t raw)
{
    if (raw > 4095u) raw = 4095u;
    f->sum -= f->samples[f->next];
    f->samples[f->next] = raw;
    f->sum += raw;
    f->next = (f->next + 1u) % 8u;
    if (f->count < 8u) ++f->count;
    /* Average and map in one division, rounding only once. */
    uint32_t span = f->count * 4095u;
    return (int16_t)(150u + (300u * f->sum + span / 2u) / span);
}
