#include "button_fsm.h"

void button_observe(Button *b, bool down, uint32_t now)
{
    if (down == b->raw) return;
    b->raw = down;
    b->edge_ms = now;
    b->scans = 0;
}

bool button_scan(Button *b, uint32_t now)
{
    if (b->raw == b->stable || ++b->scans < 3u ||
        (uint32_t)(now - b->edge_ms) < 30u) return false;
    b->stable = b->raw;
    if (!b->stable) return false;
    b->pressed_ms = b->edge_ms;
    b->latency_ms = now - b->pressed_ms;
    ++b->changes;
    return true;
}
