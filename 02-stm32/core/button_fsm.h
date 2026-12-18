#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool raw, stable;
    unsigned scans;
    uint32_t edge_ms, pressed_ms, latency_ms, changes;
} Button;

void button_observe(Button *b, bool down, uint32_t now);
bool button_scan(Button *b, uint32_t now);
