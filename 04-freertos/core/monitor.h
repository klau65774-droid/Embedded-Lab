#ifndef MONITOR_H
#define MONITOR_H
#include <stdbool.h>
#include <stdint.h>

enum { STORE, PROCESS, COMM, SAMPLE, WATCHDOG, TASKS, ALL_BEATS = 15,
       RAW_CAP = 8, STORE_CAP = 8, WINDOW = 128, SUPERVISION_MS = 1000 };
extern const char *const task_names[TASKS];
typedef struct { uint32_t seq, ms, value; } Raw;
typedef struct { Raw raw; uint32_t filtered; bool alarm; } Record;
typedef struct {
    uint32_t submitted, write_ok, write_fail, dropped_full, in_queue_now;
    uint32_t queue_raw_peak, queue_store_peak, raw_lost, snapshot_miss, tx_lost;
    uint32_t sample_interval_min_ms, sample_interval_max_ms, samples, last_ms;
    uint32_t comm_rtt_normal_p95_ms, comm_rtt_backpressure_p95_ms;
    uint32_t stack_words[TASKS], feeds, refusals, missing;
    char missing_names[72];
} Metrics;
typedef struct { uint32_t values[WINDOW], count, next; } Latency;
typedef struct { bool stopped; uint32_t slow_ms; } Control;
typedef struct { char text[32]; unsigned used; bool reject; } Line;
typedef enum { MORE, BAD, PING, STATUS, TELE, CHANGED } Command;

/* Optional bounded RAM storage backend, single writer. */
typedef struct { Record slots[64]; uint32_t writes; } RamStore;
void ram_write(RamStore *store, const Record *record);
Raw sim_source(uint32_t seq, uint32_t ms);
Record process_raw(Raw raw, Record previous);
void sample_observe(Metrics *m, uint32_t now, unsigned depth, bool accepted);
void submit(Metrics *m, bool accepted, unsigned depth);
void complete(Metrics *m, bool ok);
bool balanced(const Metrics *m);
uint32_t observe_rtt(Latency *series, uint32_t ms);
Command parse_byte(Line *line, Control *control, uint8_t byte);
bool supervise(Metrics *m, uint32_t bits);
#endif
