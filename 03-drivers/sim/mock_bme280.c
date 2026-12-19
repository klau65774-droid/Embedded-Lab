#include "mock_bme280.h"
#include <string.h>

static int transfer(void *ctx, uint8_t addr, uint8_t reg, bool read,
                    uint8_t *data, size_t n, uint32_t ms)
{
    mock_bme_t *m = ctx;
    m->timeout = ms;
    ++m->transfers;
    if (addr != m->addr7) {
        ++m->nacks;
        ++m->stops;
        return BUS_NACK;
    }
    if (m->fault) return m->fault;
    if (!ms || n > sizeof m->reg - reg || m->gpio) return BUS_IO;
    if (read && reg == 0xf3 && n) {
        if (m->reg[reg] & 1u) ++m->copy_busy_reads;
        if (m->reg[reg] & 8u) ++m->measure_busy_reads;
    }
    if (read) memcpy(data, m->reg + reg, n);
    else if (reg == 0xf4 && n == 1) m->reg[reg] = *data;
    else return BUS_IO;
    ++m->stops;
    return BUS_OK;
}

static int gpio_mode(void *ctx, bool enable)
{
    mock_bme_t *m = ctx;
    m->gpio = enable;
    if (!enable) ++m->reinit;
    return BUS_OK;
}

static bool level(void *ctx, bool scl)
{
    mock_bme_t *m = ctx;
    return scl ? m->scl && !m->stuck_scl : m->sda && m->pulses >= m->release_after;
}

static void drive(void *ctx, bool scl, bool sda)
{
    mock_bme_t *m = ctx;
    if (!m->gpio) return;
    if (!m->scl && scl && sda) ++m->pulses;
    if (m->scl && scl && !m->sda && sda) ++m->manual_stops;
    m->scl = scl;
    m->sda = sda;
}

static void delay(void *ctx, uint32_t ms)
{
    mock_bme_t *m = ctx;
    m->elapsed_ms += ms;
    /* A set bit with no countdown models a permanently busy device. */
    if (m->copy_ms) {
        m->copy_ms = m->copy_ms > ms ? m->copy_ms - ms : 0;
        if (!m->copy_ms) m->reg[0xf3] &= (uint8_t)~1u;
    }
    if (m->measure_ms) {
        m->measure_ms = m->measure_ms > ms ? m->measure_ms - ms : 0;
        if (!m->measure_ms) m->reg[0xf3] &= (uint8_t)~8u;
    }
}

void mock_adc(mock_bme_t *m, uint32_t adc)
{
    m->reg[0xfa] = (uint8_t)(adc >> 12);
    m->reg[0xfb] = (uint8_t)(adc >> 4);
    m->reg[0xfc] = (uint8_t)(adc << 4);
}

hal_i2c_bus_t mock_bme_init(mock_bme_t *m)
{
    static const uint8_t cal[] = {0x70, 0x6b, 0x43, 0x67, 0x18, 0xfc};
    *m = (mock_bme_t){.addr7 = 0x76, .scl = true, .sda = true};
    m->reg[0xd0] = 0x60;
    memcpy(m->reg + 0x88, cal, sizeof cal);
    mock_adc(m, 519888);
    return (hal_i2c_bus_t){m, transfer, delay, gpio_mode, drive, level};
}
