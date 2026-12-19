#ifndef HAL_BUS_H
#define HAL_BUS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { BUS_OK, BUS_IO, BUS_NACK, BUS_TIMEOUT, BUS_STUCK, BUS_BUSY };
enum { BUS_MS = 20 };
typedef struct {
    void *ctx;
    /* One complete register transaction including STOP, also on NACK. */
    int (*transfer)(void *, uint8_t addr7, uint8_t reg, bool read,
                    uint8_t *data, size_t n, uint32_t timeout_ms);
    void (*delay_ms)(void *ctx, uint32_t ms);
    int (*gpio_mode)(void *, bool enable);
    void (*drive)(void *, bool scl_release, bool sda_release);
    bool (*level)(void *, bool scl);
} hal_i2c_bus_t;

int hal_i2c_clear(const hal_i2c_bus_t *bus);

/* One CS interval: command, then optional data (at most one direction). */
typedef struct {
    void *ctx;
    int (*transaction)(void *, const uint8_t *cmd, size_t cmd_len,
                       const uint8_t *tx, uint8_t *rx, size_t n, uint32_t timeout_ms);
    uint32_t (*now_ms)(void *);
    void (*delay_ms)(void *, uint32_t);
} hal_spi_bus_t;
#endif
