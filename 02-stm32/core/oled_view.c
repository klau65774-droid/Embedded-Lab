#include "oled_view.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <inttypes.h>

static void render_line(char dst[22], const char *format, ...)
{
    va_list args;
    va_start(args,format);
    int n = vsnprintf(dst,22,format,args);
    va_end(args);
    if (n < 0 || n >= 22) memcpy(dst,"ERR / --.- C",sizeof "ERR / --.- C");
}

void oled_render(const Terminal *t, Screen *s)
{
    const Alarm *a = &t->alarm;
    const Stats *stats = &t->stats;
    *s = (Screen){0};
    char (*line)[22] = s->line;
    if (a->state == SENSOR_FAULT) render_line(line[0], "ERR / --.- C");
    else if (!a->valid) render_line(line[0], "WAIT / --.- C");
    else render_line(line[0], "TEMP %d.%d C", a->temp_x10/10, a->temp_x10%10);
    switch (t->page) {
    case 0:
        render_line(line[1], "1 LIVE");
        if (a->valid && a->state != SENSOR_FAULT)
            render_line(line[2], "HUM %d.%d %%", a->humi_x10/10, a->humi_x10%10);
        break;
    case 1:
        render_line(line[1], "2 LIMIT");
        render_line(line[2], "TH %d.%d C", a->threshold_x10/10, a->threshold_x10%10);
        render_line(line[3], "ALARM %s", a->state == SENSOR_FAULT ? "FAULT" :
                 a->state == ALARM_ACTIVE ? "ON" : "OFF");
        break;
    default:
        render_line(line[1], "3 STATS");
        render_line(line[2], "TOTAL %" PRIu32, stats->samples);
        render_line(line[3], "FAIL %" PRIu32, stats->failures);
        render_line(line[4], "RESET %" PRIu32, stats->restarts);
        render_line(line[5], "KEY MS %" PRIu32, t->key.latency_ms);
        render_line(line[6], "MAX US %" PRIu32, stats->max_step_us);
        render_line(line[7], "GAP MS %" PRIu32, stats->gap_ms);
    }
}
