#include "w25qxx.h"

static int command(w25q_t *d, uint8_t op, uint32_t addr,
                   const uint8_t *tx, uint8_t *rx, size_t n)
{
    uint8_t cmd[] = {op, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr};
    size_t len = (op == 0x03 || op == 0x02 || op == 0x20) ? 4 : 1;
    int rc = d->bus.transaction(d->bus.ctx, cmd, len, tx, rx, n, BUS_MS);
    return rc == BUS_OK ? W25Q_OK : W25Q_ERR_IO;
}

int w25q_wait_ready(w25q_t *d, uint32_t ms)
{
    void *ctx = d->bus.ctx;
    uint32_t start = d->bus.now_ms(ctx);
    for (uint32_t i = 0; ; ++i) {
        uint8_t sr;
        int rc = command(d, 0x05, 0, NULL, &sr, 1);
        if (rc) return rc;
        if (!(sr & 1u)) return W25Q_OK;
        if (i >= ms || d->bus.now_ms(ctx) - start >= ms) return W25Q_ERR_TIMEOUT;
        d->bus.delay_ms(ctx, 1);
    }
}

int w25q_init(w25q_t *d, hal_spi_bus_t bus)
{
    *d = (w25q_t){.bus = bus};
    uint8_t id[3];
    int rc = w25q_wait_ready(d, ERASE_MS);
    if (rc) return rc;
    rc = command(d, 0x9f, 0, NULL, id, sizeof id);
    if (rc) return rc;
    if (id[0] != 0xef || (id[2] != 0x17 && id[2] != 0x18)) return W25Q_ERR_ID;
    d->capacity = UINT32_C(1) << id[2];
    return W25Q_OK;
}

static bool fits(w25q_t *d, uint32_t addr, size_t n)
{
    return addr < d->capacity && n <= d->capacity - addr;
}

int w25q_read(w25q_t *d, uint32_t addr, uint8_t *data, size_t n)
{
    if (n > 0 && !data) return W25Q_ERR_PARAM;
    if (!fits(d, addr, n)) return W25Q_ERR_RANGE;
    while (n) {
        size_t chunk = n > W25Q_PAGE ? W25Q_PAGE : n;
        int rc = w25q_wait_ready(d, PROG_MS);
        if (rc) return rc;
        rc = command(d, 0x03, addr, NULL, data, chunk);
        if (rc) return rc;
        addr += (uint32_t)chunk;
        data += chunk;
        n -= chunk;
    }
    return W25Q_OK;
}

static int modify(w25q_t *d, uint8_t op, uint32_t addr, const uint8_t *data, size_t n)
{
    uint32_t timeout = op == 0x02 ? PROG_MS : ERASE_MS;
    int rc = w25q_wait_ready(d, timeout);
    if (rc) return rc;
    rc = command(d, 0x06, 0, NULL, NULL, 0);
    if (rc) return rc;
    uint8_t sr;
    rc = command(d, 0x05, 0, NULL, &sr, 1);
    if (rc) return rc;
    if (sr & 1u) return w25q_wait_ready(d, timeout) ? W25Q_ERR_TIMEOUT : W25Q_ERR_WEL;
    if (!(sr & 2u)) return W25Q_ERR_WEL;
    rc = command(d, op, addr, data, NULL, n);
    return rc ? rc : w25q_wait_ready(d, timeout);
}

int w25q_write_bytes(w25q_t *d, uint32_t addr, const uint8_t *data, size_t n)
{
    if (n > 0 && !data) return W25Q_ERR_PARAM;
    if (!fits(d, addr, n)) return W25Q_ERR_RANGE;
    uint8_t check[W25Q_PAGE];
    for (size_t offset = 0; offset < n; ) {
        size_t chunk = n - offset > sizeof check ? sizeof check : n - offset;
        int rc = w25q_read(d, addr + (uint32_t)offset, check, chunk);
        if (rc) return rc;
        for (size_t i = 0; i < chunk; ++i)
            if (check[i] != 0xff) return W25Q_ERR_DIRTY;
        offset += chunk;
    }
    while (n) {
        size_t chunk = W25Q_PAGE - addr % W25Q_PAGE;
        if (chunk > n) chunk = n;
        int rc = modify(d, 0x02, addr, data, chunk);
        if (rc) return rc;
        data += chunk;
        addr += (uint32_t)chunk;
        n -= chunk;
    }
    return W25Q_OK;
}

int w25q_erase_sector(w25q_t *d, uint32_t addr)
{
    if (addr % W25Q_SECTOR || !fits(d, addr, W25Q_SECTOR)) return W25Q_ERR_RANGE;
    return modify(d, 0x20, addr, NULL, 0);
}
