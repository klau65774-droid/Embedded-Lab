#include "../core/cli.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned calls;
static bool pin;

static void drive(bool on)
{
    ++calls;
    pin = on;
}

int main(void)
{
    device_ctx_t dev = device_init(drive, false);
    char out[CLI_REPLY_CAP];
    assert(cli_execute("LED ON", &dev, out, 10) == CLI_OUTPUT_ERROR);
    assert(!dev.led && !pin && calls == 1 && out[0] == '\0');
    assert(cli_execute("LED ON", &dev, out, 11) == CLI_REPLY);
    assert(dev.led && pin && calls == 2 && strcmp(out, "OK LED=ON\n") == 0);
    assert(cli_execute("RESET", &dev, out, 0) == CLI_OUTPUT_ERROR);
    assert(cli_execute("SET INTERVAL 500", &dev, out, 3) == CLI_OUTPUT_ERROR);
    assert(dev.led && pin && calls == 2 && dev.interval == 2000);
    const struct { const char *line; const char *expected; } cases[] = {
        {"EXIT", "ERR CMD\n"}, {"LED OFF X", "ERR ARG\n"},
        {"SET INTERVAL 4294967796", "ERR RANGE\n"},
        {"SET INTERVAL 9999999999999abc", "ERR ARG\n"},
        {"SET INTERVAL 123 X Y", "ERR ARG\n"}, {"RESET NOW", "ERR ARG\n"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        assert(cli_execute(cases[i].line, &dev, out, sizeof out) == CLI_REPLY);
        assert(strcmp(out, cases[i].expected) == 0);
        assert(dev.led && pin && calls == 2 && dev.interval == 2000);
    }
    puts("PASS exact fit / truncation / zero capacity / no mutation / decimal guard / EXIT disabled");
    return 0;
}
