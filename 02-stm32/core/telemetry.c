#include "telemetry.h"
#include <string.h>
#include <stdio.h>
#include <inttypes.h>

const char *command(Terminal *t, const char *line)
{
    const char prefix[] = "SET INTERVAL ";
    if (strncmp(line, prefix, sizeof prefix - 1u)) return "ERR FORMAT";
    const char *p = line + sizeof prefix - 1u;
    if (!*p) return "ERR FORMAT";
    for (const char *q = p; *q; ++q)
        if (*q < '0' || *q > '9') return "ERR FORMAT";
    uint32_t n = 0;
    for (; *p; ++p) {
        unsigned digit = (unsigned)(*p - '0');
        if (n > (UINT32_MAX - digit) / 10u) return "ERR RANGE";
        n = n * 10u + digit;
    }
    if (n < 2000u) return "ERR RANGE";
    t->interval_ms = n;
    return "OK";
}

void telemetry(const Terminal *t, char out[FRAME_SIZE])
{
    const Alarm *a = &t->alarm;
    char values[40] = "temp=--.- humi=--.-";
    const char *state = a->state == SENSOR_FAULT ? "FAULT" :
                        a->valid ? "OK" : a->streak ? "MISS" : "WAIT";
    if (a->valid && a->state != SENSOR_FAULT) {
        int n = snprintf(values, sizeof values, "temp=%d.%d humi=%d.%d",
                 a->temp_x10/10, a->temp_x10%10, a->humi_x10/10, a->humi_x10%10);
        if (n < 0 || (size_t)n >= sizeof values)
            memcpy(values,"temp=--.- humi=--.-",sizeof "temp=--.- humi=--.-");
    }
    int n = snprintf(out, FRAME_SIZE, "tick=%" PRIu32 " %s th=%d.%d alarm=%d sensor_state=%s"
             " STATE=%s fail_cnt=%u key_lat_ms=%" PRIu32 " samples=%" PRIu32
             " failures=%" PRIu32 " restarts=%" PRIu32 " gap_ms=%" PRIu32
             " err_ms=%" PRId64 " max_us=%" PRIu32 "\r\n",
             t->tick, values, a->threshold_x10/10, a->threshold_x10%10,
             a->state == ALARM_ACTIVE, state, state, (unsigned)a->streak,
             t->key.latency_ms, t->stats.samples, t->stats.failures, t->stats.restarts,
             t->stats.gap_ms, t->stats.error_ms, t->stats.max_step_us);
    if (n < 0 || n >= FRAME_SIZE) {
        const char *fallback = a->state == SENSOR_FAULT
            ? "STATE=FAULT temp=--.- humi=--.-\r\n" : "ERR FORMAT\r\n";
        memcpy(out,fallback,strlen(fallback)+1u);
    }
}
