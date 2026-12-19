#include "app.h"
#include "queue.h"
#include "semphr.h"
#include "event_groups.h"
#include <stdio.h>

_Static_assert(configTICK_RATE_HZ == 1000 && sizeof(TickType_t) == 4, "millisecond tick");
_Static_assert(sizeof(StackType_t) == 4, "F407 stack word");
enum { LOCK_MS = 2, RX_CAP = 128, RX_WAIT_MS = 100 };
static QueueHandle_t Queue_Raw, Queue_Store, Queue_RX;
static SemaphoreHandle_t snapshot_lock, tx_lock, spi_lock;
static EventGroupHandle_t beats;
static TaskHandle_t handles[TASKS];
static Board board;
static Control control;
static Metrics stats;
static Record snapshot;
static Latency latency[2];
static unsigned period;
volatile unsigned app_fault;

void vApplicationMallocFailedHook(void)
{
    app_fault = 1;
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    app_fault = 2;
    taskDISABLE_INTERRUPTS();
    for (;;) { }
}

Metrics app_metrics(void)
{
    taskENTER_CRITICAL();
    Metrics copy = stats;
    taskEXIT_CRITICAL();
    return copy;
}

BaseType_t uart_rx_isr(Rx event)
{
    BaseType_t wake = pdFALSE;
    BaseType_t ok = xQueueSendFromISR(Queue_RX, &event, &wake);
    portYIELD_FROM_ISR(wake);
    return ok;
}

static void heartbeat(unsigned id)
{
    xEventGroupSetBits(beats, 1u << id);
}

static void Task_Watchdog(void *arg)
{
    (void)arg;
    if (!iwdg_start()) app_fault = 3;
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, SUPERVISION_MS);
        EventBits_t bits = xEventGroupWaitBits(beats, ALL_BEATS, pdTRUE, pdTRUE, 0);
        if ((bits & ALL_BEATS) != ALL_BEATS) xEventGroupClearBits(beats, ALL_BEATS);
        if (xTaskGetTickCount() - last >= SUPERVISION_MS) app_fault = 4;
        taskENTER_CRITICAL();
        bool refresh = !app_fault && supervise(&stats, bits);
        taskEXIT_CRITICAL();
        if (refresh) iwdg_feed();
    }
}

static void Task_Sample(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t seq = 0;
    for (;;) {
        taskENTER_CRITICAL();
        bool active = !control.stopped;
        taskEXIT_CRITICAL();
        if (active) {
            Raw raw = sim_source(++seq, xTaskGetTickCount());
            bool ok = xQueueSend(Queue_Raw, &raw, 0) == pdPASS;
            unsigned depth = uxQueueMessagesWaiting(Queue_Raw);
            taskENTER_CRITICAL();
            sample_observe(&stats, raw.ms, depth, ok);
            taskEXIT_CRITICAL();
        }
        /* Preserve absolute phase across heartbeat checkpoints. */
        for (unsigned left = period; left; ) {
            unsigned slice = left > 100 ? 100 : left;
            heartbeat(SAMPLE);
            vTaskDelayUntil(&last, slice);
            left -= slice;
        }
    }
}

static void Task_Process(void *arg)
{
    (void)arg;
    Record rec = {0};
    for (;;) {
        Raw raw;
        if (xQueueReceive(Queue_Raw, &raw, RX_WAIT_MS) == pdPASS) {
            rec = process_raw(raw, rec);
            bool ok = xQueueSend(Queue_Store, &rec, 0) == pdPASS;
            unsigned depth = uxQueueMessagesWaiting(Queue_Store);
            taskENTER_CRITICAL();
            submit(&stats, ok, depth);
            taskEXIT_CRITICAL();
            if (xSemaphoreTake(snapshot_lock, LOCK_MS) == pdTRUE) {
                snapshot = rec;
                xSemaphoreGive(snapshot_lock);
            } else {
                taskENTER_CRITICAL();
                stats.snapshot_miss++;
                taskEXIT_CRITICAL();
            }
        }
        heartbeat(PROCESS);
    }
}

static void Task_Store(void *arg)
{
    (void)arg;
    for (;;) {
        Record rec;
        if (xQueueReceive(Queue_Store, &rec, RX_WAIT_MS) == pdPASS) {
            taskENTER_CRITICAL();
            unsigned delay = control.slow_ms;
            taskEXIT_CRITICAL();
            if (delay) vTaskDelay(delay);
            bool ok = false;
            if (xSemaphoreTake(spi_lock, LOCK_MS) == pdTRUE) {
                ok = board.store_copy(&rec);
                xSemaphoreGive(spi_lock);
            }
            taskENTER_CRITICAL();
            complete(&stats, ok);
            taskEXIT_CRITICAL();
        }
        heartbeat(STORE);
    }
}

static void stack_report(void)
{
    for (unsigned i = 0; i < TASKS; ++i) {
        unsigned words = uxTaskGetStackHighWaterMark(handles[i]);
        taskENTER_CRITICAL();
        stats.stack_words[i] = words;
        taskEXIT_CRITICAL();
    }
}

static void format_status(char *out, size_t cap)
{
    Metrics m = app_metrics();
    int n = snprintf(out, cap,
        "submitted=%u write_ok=%u write_fail=%u dropped_full=%u in_queue_now=%u "
        "peak_raw/store=%u/%u interval_ms=%u..%u p95_normal/backpressure_ms=%u/%u "
        "raw_lost=%u tx_lost=%u snapshot_miss=%u missing=0x%02x %s fault=%u",
        (unsigned)m.submitted, (unsigned)m.write_ok, (unsigned)m.write_fail,
        (unsigned)m.dropped_full, (unsigned)m.in_queue_now, (unsigned)m.queue_raw_peak,
        (unsigned)m.queue_store_peak, (unsigned)m.sample_interval_min_ms,
        (unsigned)m.sample_interval_max_ms, (unsigned)m.comm_rtt_normal_p95_ms,
        (unsigned)m.comm_rtt_backpressure_p95_ms, (unsigned)m.raw_lost,
        (unsigned)m.tx_lost, (unsigned)m.snapshot_miss, (unsigned)m.missing,
        m.missing_names, app_fault);
    for (unsigned i = 0; i < TASKS && n >= 0 && (size_t)n < cap; ++i) {
        unsigned w = m.stack_words[i];
        int r = snprintf(out + n, cap - (size_t)n, " %s=%u Words/%u Bytes",
                      task_names[i], w, w * 4u);
        if (r < 0 || (size_t)r >= cap - (size_t)n) break;
        n += r;
    }
}

static void reply(Command cmd, uint32_t arrival)
{
    char text[768];
    bool pressure = uxQueueMessagesWaiting(Queue_Store) >= STORE_CAP / 2;
    if (cmd == STATUS) {
        format_status(text, sizeof text);
    } else if (cmd == TELE) {
        if (xSemaphoreTake(snapshot_lock, LOCK_MS) == pdTRUE) {
            Record r = snapshot;
            xSemaphoreGive(snapshot_lock);
            snprintf(text, sizeof text, "SIM_SOURCE seq=%u ms=%u filtered=%u alarm=%u",
                     (unsigned)r.raw.seq, (unsigned)r.raw.ms, (unsigned)r.filtered,
                     (unsigned)r.alarm);
        } else {
            taskENTER_CRITICAL();
            stats.snapshot_miss++;
            taskEXIT_CRITICAL();
            snprintf(text, sizeof text, "ERR");
        }
    } else {
        snprintf(text, sizeof text, "%s", cmd == PING ? "PONG" : cmd == CHANGED ? "OK" : "ERR");
    }
    bool ok = false;
    if (xSemaphoreTake(tx_lock, LOCK_MS) == pdTRUE) {
        ok = board.tx_copy(text);
        xSemaphoreGive(tx_lock);
    }
    uint32_t elapsed = xTaskGetTickCount() - arrival;
    uint32_t p95 = ok ? observe_rtt(&latency[pressure], elapsed) : 0;
    taskENTER_CRITICAL();
    if (!ok) stats.tx_lost++;
    else if (pressure) stats.comm_rtt_backpressure_p95_ms = p95;
    else stats.comm_rtt_normal_p95_ms = p95;
    taskEXIT_CRITICAL();
}

static void Task_Comm(void *arg)
{
    (void)arg;
    TickType_t last_scan = xTaskGetTickCount();
    Line line = {0};
    Control next = {0};
    uint32_t expected = 0;
    stack_report();
    for (;;) {
        TickType_t now = xTaskGetTickCount();
        if (now - last_scan >= 500) {
            stack_report();
            last_scan = now;
        }
        /* One blocking receive per batch. Drain any buffered continuation. */
        for (unsigned i = 0; i < 32; ++i) {
            Rx e;
            if (xQueueReceive(Queue_RX, &e, i == 0 ? RX_WAIT_MS : 0) != pdPASS) break;
            if (e.serial != expected) line.reject = true;
            expected = e.serial + 1;
            Command cmd = parse_byte(&line, &next, e.byte);
            if (cmd == MORE) continue;
            if (cmd == CHANGED) {
                taskENTER_CRITICAL();
                control = next;
                taskEXIT_CRITICAL();
            }
            reply(cmd, e.ms);
            break;
        }
        heartbeat(COMM);
    }
}

/* Once before starting the scheduler; never retry a partial creation. */
bool app_create(Board io, unsigned period_ms)
{
    if (Queue_Raw || !io.tx_copy || !io.store_copy ||
        (period_ms && (period_ms < 20 || period_ms > 2000))) return false;
    period = period_ms ? period_ms : 2000;
    board = io;
    Queue_Raw = xQueueCreate(RAW_CAP, sizeof(Raw));
    Queue_Store = xQueueCreate(STORE_CAP, sizeof(Record));
    Queue_RX = xQueueCreate(RX_CAP, sizeof(Rx));
    snapshot_lock = xSemaphoreCreateMutex();
    tx_lock = xSemaphoreCreateMutex();
    spi_lock = xSemaphoreCreateMutex();
    beats = xEventGroupCreate();
    if (!Queue_Raw || !Queue_Store || !Queue_RX || !snapshot_lock ||
        !tx_lock || !spi_lock || !beats) return false;
    const TaskFunction_t entries[TASKS] = {
        Task_Store, Task_Process, Task_Comm, Task_Sample, Task_Watchdog
    };
    for (unsigned i = 0; i < TASKS; ++i) {
        if (xTaskCreate(entries[i], task_names[i], i == COMM ? 1536 : 768,
                        NULL, i + 1, &handles[i]) != pdPASS) return false;
    }
    return true;
}
