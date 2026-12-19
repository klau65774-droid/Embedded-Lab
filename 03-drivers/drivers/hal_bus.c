#include "hal_bus.h"

int hal_i2c_clear(const hal_i2c_bus_t *b)
{
    void *ctx = b->ctx;
    if (b->level(ctx, false) && b->level(ctx, true)) return BUS_OK;
    int rc = b->gpio_mode(ctx, true);
    if (rc == BUS_OK) {
        b->drive(ctx, true, true);
        for (unsigned i = 0; i < 9 && !b->level(ctx, false); ++i) {
            if (!b->level(ctx, true)) break;
            b->drive(ctx, false, true);
            b->drive(ctx, true, true);
        }
        if (b->level(ctx, true) && b->level(ctx, false)) {
            b->drive(ctx, false, true);
            b->drive(ctx, false, false);
            b->drive(ctx, true, false);
            b->drive(ctx, true, true);
        }
        if (!b->level(ctx, true) || !b->level(ctx, false)) rc = BUS_STUCK;
    }
    return b->gpio_mode(ctx, false) == BUS_OK ? rc : BUS_IO;
}
