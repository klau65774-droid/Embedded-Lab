#include "alarm_fsm.h"

/* IDLE -> ACTIVE at T >= th; ACTIVE -> IDLE at T <= th-20.
 * Either -> FAULT at miss 3. FAULT -> fresh IDLE/ACTIVE on valid frame.
 * All readers require valid. Misses 1/2 hold only the latch, never data. */
void alarm_threshold(Alarm *a, int16_t threshold)
{
    a->threshold_x10 = threshold;
    if (!a->valid || a->state == SENSOR_FAULT) return;
    if (a->temp_x10 >= threshold) a->state = ALARM_ACTIVE;
    else if (a->temp_x10 <= threshold - 20) a->state = ALARM_IDLE;
}

void alarm_sample(Alarm *a, bool checked, int16_t temp, int16_t humi)
{
    a->valid = checked;
    if (!checked) {
        a->temp_x10 = a->humi_x10 = 0;
        if (a->streak < UINT8_MAX) ++a->streak;
        if (a->streak >= 3u) a->state = SENSOR_FAULT;
        return;
    }
    a->streak = 0;
    a->temp_x10 = temp;
    a->humi_x10 = humi;
    if (a->state == SENSOR_FAULT) a->state = ALARM_IDLE;
    alarm_threshold(a, a->threshold_x10);
}

unsigned alarm_pwm(AlarmState state, uint32_t ms)
{
    unsigned phase = ms % 1000u;
    if (state == SENSOR_FAULT)
        return phase < 100u || (phase >= 200u && phase < 300u) ? 900u : 0u;
    if (state == ALARM_ACTIVE) return ms % 250u < 180u ? 950u : 0u;
    phase = ms % 2000u;
    return 30u + (phase <= 1000u ? phase : 2000u - phase) / 6u;
}
