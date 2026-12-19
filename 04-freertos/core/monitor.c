#include "monitor.h"
#include <string.h>

const char *const task_names[TASKS] = {
    "Task_Store", "Task_Process", "Task_Comm", "Task_Sample", "Task_Watchdog"
};

Raw sim_source(uint32_t seq, uint32_t ms)
{
    return (Raw){seq, ms, 200 + (seq % 20) * 5};
}

Record process_raw(Raw raw, Record previous)
{
    uint32_t avg = previous.raw.seq ? (3 * previous.filtered + raw.value) / 4 : raw.value;
    return (Record){raw, avg, avg >= 265};
}

void sample_observe(Metrics *m, uint32_t now, unsigned depth, bool accepted)
{
    uint32_t dt = now - m->last_ms;
    if (m->samples) {
        if (m->samples == 1 || dt < m->sample_interval_min_ms)
            m->sample_interval_min_ms = dt;
        if (dt > m->sample_interval_max_ms) m->sample_interval_max_ms = dt;
    }
    m->samples++;
    m->last_ms = now;
    if (!accepted) m->raw_lost++;
    if (depth > m->queue_raw_peak) m->queue_raw_peak = depth;
}

void submit(Metrics *m, bool accepted, unsigned depth)
{
    m->submitted++;
    if (accepted) m->in_queue_now++;
    else m->dropped_full++;
    if (depth > m->queue_store_peak) m->queue_store_peak = depth;
}

void complete(Metrics *m, bool ok)
{
    m->in_queue_now--;
    if (ok) m->write_ok++;
    else m->write_fail++;
}

bool balanced(const Metrics *m)
{
    return m->submitted == (uint64_t)m->write_ok + m->write_fail +
                           m->dropped_full + m->in_queue_now;
}

uint32_t observe_rtt(Latency *series, uint32_t ms)
{
    series->values[series->next] = ms;
    series->next = (series->next + 1) % WINDOW;
    if (series->count < WINDOW) series->count++;
    /* Exact nearest rank, selecting from the small upper tail. */
    uint32_t top[WINDOW / 20 + 1] = {0};
    unsigned rank = series->count / 20;
    for (unsigned i = 0; i < series->count; ++i) {
        uint32_t v = series->values[i];
        for (unsigned j = 0; j <= rank; ++j) {
            if (v > top[j]) {
                uint32_t tmp = top[j];
                top[j] = v;
                v = tmp;
            }
        }
    }
    return top[rank];
}

static Command decode(const char *s, Control *ctrl)
{
    if (!strcmp(s, "PING")) return PING;
    if (!strcmp(s, "STATUS")) return STATUS;
    if (!strcmp(s, "TELE")) return TELE;
    if (!strcmp(s, "STOP_PROD")) {
        ctrl->stopped = true;
        return CHANGED;
    }
    if (strncmp(s, "SLOW_STORE ", 11) || !s[11]) return BAD;
    unsigned delay = 0;
    for (s += 11; *s; ++s) {
        if (*s < '0' || *s > '9') return BAD;
        delay = delay * 10 + (unsigned)(*s - '0');
        if (delay > 500) return BAD;
    }
    ctrl->slow_ms = delay;
    return CHANGED;
}

Command parse_byte(Line *line, Control *control, uint8_t byte)
{
    if (byte == '\n') {
        if (line->used && line->text[line->used - 1] == '\r') line->used--;
        line->text[line->used] = 0;
        Command result = line->reject ? BAD : decode(line->text, control);
        *line = (Line){0};
        return result;
    }
    if (!byte || byte > 127 || line->used >= sizeof line->text - 1) line->reject = true;
    else line->text[line->used++] = (char)byte;
    return MORE;
}

bool supervise(Metrics *m, uint32_t bits)
{
    uint32_t missing = ALL_BEATS & ~bits;
    if (missing && !m->missing) {
        m->missing = missing;
        size_t used = 0;
        for (unsigned i = 0; i < WATCHDOG; ++i) {
            if (missing & (1u << i)) {
                size_t len = strlen(task_names[i]);
                size_t sep = used != 0;
                if (sep + len >= sizeof m->missing_names - used) break;
                if (sep) m->missing_names[used++] = ',';
                memcpy(m->missing_names + used, task_names[i], len);
                used += len;
                m->missing_names[used] = '\0';
            }
        }
    }
    if (m->missing) {
        m->refusals++;
        return false;
    }
    m->feeds++;
    return true;
}

void ram_write(RamStore *store, const Record *record)
{
    store->slots[store->writes % 64] = *record;
    store->writes++;
}
