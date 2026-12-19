#include "modbus_crc.h"
#include "modbus_rtu_slave.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "test_core line %d: %s\n", __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

static int same(mb_registers_t a, mb_registers_t b)
{
    return a.temperature == b.temperature && a.humidity == b.humidity &&
           a.threshold == b.threshold && a.led == b.led;
}

static void seal(uint8_t *frame, size_t len)
{
    const uint16_t crc = mb_crc16(frame, len - 2u);
    frame[len - 2u] = (uint8_t)crc;
    frame[len - 1u] = (uint8_t)(crc >> 8);
}

static void test_crc_and_dispatch(void)
{
    mb_registers_t regs;
    mb_registers_init(&regs);
    const mb_registers_t initial = regs;
    uint8_t rsp[MB_RTU_MAX_REPLY];
    uint8_t req[257] = {1, 3, 0, 0, 0, 4, 0x44, 0x09};
    CHECK(mb_crc16(NULL, 0) == 0xFFFFu);
    CHECK(mb_crc16((const uint8_t *)"123456789", 9) == 0x4B37u);
    CHECK(mb_crc16(req, 6) == 0x0944u);
    CHECK(mb_crc16(req, 8) == 0u);
    for (size_t len = 0; len < 4u; ++len) {
        CHECK(mb_rtu_handle(&regs, req, len, rsp, sizeof rsp) == 0);
    }
    for (size_t bit = 0; bit < 64; ++bit) {
        const uint8_t mask = (uint8_t)(1u << (bit % 8u));
        req[bit / 8] ^= mask;
        CHECK(mb_rtu_handle(&regs, req, 8, rsp, sizeof rsp) == 0);
        req[bit / 8] ^= mask;
    }
    for (unsigned id = 0; id < 256; ++id) {
        req[0] = (uint8_t)id;
        seal(req, 8);
        const size_t n = mb_rtu_handle(&regs, req, 8, rsp, sizeof rsp);
        CHECK(n == (id == 1u ? 13u : 0u));
    }
    req[0] = 1;
    for (unsigned fc = 0; fc < 256; ++fc) {
        req[1] = (uint8_t)fc;
        seal(req, 4);
        CHECK(mb_rtu_handle(&regs, req, 4, rsp, sizeof rsp) == 5u);
        CHECK(rsp[0] == 1u && rsp[1] == (fc | 0x80u));
        CHECK(rsp[2] == ((fc == 3 || fc == 6 || fc == 16) ? 3u : 1u));
        CHECK(mb_crc16(rsp, 5) == 0u);
    }
    seal(req, 257);
    CHECK(mb_rtu_handle(&regs, req, 257, rsp, sizeof rsp) == 0);
    CHECK(same(regs, initial));
    puts("crc 01 03 00 00 00 04 -> 44 09 | single-bit mutations=64 units=256 functions=256");
}

static void test_values(void)
{
    mb_registers_t base;
    mb_registers_init(&base);
    base.temperature = INT16_MIN;
    base.humidity = UINT16_MAX;
    uint16_t words[4];
    CHECK(mb_read(&base, 0, 4, words) == MB_OK);
    CHECK(words[0] == 0x8000 && words[1] == 0xFFFF);
    for (uint32_t raw = 0; raw <= UINT16_MAX; ++raw) {
        const uint16_t word = (uint16_t)raw;
        const int valid = raw <= 800 || raw >= 65336;
        mb_registers_t regs = base;
        CHECK(mb_write(&regs, 2, 1, &word) == (valid ? MB_OK : MB_ILLEGAL_VALUE));
        CHECK(valid ? ((uint16_t)regs.threshold == word) : same(regs, base));
        regs = base;
        const uint16_t pair[] = {0xFFC9u, word};
        CHECK(mb_write(&regs, 2, 2, pair) == (raw <= 1 ? MB_OK : MB_ILLEGAL_VALUE));
        CHECK(raw <= 1 ? (regs.threshold == -55 && regs.led == raw) : same(regs, base));
        CHECK(regs.temperature == INT16_MIN && regs.humidity == UINT16_MAX);
        CHECK(mb_read(&regs, word, 1, words) == (raw < 4 ? MB_OK : MB_ILLEGAL_ADDRESS));
    }
    puts("register map: 65536 threshold words, 65536 LED words, 65536 read offsets");
}

static void test_batch(void)
{
    mb_registers_t regs;
    mb_registers_init(&regs);
    const mb_registers_t initial = regs;
    uint8_t req[256] = {1, 16, 0, 2, 0, 2, 4, 0, 250, 0, 2, 0xD3, 0x86};
    const uint8_t expected[] = {1, 0x90, 3, 0x0C, 1};
    uint8_t rsp[MB_RTU_MAX_REPLY];
    CHECK(mb_rtu_handle(&regs, req, 13, rsp, sizeof rsp) == sizeof expected);
    CHECK(memcmp(rsp, expected, sizeof expected) == 0 && same(regs, initial));

    /* Give every malformed body a valid CRC. Rebuild bytes overwritten by
     * the previous length's CRC, so only the chosen framing field varies. */
    for (size_t n = 4; n <= sizeof req; ++n) {
        for (unsigned bc = 0; bc <= 255; ++bc) {
            const uint8_t body[] = {1, 16, 0, 2, 0, 2, (uint8_t)bc, 0, 250, 0, 1};
            memcpy(req, body, sizeof body);
            seal(req, n);
            if (n == 13 && bc == 4) {
                CHECK(mb_rtu_handle(&regs, req, n, rsp, sizeof rsp) == 8);
                CHECK(regs.threshold == 250 && regs.led == 1);
                regs = initial;
                continue;
            }
            CHECK(mb_rtu_handle(&regs, req, n, rsp, sizeof rsp) == 5);
            CHECK(memcmp(rsp, expected, sizeof expected) == 0 && same(regs, initial));
        }
    }
    /* A legal, maximal 123-register request still doesn't fit the map. */
    req[5] = 123;
    req[6] = 246;
    seal(req, 255);
    CHECK(mb_rtu_handle(&regs, req, 255, rsp, sizeof rsp) == 5u && rsp[2] == 2);
    CHECK(same(regs, initial));

    req[5] = 2;
    req[6] = 4;
    req[10] = 1;
    seal(req, 13);
    for (size_t cap = 0; cap < 8; ++cap) {
        CHECK(mb_rtu_handle(&regs, req, 13, rsp, cap) == 0 && same(regs, initial));
    }
    CHECK(mb_rtu_handle(&regs, req, 13, rsp, 8) == 8);
    CHECK(regs.threshold == 250 && regs.led == 1);
    CHECK(memcmp(rsp, req, 6) == 0 && mb_crc16(rsp, 8) == 0);
    puts("FC10: CRC-valid length/count pairs=64768 | invalid LED, max qty, short output, commit");
}

int main(void)
{
    test_crc_and_dispatch();
    test_values();
    test_batch();
    printf("core checks=%lu\n", checks);
    return 0;
}
