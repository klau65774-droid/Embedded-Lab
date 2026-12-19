#include "sim.h"
#include "queue.h"
#include "semphr.h"
#include "event_groups.h"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct Thread {
    pthread_t thread;
    pthread_cond_t gate;
    TaskFunction_t fn;
    void *arg;
    unsigned base, effective, wake, words, used;
    uintptr_t origin;
    bool frozen, owns;
    SemaphoreHandle_t blocked;
};
struct Fifo {
    unsigned cap, size, head, count;
    TaskHandle_t waiter; /* Exactly one consumer per application queue. */
    unsigned char data[2048];
};
struct Lock { TaskHandle_t owner; };

static struct Thread tasks[TASKS];
static struct Fifo queues[3];
static struct Lock locks[3];
static unsigned nq, nl, now, critical;
static EventBits_t event;
static TaskHandle_t running;
static pthread_mutex_t cpu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t scheduler = PTHREAD_COND_INITIALIZER;
static bool stopping;
static void (*on_snapshot)(void);
static struct Thread holders[3];
Registers registers;
unsigned isr_calls, yields, wake_yields, takes, waits, boosts;
jmp_buf halt_env;

/* Sample host call depth at API boundaries, never the target's actual stack. */
static void probe(void)
{
    volatile char marker;
    uintptr_t p = (uintptr_t)&marker;
    if (!running) return;
    uintptr_t start = running->origin;
    unsigned used = (unsigned)(((p > start ? p - start : start - p) + 3) / 4);
    if (used > running->used) running->used = used;
}

static void await_turn(TaskHandle_t t)
{
    while (!stopping && running != t)
        assert(!pthread_cond_wait(&t->gate, &cpu));
    if (stopping) {
        assert(!pthread_mutex_unlock(&cpu));
        pthread_exit(NULL);
    }
}

static void *launch(void *arg)
{
    TaskHandle_t t = arg;
    volatile char base;
    assert(!pthread_mutex_lock(&cpu));
    await_turn(t);
    t->origin = (uintptr_t)&base;
    t->fn(t->arg);
    abort();
}

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, unsigned words,
                       void *arg, unsigned priority, TaskHandle_t *handle)
{
    assert(priority && priority <= TASKS);
    TaskHandle_t t = &tasks[priority - 1];
    assert(!t->fn && !strcmp(task_names[priority - 1], name));
    t->fn = fn;
    t->base = t->effective = priority;
    t->words = words;
    t->arg = arg;
    *handle = t;
    assert(!pthread_cond_init(&t->gate, NULL));
    return pthread_create(&t->thread, NULL, launch, t) == 0;
}

static void suspend_until(unsigned tick)
{
    assert(!critical && running);
    TaskHandle_t t = running;
    t->wake = tick;
    running = NULL;
    assert(!pthread_cond_signal(&scheduler));
    await_turn(t);
}

void sim_run(unsigned until)
{
    assert(until >= now && until < UINT32_MAX);
    assert(!pthread_mutex_lock(&cpu));
    for (;;) {
        TaskHandle_t best = NULL;
        unsigned next = UINT32_MAX;
        for (unsigned i = 0; i < TASKS; ++i) {
            TaskHandle_t t = &tasks[i];
            if (t->frozen) continue;
            if (t->wake > now) {
                if (t->wake < next) next = t->wake;
            } else if (!best || t->effective > best->effective) best = t;
        }
        if (!best) {
            if (next > until) break;
            now = next;
            continue;
        }
        running = best;
        assert(!pthread_cond_signal(&best->gate));
        while (running) assert(!pthread_cond_wait(&scheduler, &cpu));
    }
    now = until;
    assert(!pthread_mutex_unlock(&cpu));
}

void sim_stop(void)
{
    assert(!pthread_mutex_lock(&cpu));
    stopping = true;
    for (unsigned i = 0; i < TASKS; ++i) assert(!pthread_cond_signal(&tasks[i].gate));
    assert(!pthread_mutex_unlock(&cpu));
    for (unsigned i = 0; i < TASKS; ++i) assert(!pthread_join(tasks[i].thread, NULL));
}

void sim_freeze(unsigned id) { tasks[id].frozen = true; }
void sim_preempt_snapshot(void (*isr)(void)) { on_snapshot = isr; }

/* Test owner stays outside the ready list until explicitly released. */
void sim_hold(unsigned id, bool hold)
{
    assert(!running && id < nl);
    if (hold) {
        assert(!locks[id].owner);
        holders[id] = (struct Thread){.base = 1, .effective = 1, .owns = true};
        locks[id].owner = &holders[id];
    } else {
        assert(locks[id].owner == &holders[id]);
        locks[id].owner = NULL;
    }
}
void sim_enter(void) { assert(!critical); critical++; }
void sim_exit(void) { assert(critical == 1); critical--; }
_Noreturn void sim_halt(void) { longjmp(halt_env, 1); }
TickType_t xTaskGetTickCount(void) { return now; }

void vTaskDelayUntil(TickType_t *last, TickType_t delta)
{
    assert(delta && !running->owns);
    *last += delta;
    if (*last > now) suspend_until(*last);
}

void vTaskDelay(TickType_t delta)
{
    assert(delta && !running->owns);
    suspend_until(now + delta);
}

unsigned uxTaskGetStackHighWaterMark(TaskHandle_t t)
{
    probe();
    return t->words > t->used ? t->words - t->used : 0;
}

QueueHandle_t xQueueCreate(unsigned cap, unsigned size)
{
    assert(nq < 3 && size && cap && cap <= sizeof queues[0].data / size);
    QueueHandle_t q = &queues[nq++];
    q->cap = cap;
    q->size = size;
    return q;
}

static BaseType_t enqueue(QueueHandle_t q, const void *data, BaseType_t *wake)
{
    probe();
    if (q->count == q->cap) return pdFALSE;
    unsigned tail = (q->head + q->count) % q->cap;
    memcpy(q->data + tail * q->size, data, q->size);
    q->count++;
    TaskHandle_t t = q->waiter;
    if (t) {
        q->waiter = NULL;
        if (t->wake > now) {
            t->wake = now;
            if (!t->frozen && (!running || t->effective > running->effective))
                *wake = pdTRUE;
        }
    }
    return pdPASS;
}

BaseType_t xQueueSend(QueueHandle_t q, const void *data, TickType_t wait)
{
    assert(!wait && running);
    BaseType_t wake = pdFALSE;
    BaseType_t ok = enqueue(q, data, &wake);
    if (wake) suspend_until(now);
    return ok;
}

BaseType_t xQueueReceive(QueueHandle_t q, void *out, TickType_t wait)
{
    assert(running && !running->owns && wait <= 100);
    probe();
    if (!q->count && wait) {
        assert(!q->waiter);
        q->waiter = running;
        suspend_until(now + wait);
        q->waiter = NULL;
    }
    if (!q->count) return pdFALSE;
    memcpy(out, q->data + q->head * q->size, q->size);
    q->head = (q->head + 1) % q->cap;
    q->count--;
    return pdPASS;
}

BaseType_t xQueueSendFromISR(QueueHandle_t q, const void *data, BaseType_t *wake)
{
    assert(q == &queues[2]);
    isr_calls++;
    return enqueue(q, data, wake);
}

void sim_yield(int wake)
{
    yields++;
    if (!wake) return;
    wake_yields++;
    if (running) suspend_until(now);
    else sim_run(now);
}

unsigned uxQueueMessagesWaiting(QueueHandle_t q) { return q->count; }
unsigned sim_depth(unsigned index) { return queues[index].count; }

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    assert(nl < 3);
    return &locks[nl++];
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t lock, TickType_t wait)
{
    assert(running && !running->owns && wait && wait <= 2);
    probe();
    if (lock->owner) {
        if (lock->owner->effective < running->base) {
            lock->owner->effective = running->base;
            boosts++;
        }
        running->blocked = lock;
        suspend_until(now + wait);
        running->blocked = NULL;
        if (lock->owner) {
            lock->owner->effective = lock->owner->base;
            return pdFALSE;
        }
    }
    takes++;
    lock->owner = running;
    running->owns = true;
    if (on_snapshot && lock == &locks[0] && running == &tasks[PROCESS]) {
        void (*isr)(void) = on_snapshot;
        on_snapshot = NULL;
        isr();
    }
    return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t lock)
{
    assert(running && lock->owner == running);
    lock->owner = NULL;
    running->owns = false;
    running->effective = running->base;
    for (unsigned i = 0; i < TASKS; ++i) {
        if (tasks[i].blocked == lock) {
            tasks[i].wake = now;
            if (tasks[i].base > running->base) suspend_until(now);
        }
    }
    return pdTRUE;
}

EventGroupHandle_t xEventGroupCreate(void) { return &event; }
EventBits_t xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits)
{
    assert(bits == (1u << (running->base - 1)));
    probe();
    return *group |= bits;
}

EventBits_t xEventGroupClearBits(EventGroupHandle_t group, EventBits_t bits)
{
    EventBits_t old = *group;
    *group &= ~bits;
    return old;
}

EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits,
                               int clear, int all, TickType_t wait)
{
    assert(!wait && clear && all && running == &tasks[WATCHDOG]);
    probe();
    waits++;
    EventBits_t old = *group;
    if ((old & bits) == bits) xEventGroupClearBits(group, bits);
    return old;
}
