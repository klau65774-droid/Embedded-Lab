#include "mock_w25q.h"
#include <string.h>

void mock_power_on(mock_w25q_t *m)
{
    m->powered = true;
    m->wel = false;
    m->busy_ms = 0;
    m->cut_after = 0;
}

static uint32_t tick(void *ctx) { return ((mock_w25q_t *)ctx)->now; }

static void delay(void *ctx, uint32_t ms)
{
    mock_w25q_t *m = ctx;
    m->now += ms;
    m->busy_ms = ms < m->busy_ms ? m->busy_ms - ms : 0;
}

static int transaction(void *ctx, const uint8_t *cmd, size_t len,
                       const uint8_t *tx, uint8_t *rx, size_t n, uint32_t timeout)
{
    mock_w25q_t *m = ctx;
    if (!m->powered || !timeout || !len) return BUS_IO;
    if (*cmd == 0x05) ++m->polls;
    if (m->floating && rx) {
        memset(rx, 0xff, n);
        return BUS_OK;
    }
    if (*cmd == 0x05 && len == 1 && n == 1 && rx) {
        *rx = (uint8_t)((m->busy_ms != 0) | (m->wel ? 2u : 0u));
        return BUS_OK;
    }
    if (m->busy_ms) {
        if (rx) memset(rx, 0xff, n);
        return BUS_OK;
    }
    if (*cmd == 0x9f && len == 1 && n == 3 && rx) {
        memcpy(rx, m->id, n);
        return BUS_OK;
    }
    if (*cmd == 0x06 && len == 1 && !n) {
        ++m->wrens;
        m->wel = !m->force_wel_fail;
        return BUS_OK;
    }
    if (len != 4) return BUS_IO;
    uint32_t addr = ((uint32_t)cmd[1] << 16) | ((uint32_t)cmd[2] << 8) | cmd[3];
    uint32_t capacity = m->id[2] == 0x17 ? 1u << 23 : 1u << 24;
    if (addr >= capacity) return BUS_IO;
    if (*cmd == 0x03 && rx && n <= capacity - addr) {
        memcpy(rx, m->mem + addr, n);
        return BUS_OK;
    }
    if (!m->wel) return BUS_OK;
    if (*cmd == 0x20 && !n) {
        memset(m->mem + (addr & ~4095u), 0xff, 4096);
        ++m->erases;
        m->busy_ms = 400;
    } else if (*cmd == 0x02 && tx && n) {
        unsigned slot = m->programs++ % 2;
        m->pp_addr[slot] = addr;
        m->pp_len[slot] = n;
        for (size_t i = 0; i < n; ++i) {
            uint32_t pos = (addr & ~255u) | ((addr + (uint32_t)i) & 255u);
            m->mem[pos] &= tx[i];
            if (m->cut_after && i + 1 == m->cut_after) {
                m->powered = false;
                m->wel = false;
                return BUS_IO;
            }
        }
        m->busy_ms = 3;
    } else return BUS_IO;
    m->wel = false;
    return BUS_OK;
}

hal_spi_bus_t mock_flash_init(mock_w25q_t *m, uint8_t code)
{
    memset(m, 0, sizeof *m);
    memset(m->mem, 0xff, sizeof m->mem);
    m->id[0] = 0xef;
    m->id[1] = 0x40;
    m->id[2] = code;
    mock_power_on(m);
    return (hal_spi_bus_t){m, transaction, tick, delay};
}
