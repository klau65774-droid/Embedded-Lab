#include "scheduler.h"

bool due(uint32_t now_ms, uint32_t last_ms, uint32_t period_ms)
{
    return (uint32_t)(now_ms - last_ms) >= period_ms;
}

void terminal_init(Terminal *t, uint32_t now, uint32_t restarts)
{
    *t = (Terminal){.tick=now, .scan_ms=now, .refresh_ms=now, .start_ms=now,
                    .interval_ms=2000u, .redraw=true};
    t->stats.restarts = restarts;
    t->alarm.threshold_x10 = 300;
}

void record_gap(Stats *s, uint32_t gap, uint32_t period)
{
    s->gap_ms = gap;
    s->error_ms = (int64_t)gap - period;
    if (s->starts == 1u || gap < s->min_ms) s->min_ms = gap;
    if (gap > s->max_ms) s->max_ms = gap;
    uint32_t magnitude = (uint32_t)(s->error_ms < 0 ? -s->error_ms : s->error_ms);
    if (magnitude > s->max_error_ms) s->max_error_ms = magnitude;
}

static void start_sample(Terminal *t)
{
    Stats *s = &t->stats;
    if (s->starts) record_gap(s,t->tick - t->start_ms,t->interval_ms);
    ++s->starts;
    t->start_ms = t->tick;
    t->dht.phase = START_LOW;
}

BusAction schedule(Terminal *t, uint32_t now, bool down, uint16_t adc)
{
    t->tick = now;
    button_observe(&t->key, down, now);
    if (due(now, t->scan_ms, 10u)) {
        t->scan_ms = now;
        if (button_scan(&t->key, now)) {
            t->page = (t->page + 1u) % 3u;
            t->redraw = true;
        }
        alarm_threshold(&t->alarm, adc_push(&t->filter, adc));
    }
    if (due(now, t->refresh_ms, 500u)) {
        t->refresh_ms = now;
        t->redraw = true;
    }
    Dht *d = &t->dht;
    if (d->phase == COMPLETE || d->phase == BAD) {
        bool good = d->phase == COMPLETE;
        ++t->stats.samples;
        if (!good) ++t->stats.failures;
        alarm_sample(&t->alarm, good, d->bytes[2]*10 + d->bytes[3],
                     d->bytes[0]*10 + d->bytes[1]);
        d->phase = DHT_OFF;
        t->report = t->redraw = true;
    }
    if (d->phase == DHT_OFF && due(now, t->start_ms, t->interval_ms)) {
        start_sample(t);
        return DRIVE_LOW;
    }
    /* One extra tick covers quantisation of the start instant. */
    if (d->phase == START_LOW && due(now, t->start_ms, 19u)) return RELEASE;
    return NO_ACTION;
}

void record_step(Stats *s, uint32_t begin_us, uint32_t end_us)
{
    uint32_t elapsed = end_us - begin_us;
    if (elapsed > s->max_step_us) s->max_step_us = elapsed;
}
