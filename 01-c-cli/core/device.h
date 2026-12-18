#ifndef P01_DEVICE_H
#define P01_DEVICE_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { DEFAULT_INTERVAL = 2000 };
typedef struct {
    bool led;
    uint32_t interval;
    void (*set_led)(bool on);
    bool allow_exit;
} device_ctx_t;

static inline device_ctx_t device_init(void (*set_led)(bool), bool allow_exit)
{
    const device_ctx_t dev = {false, DEFAULT_INTERVAL, set_led, allow_exit};
    if (set_led != NULL) {
        set_led(false);
    }
    return dev;
}
#endif
