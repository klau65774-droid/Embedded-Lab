#include "monitor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Command command(Control *c, const char *s)
{
    Line l = {0};
    while (*s) assert(parse_byte(&l, c, (uint8_t)*s++) == MORE);
    return parse_byte(&l, c, '\n');
}

int main(void)
{
    Control c = {0};
    assert(command(&c, "SLOW_STORE 300\r") == CHANGED && c.slow_ms == 300);
    assert(command(&c, "SLOW_STORE 501") == BAD);
    assert(command(&c, "SLOW_STORE -1") == BAD);
    assert(command(&c, "SLOW_STORE ") == BAD);
    assert(command(&c, "SLOW_STORE 000000000000000000000000000000") == BAD);
    assert(c.slow_ms == 300 && command(&c, "STOP_PROD") == CHANGED && c.stopped);
    Latency s = {0};
    for (unsigned i = 1; i <= 256; ++i) {
        unsigned n = i > WINDOW ? WINDOW : i;
        assert(observe_rtt(&s, i) == i - n / 20);
    }
    Metrics m = {0};
    sample_observe(&m, UINT32_MAX - 4, 1, true);
    sample_observe(&m, 5, 8, false);
    assert(m.sample_interval_min_ms == 10 && m.raw_lost == 1);
    submit(&m, true, 1);
    submit(&m, false, 8);
    submit(&m, true, 2);
    assert(balanced(&m) && m.in_queue_now == 2);
    complete(&m, true);
    complete(&m, false);
    assert(balanced(&m) && !m.in_queue_now && m.dropped_full == 1);
    Record r = process_raw(sim_source(14, 0), (Record){0});
    assert(r.alarm && process_raw(sim_source(1, 1), r).filtered == 253);
    for (unsigned b = 0; b <= ALL_BEATS; ++b) {
        Metrics w = {0};
        assert(supervise(&w, b) == (b == ALL_BEATS));
        assert(w.missing == (ALL_BEATS ^ b));
        assert(supervise(&w, ALL_BEATS) == (b == ALL_BEATS));
        if (!b) assert(!strcmp(w.missing_names, "Task_Store,Task_Process,Task_Comm,Task_Sample"));
    }
    puts("[SIM] core parser, nearest-rank, wrap, ledger, filter, 16 masks OK");
    return 0;
}
