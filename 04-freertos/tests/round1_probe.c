/* White-box probe: compile the unedited implementation in this translation unit. */
#include "../sim/kernel.c"
#include <stdarg.h>
#include <stdio.h>

static unsigned observed_wakes, calls;
static bool inject_error;
static void observe_yield(int flag)
{
    observed_wakes += flag != 0;
    sim_yield(flag);
}

static int observe_format(char *out, size_t cap, const char *fmt, ...)
{
    calls++;
    if (inject_error && calls == 2) return -1;
    va_list ap;
    va_start(ap, fmt);
    int result = vsnprintf(out, cap, fmt, ap);
    va_end(ap);
    return result;
}

#undef portYIELD_FROM_ISR
#define portYIELD_FROM_ISR(x) observe_yield(x)
#define snprintf observe_format
#include "../stm32_freertos/tasks.c"
#undef snprintf

static char answer[768];
static unsigned replied, serial;
static bool tx(const char *s)
{
    replied = xTaskGetTickCount();
    snprintf(answer, sizeof answer, "%s", s);
    return true;
}
static bool save(const Record *r) { return r->raw.seq > 0; }
static void feed_line(const char *s)
{
    while (*s) assert(uart_rx_isr((Rx){xTaskGetTickCount(), serial++, (uint8_t)*s++}));
}

int main(void)
{
    assert(app_create((Board){tx, save}, 0));
    sim_run(11);
    feed_line("PING\n");
    sim_run(21);
    assert(!strcmp(answer, "PONG"));
    printf("[SIM] PING arrival=11 reply=%u RTT=%u wake_yields=%u\n",
           replied, replied - 11, observed_wakes);
    bool awake = observed_wakes && replied == 11;

    /* A separate owner holds the real simulated mutex across the deadline. */
    struct Thread holder = {.base = 1, .effective = 1, .owns = true};
    snapshot_lock->owner = &holder;
    feed_line("TELE\n");
    sim_run(39);
    snapshot_lock->owner = NULL;
    Metrics m = app_metrics();
    printf("[SIM] TELE held_snapshot reply=%s snapshot_miss=%u\n",
           answer, m.snapshot_miss);
    assert(!strcmp(answer, "ERR"));

    char buf[768];
    format_status(buf, sizeof buf);
    char *first = strstr(buf, " Task_Store=");
    assert(first);
    size_t cap = (size_t)(first - buf) + 5;
    memset(buf, '#', sizeof buf);
    calls = 0;
    format_status(buf, cap);
    assert(!buf[cap - 1] && buf[cap] == '#' && calls == 2);
    printf("[SIM] format_status cap=%zu truncated=1 NUL=1 canary=intact\n", cap);
    calls = 0;
    inject_error = true;
    format_status(buf, sizeof buf);
    printf("[SIM] negative second snprintf: calls=%u expected=2\n", calls);
    sim_stop();
    return awake && m.snapshot_miss == 1 && calls == 2 ? 0 : 1;
}
