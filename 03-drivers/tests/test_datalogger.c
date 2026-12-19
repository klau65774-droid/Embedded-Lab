#include "bme280.h"
#include "mock_bme280.h"
#include "mock_w25q.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef NDEBUG
#error Assertions must be enabled
#endif

static mock_w25q_t flash;
static w25q_t dev;

static void sensor_test(void)
{
    mock_bme_t m;
    bme280_t d;
    int32_t t;
    hal_i2c_bus_t bus = mock_bme_init(&m);
    assert(bme280_init(&d, bus, 0x76, BME_FORCED) == BUS_OK);
    assert(d.dig_T1 == 27504 && d.dig_T2 == 26435 && d.dig_T3 == -1000);
    assert(m.reg[0xf4] == 0x21 && bme280_sample(&d, &t) == BUS_OK);
    assert(d.t_fine == 128422 && t == 2508);
    printf("PASS 1a forced t_fine=%ld T=%ld\n", (long)d.t_fine, (long)t);
    mock_adc(&m, 400000);
    assert(bme280_init(&d, bus, 0x76, BME_NORMAL) == BUS_OK);
    assert(m.reg[0xf4] == 0x23 && bme280_sample(&d, &t) == BUS_OK);
    assert(t == -1264 && d.t_fine == -64736);
    printf("PASS 1b normal negative T=%ld\n", (long)t);
    m.reg[0xf3] = 8;
    assert(bme280_sample(&d, &t) == BUS_TIMEOUT);
    m.fault = BUS_IO;
    assert(bme280_init(&d, bus, 0x76, BME_FORCED) == BUS_IO);
    m.fault = 0;
    m.reg[0xd0] = 0x58;
    assert(bme280_init(&d, bus, 0x76, BME_FORCED) == BME_ERR_ID);
    puts("PASS 1c measuring timeout, IO error, ID 0x58 rejected");
    bus = mock_bme_init(&m);
    assert(bme280_init(&d, bus, 0x77, BME_FORCED) == BUS_NACK);
    assert(m.nacks == 1 && m.stops == 1 && m.transfers == 1 && m.timeout == BUS_MS);
    puts("PASS 1d wrong address NACK -> STOP, one transaction");
    for (unsigned i = 1; i <= 10; ++i) {
        bus = mock_bme_init(&m);
        m.release_after = i;
        assert(bme280_init(&d, bus, 0x76, BME_FORCED) == (i > 9 ? BUS_STUCK : BUS_OK));
        assert(m.pulses == (i > 9 ? 9 : i) && m.reinit == 1 && !m.gpio);
        assert(m.manual_stops == (i <= 9));
    }
    bus = mock_bme_init(&m);
    m.stuck_scl = true;
    assert(hal_i2c_clear(&bus) == BUS_STUCK && !m.pulses && m.reinit == 1);
    puts("PASS 1e SDA release pulses 1..9 + STOP + reinit, stuck SDA/SCL bounded");
}

static void raw(hal_spi_bus_t b, uint8_t op, const uint8_t *data, size_t n)
{
    uint8_t bytes[] = {op, 0, 0, 0xf8};
    assert(b.transaction(b.ctx, bytes, op == 6 ? 1 : 4, data, NULL, n, BUS_MS) == BUS_OK);
}

static void flash_test(void)
{
    hal_spi_bus_t b = mock_flash_init(&flash, 0x17);
    assert(w25q_init(&dev, b) == 0 && dev.capacity == (1u << 23));
    flash.id[0] = 0;
    assert(w25q_init(&dev, b) == W25Q_ERR_ID);
    flash.id[0] = 0xef;
    flash.id[2] = 0x16;
    assert(w25q_init(&dev, b) == W25Q_ERR_ID);
    flash.id[2] = 0x18;
    assert(w25q_init(&dev, b) == 0 && dev.capacity == (1u << 24));
    uint8_t bytes[16], result[16];
    memset(bytes, 0xaa, sizeof bytes);
    assert(w25q_write_bytes(&dev, dev.capacity - 1, bytes, 2) == W25Q_ERR_RANGE);
    puts("PASS 2a JEDEC EF/17 EF/18, bad vendor/capacity and bounds");
    raw(b, 2, bytes, 16);
    assert(!flash.programs && flash.mem[248] == 0xff);
    raw(b, 6, NULL, 0);
    raw(b, 2, bytes, 16);
    assert(!flash.wel && flash.programs == 1 && flash.mem[256] == 0xff);
    assert(!memcmp(flash.mem, bytes, 8) && !memcmp(flash.mem + 248, bytes, 8));
    b.delay_ms(&flash, 3);
    bytes[0] = 0x55;
    raw(b, 2, bytes, 1);
    assert(flash.mem[248] == 0xaa);
    raw(b, 6, NULL, 0);
    raw(b, 2, bytes, 1);
    assert(flash.mem[248] == 0);
    b.delay_ms(&flash, 3);
    raw(b, 0x20, NULL, 0);
    assert(!flash.erases && !flash.mem[248]);
    puts("PASS 2b no WREN ignored, page wrap to 0, AA & 55 = 00, WEL reset");
    flash.mem[4095] = flash.mem[4096] = 0;
    uint32_t start = flash.now;
    assert(w25q_erase_sector(&dev, 0) == 0 && !flash.wel && flash.now - start == 400);
    for (unsigned i = 0; i < 4096; ++i) assert(flash.mem[i] == 0xff);
    assert(!flash.mem[4096] && flash.erases == 1);
    puts("PASS 2c 4096-byte erase, neighbor intact, WEL reset");
    flash.mem[263] = 0;
    assert(w25q_write_bytes(&dev, 248, bytes, 16) == W25Q_ERR_DIRTY);
    assert(flash.mem[248] == 0xff && flash.programs == 2);
    puts("PASS 2d dirty second page rejected before first PP");
    flash.mem[263] = 0xff;
    unsigned before = flash.wrens;
    start = flash.now;
    assert(!w25q_write_bytes(&dev, 248, bytes, 16));
    assert(flash.wrens - before == 2 && flash.programs == 4 && !flash.wel);
    assert(flash.pp_addr[0] == 248 && flash.pp_addr[1] == 256);
    assert(flash.pp_len[0] == 8 && flash.pp_len[1] == 8 && flash.now - start == 6);
    assert(!w25q_read(&dev, 248, result, 16) && !memcmp(result, bytes, 16));
    for (unsigned i = 0; i < 8; ++i) assert(flash.mem[i] == 0xff);
    puts("PASS 2e 0x00F8+8 0x0100+8 WREN=2 PP=2 BUSY=6ms head intact");
    flash.floating = true;
    flash.now = UINT32_MAX - 4;
    start = flash.now;
    before = flash.polls;
    assert(w25q_write_bytes(&dev, 0, bytes, 16) == W25Q_ERR_TIMEOUT);
    assert(flash.now - start == 10 && flash.polls - before == 11);
    start = flash.now;
    assert(w25q_erase_sector(&dev, 0) == W25Q_ERR_TIMEOUT);
    assert(flash.now - start == 1000 && flash.polls - before == 1012);
    puts("PASS 2f MISO FF -> W25Q_ERR_TIMEOUT 10/1000ms (11/1001 SR reads)");
}


#if STAGE >= 2
#include "datalog.h"

static void fresh(datalog_t *log)
{
    assert(!w25q_init(&dev, mock_flash_init(&flash, 0x17)));
    assert(log_mount(log, &dev, 0, 2, NULL) == LOG_OK);
}

static uint32_t bad_addr;
static void report_bad(uint32_t addr) { bad_addr = addr; }

/* Independent bit-serial CCITT reference, driven by input bits. */
static void expected(log_bytes_t out, uint32_t seq, uint32_t ts, int16_t t, uint16_t flags)
{
    out[0] = 0x5a;
    out[1] = 0xa5;
    for (unsigned i = 0; i < 4; ++i) {
        out[2+i] = (uint8_t)seq;
        out[6+i] = (uint8_t)ts;
        seq /= 256;
        ts /= 256;
    }
    out[10] = (uint8_t)t;
    out[11] = (uint8_t)((uint16_t)t / 256);
    out[12] = (uint8_t)flags;
    out[13] = (uint8_t)(flags / 256);
    unsigned reg = 65535;
    for (unsigned i = 0; i < 112; ++i) {
        unsigned bit = (out[i / 8] >> (7 - i % 8)) & 1u;
        unsigned feedback = bit ^ (reg >> 15);
        reg = (reg * 2) & 65535u;
        if (feedback) reg ^= 0x1021;
    }
    out[14] = (uint8_t)reg;
    out[15] = (uint8_t)(reg / 256);
}

static void roundtrip(void)
{
    datalog_t log;
    fresh(&log);
    assert(log_crc16((const uint8_t *)"123456789", 9) == 0x29b1);
    for (uint32_t i = 1; i <= 300; ++i)
        assert(!log_append(&log, 0x89abcdefu + i, (int16_t)((int)i - 150),
                           (uint16_t)(0xab00u ^ i)));
    for (uint32_t i = 1; i <= 300; ++i) {
        uint32_t addr = 16 * (i - 1);
        log_record_t r;
        log_bytes_t bytes;
        int16_t temp = (int16_t)((int)i - 150);
        uint16_t flags = (uint16_t)(0xab00u ^ i);
        expected(bytes, i, 0x89abcdefu + i, temp, flags);
        assert(!memcmp(bytes, flash.mem + addr, 16));
        assert(log_read(&log, addr, &r) == SLOT_VALID);
        assert(r.seq == i && r.timestamp_s == 0x89abcdefu + i);
        assert(r.temp_c_x100 == temp && r.flags == flags);
    }
    puts("PASS 3 CRC check=29B1 records=300 bytes=4800 pages=19 sectors=2 fields+bytes");
    flash.powered = false;
    mock_power_on(&flash);
    hal_spi_bus_t b = dev.bus;
    assert(!w25q_init(&dev, b));
    datalog_t restarted;
    assert(!log_mount(&restarted, &dev, 0, 2, NULL));
    assert(restarted.last_valid_seq == 300 && restarted.next_seq == 301);
    assert(!restarted.corrupt_cnt && restarted.write_addr == 4800);
    assert(!log_append(&restarted, 42, -1, 0));
    log_record_t r;
    assert(log_read(&restarted, 4800, &r) == SLOT_VALID && r.seq == 301);
    puts("PASS 4 reboot last=300 addr=4800 appended=301");
}

static void torn(void)
{
    datalog_t log;
    fresh(&log);
    for (unsigned i = 1; i <= 50; ++i) assert(!log_append(&log, i, 100, 0));
    uint8_t history[800];
    memcpy(history, flash.mem, sizeof history);
    flash.cut_after = 7;
    assert(log_append(&log, 0x12345678, 123, 0) == LOG_ERR_IO && !flash.powered);
    assert(log.state == STORAGE_OFFLINE && log.next_seq == 51);
    log_bytes_t dirty = {0x5a, 0xa5, 51, 0, 0, 0, 0x78};
    memset(dirty + 7, 0xff, 9);
    assert(!memcmp(dirty, flash.mem + 800, 16));
    for (unsigned i = 816; i < 8192; ++i) assert(flash.mem[i] == 0xff);
    mock_power_on(&flash);
    assert(!log_mount(&log, &dev, 0, 2, report_bad));
    assert(log.corrupt_cnt == 1 && bad_addr == 800 && log.last_corrupt_addr == 800);
    assert(log.last_valid_seq == 50 && log.next_seq == 51 && log.write_addr == 816);
    log_record_t r;
    assert(log_read(&log, 800, &r) == SLOT_CORRUPT_TORN);
    assert(!log_append(&log, 99, -400, 0));
    assert(log_read(&log, 816, &r) == SLOT_VALID && r.seq == 51);
    assert(!memcmp(dirty, flash.mem + 800, 16) && !memcmp(history, flash.mem, 800));
    assert(!log_mount(&log, &dev, 0, 2, NULL) && log.next_seq == 52 && log.corrupt_cnt == 1);
    puts("PASS 5 cut=7 SLOT_CORRUPT_TORN@800 corrupt_cnt=1 last=50 resumed=51@816 intact");
}

static void corruption(void)
{
    datalog_t log;
    fresh(&log);
    for (unsigned i = 1; i <= 100; ++i) assert(!log_append(&log, i, -17, 0));
    flash.mem[36 * 16 + 10] ^= 1;
    unsigned failures = 0;
    for (unsigned i = 0; i < 100; ++i) {
        log_record_t r;
        slot_t slot = log_read(&log, 16 * i, &r);
        if (slot == SLOT_CORRUPT_TORN) {
            assert(i + 1 == 37);
            ++failures;
        } else assert(slot == SLOT_VALID && r.seq == i + 1);
    }
    assert(failures == 1 && !log_mount(&log, &dev, 0, 2, report_bad));
    assert(bad_addr == 576 && log.corrupt_cnt == 1 && log.next_seq == 101);
    puts("PASS 6 one bit flipped: CRC failure seq=37 addr=576 only, next=101");
}

static void full(void)
{
    datalog_t log;
    fresh(&log);
    uint8_t first[4096];
    for (unsigned i = 1; i <= 256; ++i) assert(!log_append(&log, i, -123, 0));
    memcpy(first, flash.mem, sizeof first);
    for (unsigned i = 257; i <= 512; ++i) assert(!log_append(&log, i, -123, 0));
    assert(log.state == STORAGE_FULL && log.write_addr == 8192);
    assert(log_append(&log, 513, 0, 0) == LOG_ERR_FULL);
    assert(!log_mount(&log, &dev, 0, 2, NULL) && log.state == STORAGE_FULL);
    assert(log_append(&log, 514, 0, 0) == LOG_ERR_FULL);
    assert(!flash.erases && flash.programs == 512 && flash.wrens == 512);
    unsigned changed = 0;
    for (unsigned i = 0; i < sizeof first; ++i) changed += first[i] != flash.mem[i];
    assert(changed == 0);
    printf("PASS 7 STORAGE_FULL slots=512 LOG_ERR_FULL before+after reboot sector0 changed=%u erase=0\n", changed);
}

static void nonmonotonic(void)
{
    datalog_t log;
    fresh(&log);
    for (uint32_t i = 1; i <= 50; ++i) assert(!log_append(&log, i, 1234, 0));
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t addr = 800 + i * LOG_SIZE;
        log_record_t bad = {.seq = i ? 50 : 10}, decoded;
        log_bytes_t bytes;
        log_encode(bytes, &bad);
        assert(!w25q_write_bytes(&dev, addr, bytes, sizeof bytes));
        assert(log_read(&log, addr, &decoded) == SLOT_VALID && decoded.seq == bad.seq);
        assert(!log_mount(&log, &dev, 0, 2, report_bad));
        assert(log.last_valid_seq == 50 && log.next_seq == 51);
        assert(log.corrupt_cnt == i + 1 && bad_addr == addr && log.write_addr == addr + 16);
    }
    assert(!log_append(&log, 51, 1234, 0));
    assert(!log_mount(&log, &dev, 0, 2, NULL));
    assert(log.next_seq == 52 && log.corrupt_cnt == 2);
    puts("PASS R1 valid CRC seq=50,10,50: backward+duplicate skipped, resumed=51@832");
}

static void tear_and_reboot(datalog_t *log)
{
    uint32_t addr = log->write_addr;
    flash.cut_after = 7;
    assert(log_append(log, 0x12345678, 123, 0) == LOG_ERR_IO && !flash.powered);
    assert(flash.mem[addr + 6] == 0x78);
    for (unsigned i = 7; i < 16; ++i) assert(flash.mem[addr + i] == 0xff);
    mock_power_on(&flash);
    assert(!log_mount(log, &dev, 0, 2, report_bad));
    log_record_t r;
    assert(log_read(log, addr, &r) == SLOT_CORRUPT_TORN);
    assert(log->last_corrupt_addr == addr && bad_addr == addr && log->write_addr == addr + 16);
}

static void torn_boundaries(void)
{
    datalog_t log;
    log_record_t r;
    uint8_t saved[64];
    fresh(&log);
    tear_and_reboot(&log);
    assert(log.corrupt_cnt == 1 && log.last_valid_seq == 0 && log.next_seq == 1);
    memcpy(saved, flash.mem, 16);
    assert(!log_append(&log, 7, 321, 0));
    assert(log_read(&log, 16, &r) == SLOT_VALID && r.seq == 1 && r.timestamp_s == 7);
    assert(!memcmp(saved, flash.mem, 16));
    puts("PASS R2 torn slot0@0 corrupt=1 resumed=1@16 dirty unchanged");

    fresh(&log);
    assert(!log_append(&log, 1, 123, 0) && !log_append(&log, 2, 123, 0));
    tear_and_reboot(&log);
    assert(log.corrupt_cnt == 1 && log.next_seq == 3);
    tear_and_reboot(&log);
    assert(log.corrupt_cnt == 2 && log.last_valid_seq == 2 && log.next_seq == 3);
    memcpy(saved, flash.mem, 64);
    assert(!log_append(&log, 3, -123, 0));
    assert(!memcmp(saved, flash.mem, 64));
    assert(log_read(&log, 64, &r) == SLOT_VALID && r.seq == 3 && r.temp_c_x100 == -123);
    assert(!log_mount(&log, &dev, 0, 2, NULL) && log.corrupt_cnt == 2 && log.next_seq == 4);
    puts("PASS R3 consecutive torn slots@32,48 corrupt=2 resumed=3@64 history unchanged");
}
#endif

static void adc_and_status(void)
{
    mock_bme_t m;
    bme280_t d;
    hal_i2c_bus_t bus = mock_bme_init(&m);
    m.reg[0xf3] = 1;
    m.copy_ms = 3;
    assert(!bme280_init(&d, bus, 0x76, BME_FORCED));
    assert(m.copy_busy_reads == 3 && !m.reg[0xf3] && m.elapsed_ms == 13);
    m.reg[0xf3] = 8;
    m.measure_ms = 14;
    int32_t t;
    assert(!bme280_sample(&d, &t) && t == 2508);
    assert(m.measure_busy_reads == 4 && !m.reg[0xf3] && m.elapsed_ms == 27);
    puts("PASS R4 F3 bit0 busy reads=3 bit3 busy reads=4 -> ready T=2508 elapsed=27ms");
    assert(bme280_compensate_temp_int32(&d, 0x00000000u) == -14088 && d.t_fine == -721301);
    assert(bme280_compensate_temp_int32(&d, 0x000fffffu) == 18755 && d.t_fine == 960246);
    assert(bme280_compensate_temp_int32(&d, 0xffffffffu) == 18755 && d.t_fine == 960246);
    puts("PASS R5 ADC 00000000=-14088 000FFFFF=18755 FFFFFFFF=18755");
}

static void flash_guards(void)
{
    assert(!w25q_init(&dev, mock_flash_init(&flash, 0x17)));
    unsigned polls = flash.polls;
    assert(w25q_read(&dev, 0, NULL, 1) == W25Q_ERR_PARAM);
    assert(w25q_write_bytes(&dev, 0, NULL, 1) == W25Q_ERR_PARAM);
    assert(!w25q_read(&dev, 0, NULL, 0) && !w25q_write_bytes(&dev, 0, NULL, 0));
    assert(flash.polls == polls && !flash.wrens);
    flash.force_wel_fail = true;
    uint8_t data = 0;
    assert(w25q_write_bytes(&dev, 0, &data, 1) == W25Q_ERR_WEL);
    assert(w25q_erase_sector(&dev, 0) == W25Q_ERR_WEL);
    assert(flash.wrens == 2 && !flash.wel && !flash.programs && !flash.erases);
    assert(flash.mem[0] == 0xff);
    flash.force_wel_fail = false;
    assert(!w25q_write_bytes(&dev, 0, &data, 1) && !flash.mem[0]);
    puts("PASS R6 NULL nonzero=ERR_PARAM zero=noop WEL failure PP/SE blocked then recovered");
}

#if STAGE >= 3
#include "stm32f4xx_hal.h"
#endif

int main(void)
{
    sensor_test();
    flash_test();
    adc_and_status();
    flash_guards();
#if STAGE >= 2
    roundtrip();
    torn();
    corruption();
    full();
    nonmonotonic();
    torn_boundaries();
#endif
#if STAGE >= 3
    hal_stub_test();
#endif
    printf("M%d PASS\n", STAGE);
    return 0;
}
