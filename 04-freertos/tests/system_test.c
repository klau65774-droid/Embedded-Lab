#include "sim.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static char response[768];
static RamStore flash;
static bool reject_tx;
static unsigned response_ms, serial, replies, last_written, attempts, fail_at;

static bool tx(const char *s)
{
    assert(strlen(s) < sizeof response);
    if (reject_tx) return false;
    snprintf(response, sizeof response, "%s", s);
    response_ms = xTaskGetTickCount();
    replies++;
    return true;
}

static bool write_record(const Record *r)
{
    assert(r->raw.seq > last_written);
    last_written = r->raw.seq;
    if (++attempts == fail_at) return false;
    ram_write(&flash, r);
    return true;
}

static void inject(const char *s)
{
    while (*s) {
        Rx e = {xTaskGetTickCount(), serial++, (uint8_t)*s++};
        assert(uart_rx_isr(e) == pdPASS);
    }
}

static void request(unsigned at, const char *s, const char *prefix)
{
    sim_run(at);
    unsigned before = replies;
    inject(s);
    sim_run(at + 10);
    assert(replies == before + 1 && !strncmp(response, prefix, strlen(prefix)));
}

static void start(unsigned period)
{
    Board io = {tx, write_record};
    assert(!app_create(io, 19));
    assert(app_create(io, period));
    assert(!app_create(io, period));
}

static void interrupt_process(void)
{
    unsigned before = wake_yields;
    inject("TELE\n");
    assert(wake_yields > before);
}

static void basic(void)
{
    start(0);
    sim_preempt_snapshot(interrupt_process);
    inject("PING\nPING\n");
    sim_run(0);
    assert(boosts == 1 && replies == 3 && strstr(response, "SIM_SOURCE seq=1 "));
    sim_run(11);
    inject("PING\nTELE\n");
    assert(replies == 5 && response_ms == 11 && wake_yields > 0);
    assert(registers.PR == 5 && registers.RLR == 1023 && registers.KR == 0xAAAA);
    assert(iwdg_ms(47000) == 2788 && iwdg_ms(32000) == 4096 && iwdg_ms(17000) == 7710);
    registers.KR = 0;
    request(989, "STATUS\n", "submitted=1 ");
    assert(strstr(response, "Words/") && strstr(response, "Bytes"));
    assert(!registers.KR);
    sim_run(1000);
    assert(registers.KR == 0xAAAA);
    request(1101, "SLOW_STORE 501\n", "ERR");
    sim_run(1120);
    sim_hold(TX_MUTEX, true);
    inject("PING\n"); /* Stall Comm while filling RX. */
    for (unsigned i = 0; i < 128; ++i) inject("X");
    assert(uart_rx_isr((Rx){1120, serial++, 'Y'}) == pdFALSE);
    sim_run(1122);
    sim_hold(TX_MUTEX, false);
    assert(app_metrics().tx_lost == 1);
    sim_run(1200);
    request(1201, "STOP_PROD\n", "ERR");
    sim_run(4100);
    Metrics m = app_metrics();
    assert(m.samples == 3 && m.sample_interval_min_ms == 2000 && m.write_ok == 3);
    assert(m.feeds == 4 && !m.refusals && waits == 4 && yields == isr_calls);
    printf("[SIM] E5 threads=5 default_ms=%u feeds=%u ISR=%u yields=%u wake_yields=%u mutex_takes=%u boosts=%u waits=%u\n",
           m.sample_interval_min_ms, m.feeds, isr_calls, yields, wake_yields, takes, boosts, waits);
    registers.KR = 0;
    vApplicationMallocFailedHook();
    sim_run(5000);
    assert(!registers.KR && app_fault == 1);
    sim_stop();
    registers.SR = 3;
    assert(!iwdg_start());
    if (setjmp(halt_env) == 0) vApplicationStackOverflowHook(NULL, NULL);
    assert(app_fault == 2);
    puts("[SIM] E5 overflow halt, malloc fault, IWDG busy timeout, RX overflow rejection OK");
}

#if STAGE >= 3
static void check_ledger(void)
{
    Metrics m = app_metrics();
    assert(balanced(&m));
    assert(m.samples == m.submitted + sim_depth(0) + m.raw_lost);
    assert(m.in_queue_now == sim_depth(1) || m.in_queue_now == sim_depth(1) + 1);
}

static void steady(void)
{
    start(50);
    request(10001, "STATUS\n", "submitted=201 ");
    Metrics m = app_metrics();
    assert(m.sample_interval_min_ms == 50 && m.sample_interval_max_ms == 50);
    assert(m.feeds == 10 && !m.refusals && !m.dropped_full && !m.raw_lost);
    assert(m.write_ok == 201 && !m.in_queue_now);
    for (unsigned i = 0; i < TASKS; ++i) {
        char pair[64];
        unsigned w = m.stack_words[i];
        snprintf(pair, sizeof pair, "%s=%u Words/%u Bytes", task_names[i], w, w * 4);
        assert(w && w < (i == COMM ? 1536u : 768u) && strstr(response, pair));
    }
    check_ledger();
    printf("[SIM] E1 period_ms=50 jitter_min/max_ms=0/0 %s\n", response);
    sim_stop();
}

static void ping_train(unsigned base, bool pressure)
{
    unsigned bins[11] = {0}, initial_wakes = wake_yields;
    for (unsigned i = 0; i < WINDOW; ++i) {
        unsigned at = base + 21 * i;
        sim_run(at);
        assert((sim_depth(1) >= STORE_CAP / 2) == pressure);
        unsigned before = replies;
        inject("PING\n");
        sim_run(at + 10);
        assert(replies == before + 1 && !strcmp(response, "PONG"));
        assert(response_ms == at);
        bins[response_ms - at]++;
        check_ledger();
    }
    unsigned count = 0, rank = 0;
    while (100 * count < 95 * WINDOW) count += bins[rank++];
    Metrics m = app_metrics();
    unsigned p95 = pressure ? m.comm_rtt_backpressure_p95_ms : m.comm_rtt_normal_p95_ms;
    assert(rank - 1 == p95 && wake_yields > initial_wakes);
    printf("[SIM] E3 pressure=%u probes=%u wake_yields=%u bins_ms_0_to_10=",
           (unsigned)pressure, WINDOW, wake_yields - initial_wakes);
    for (unsigned i = 0; i <= 10; ++i) printf("%u%s", bins[i], i == 10 ? "\n" : ",");
}

static void report(const char *phase)
{
    Metrics m = app_metrics();
    check_ledger();
    printf("[SIM] E2 %s t=%u submitted=%u write_ok=%u write_fail=%u dropped_full=%u "
           "in_queue_now=%u raw=%u store=%u peaks=%u/%u raw_lost=%u\n",
           phase, xTaskGetTickCount(), m.submitted, m.write_ok, m.write_fail,
           m.dropped_full, m.in_queue_now, sim_depth(0), sim_depth(1),
           m.queue_raw_peak, m.queue_store_peak, m.raw_lost);
}

static void load_test(void)
{
    start(20);
    fail_at = 42;
    ping_train(11, false);
    Metrics normal = app_metrics();
    report("normal");
    assert(!normal.dropped_full && normal.write_fail == 1);
    request(3001, "SLOW_STORE 300\n", "OK");
    ping_train(3501, true);
    Metrics slow = app_metrics();
    report("slow");
    assert(slow.dropped_full && slow.queue_store_peak == STORE_CAP);
    assert(slow.in_queue_now == STORE_CAP + 1 && !slow.raw_lost);
    assert(slow.sample_interval_min_ms == 20 && slow.sample_interval_max_ms == 20);
    assert(slow.comm_rtt_backpressure_p95_ms <= normal.comm_rtt_normal_p95_ms + 1);
    printf("[SIM] E3 comm_rtt_normal_p95_ms=%u comm_rtt_backpressure_p95_ms=%u "
           "sample_interval_min/max_ms=%u/%u\n", normal.comm_rtt_normal_p95_ms,
           slow.comm_rtt_backpressure_p95_ms, slow.sample_interval_min_ms,
           slow.sample_interval_max_ms);
    request(7001, "TELE\n", "SIM_SOURCE seq=351 ");
    assert(last_written < 351);
    printf("[SIM] E2 during drops %s last_written=%u\n", response, last_written);
    request(8001, "SLOW_STORE 0\n", "OK");
    report("restore");
    request(8041, "STOP_PROD\n", "OK");
    report("stop");
    unsigned produced = app_metrics().samples;
    assert(app_metrics().in_queue_now > 0);
    sim_run(10000);
    report("drained");
    Metrics m = app_metrics();
    assert(!sim_depth(0) && !sim_depth(1) && !sim_depth(2));
    assert(!m.in_queue_now && !m.raw_lost && !m.tx_lost && !m.snapshot_miss);
    assert(m.samples == produced && produced == m.submitted && m.feeds == 10);
    assert(m.submitted == m.write_ok + m.write_fail + m.dropped_full);
    assert(attempts == m.write_ok + m.write_fail && m.write_fail == 1);
    assert(flash.writes == m.write_ok);
    uint32_t previous = 0;
    unsigned gaps = 0;
    for (unsigned i = flash.writes - 64; i < flash.writes; ++i) {
        Record r = flash.slots[i % 64];
        assert(r.raw.seq > previous && r.raw.ms == (r.raw.seq - 1) * 20);
        if (previous && r.raw.seq != previous + 1) gaps++;
        previous = r.raw.seq;
    }
    assert(gaps && previous == last_written);
    printf("[SIM] E2 RAM last64 ordered gaps=%u final_seq=%u\n", gaps, previous);
    printf("[SIM] E2 error=0 attempts=%u feeds=%u\n", attempts, m.feeds);
    sim_stop();
}

static void lock_faults(void)
{
    start(20);
    sim_run(1);
    sim_hold(SNAPSHOT_MUTEX, true);
    inject("TELE\n");
    sim_run(2);
    assert(!replies);
    sim_run(3);
    assert(response_ms == 3 && !strcmp(response, "ERR") && app_metrics().snapshot_miss == 1);
    sim_hold(SNAPSHOT_MUTEX, false);

    sim_hold(TX_MUTEX, true);
    inject("PING\n");
    sim_run(5);
    assert(app_metrics().tx_lost == 1 && replies == 1);
    sim_hold(TX_MUTEX, false);
    reject_tx = true;
    inject("PING\n");
    reject_tx = false;
    assert(app_metrics().tx_lost == 2 && replies == 1);

    sim_hold(SPI_MUTEX, true);
    sim_run(21);
    assert(app_metrics().in_queue_now == 1 && !app_metrics().write_fail);
    sim_run(22);
    sim_hold(SPI_MUTEX, false);
    assert(app_metrics().write_fail == 1 && attempts == 1);
    sim_hold(SNAPSHOT_MUTEX, true);
    sim_run(42);
    sim_hold(SNAPSHOT_MUTEX, false);
    assert(app_metrics().snapshot_miss == 2);
    request(43, "STOP_PROD\n", "OK");
    sim_run(1100);
    Metrics m = app_metrics();
    check_ledger();
    assert(!m.in_queue_now && !sim_depth(0) && !sim_depth(1) && !sim_depth(2));
    assert(m.submitted == m.write_ok + m.write_fail + m.dropped_full);
    assert(m.feeds == 1 && m.submitted == 3 && m.write_ok == 2);
    printf("[SIM] locks TELE=ERR wait_ms=2 snapshot_miss=%u tx_lost=%u "
           "submitted=%u write_ok=%u write_fail=%u dropped_full=%u in_queue_now=%u error=0\n",
           m.snapshot_miss, m.tx_lost, m.submitted, m.write_ok, m.write_fail,
           m.dropped_full, m.in_queue_now);
    sim_stop();
}

static void fault(unsigned id)
{
    assert(id < WATCHDOG);
    start(50);
    sim_run(999);
    sim_freeze(id);
    sim_run(1000);
    assert(app_metrics().feeds == 1);
    registers.KR = 0;
    sim_run(2000);
    Metrics m = app_metrics();
    assert(m.missing == (1u << id) && !strcmp(m.missing_names, task_names[id]));
    assert(!registers.KR && m.feeds == 1 && m.refusals == 1);
    sim_run(3000);
    assert(!registers.KR && app_metrics().refusals == 2);
    printf("[SIM] E4 first_failed_window_end_ms=2000 missing=%s mask=0x%02x "
           "feeds_after_fault=0 refusals=2\n", m.missing_names, m.missing);
    sim_stop();
}
#endif
int main(int argc, char **argv)
{
    setbuf(stdout, NULL);
    puts("[SIM] SIM_SOURCE virtual_ms; stack proxy only; UNVERIFIED_HW");
    if (argc == 1) basic();
#if STAGE >= 3
    else if (!strcmp(argv[1], "load")) load_test();
    else if (!strcmp(argv[1], "steady")) steady();
    else if (!strcmp(argv[1], "locks")) lock_faults();
    else fault((unsigned)(argv[1][0] - '0'));
#else
    (void)argv;
#endif
    return 0;
}
