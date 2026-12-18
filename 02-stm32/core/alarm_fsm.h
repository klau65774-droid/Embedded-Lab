#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { ALARM_IDLE, ALARM_ACTIVE, SENSOR_FAULT } AlarmState;
typedef struct {
    AlarmState state;
    int16_t temp_x10, humi_x10, threshold_x10;
    uint8_t streak;
    bool valid;
} Alarm;

void alarm_threshold(Alarm *a, int16_t threshold);
void alarm_sample(Alarm *a, bool checked, int16_t temp, int16_t humi);
unsigned alarm_pwm(AlarmState state, uint32_t ms);
