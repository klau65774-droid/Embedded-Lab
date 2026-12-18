#include "device_pc.h"

static void set_led(bool on)
{
    /* The logical state in device_ctx_t is the entire PC device. */
    (void)on;
}

device_ctx_t device_pc_init(void)
{
    return device_init(set_led, true);
}
