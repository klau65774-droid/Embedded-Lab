#pragma once
#include "alarm_fsm.h"
#include "adc_filter.h"
#include "button_fsm.h"
#include "dht.h"

typedef struct {
    uint32_t starts, samples, failures, restarts;
    uint32_t gap_ms, min_ms, max_ms, max_error_ms, max_step_us;
    int64_t error_ms;
} Stats;

typedef struct {
    uint32_t scan_ms, refresh_ms, start_ms, interval_ms, tick;
    Alarm alarm;
    Button key;
    AdcFilter filter;
    Dht dht;
    Stats stats;
    unsigned page;
    bool redraw, report;
} Terminal;

typedef enum { NO_ACTION, DRIVE_LOW, RELEASE } BusAction;

bool due(uint32_t now_ms, uint32_t last_ms, uint32_t period_ms);
void terminal_init(Terminal *t, uint32_t now, uint32_t restarts);
BusAction schedule(Terminal *t, uint32_t now, bool down, uint16_t adc);
void record_gap(Stats *s, uint32_t gap, uint32_t period);
void record_step(Stats *stats, uint32_t begin_us, uint32_t end_us);
