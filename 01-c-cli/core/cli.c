#include "cli.h"
#include <string.h>
#include <stdio.h>

typedef enum {
    HELP, VERSION, STATUS, LED_VALUE, INTERVAL_VALUE, RESET, BYE,
    BAD_CMD, BAD_ARG, BAD_RANGE
} reply_t;

typedef reply_t (*handler_t)(device_ctx_t *next, const char *const *args);
typedef struct {
    const char *name;
    size_t argc;
    handler_t run;
} command_t;

static reply_t help_cmd(device_ctx_t *next, const char *const *args)
{
    (void)next;
    (void)args;
    return HELP;
}

static reply_t version_cmd(device_ctx_t *next, const char *const *args)
{
    (void)next;
    (void)args;
    return VERSION;
}

static reply_t status_cmd(device_ctx_t *next, const char *const *args)
{
    (void)next;
    (void)args;
    return STATUS;
}

static reply_t led_cmd(device_ctx_t *next, const char *const *args)
{
    if (strcmp(args[0], "ON") == 0) {
        next->led = true;
    } else if (strcmp(args[0], "OFF") == 0) {
        next->led = false;
    } else if (strcmp(args[0], "TOGGLE") == 0) {
        next->led = !next->led;
    } else {
        return BAD_ARG;
    }
    return LED_VALUE;
}

static reply_t get_cmd(device_ctx_t *next, const char *const *args)
{
    (void)next;
    if (strcmp(args[0], "LED") == 0) {
        return LED_VALUE;
    }
    return strcmp(args[0], "INTERVAL") == 0 ? INTERVAL_VALUE : BAD_ARG;
}

static reply_t set_cmd(device_ctx_t *next, const char *const *args)
{
    if (strcmp(args[0], "INTERVAL") != 0) {
        return BAD_ARG;
    }
    /* Complete lexical validation precedes all range decisions. */
    for (const char *s = args[1]; *s; ++s) {
        if (*s < '0' || *s > '9') {
            return BAD_ARG;
        }
    }
    uint32_t val = 0;
    for (const char *s = args[1]; *s; ++s) {
        const uint32_t d = (uint32_t)(*s - '0');
        if (val > (UINT32_MAX - d) / 10u) {
            return BAD_RANGE;
        }
        val = val * 10u + d;
    }
    if (val < 100u || val > 60000u) {
        return BAD_RANGE;
    }
    next->interval = val;
    return INTERVAL_VALUE;
}

static reply_t reset_cmd(device_ctx_t *next, const char *const *args)
{
    (void)args;
    next->led = false;
    next->interval = DEFAULT_INTERVAL;
    return RESET;
}

static reply_t exit_cmd(device_ctx_t *next, const char *const *args)
{
    (void)next;
    (void)args;
    return BYE;
}

static const command_t commands[] = {
    {"HELP", 0, help_cmd}, {"VERSION", 0, version_cmd}, {"STATUS", 0, status_cmd},
    {"LED", 1, led_cmd}, {"GET", 1, get_cmd}, {"SET", 2, set_cmd},
    {"RESET", 0, reset_cmd}, {"EXIT", 0, exit_cmd}
};

static cli_result_t format_reply(reply_t reply, const device_ctx_t *next,
                                 char *out, size_t out_cap)
{
    static const char *const text[] = {
        [HELP] = "OK HELP VERSION STATUS LED GET SET RESET",
        [VERSION] = "OK VERSION 1.0.0", [RESET] = "OK RESET", [BYE] = "OK BYE",
        [BAD_CMD] = "ERR CMD", [BAD_ARG] = "ERR ARG", [BAD_RANGE] = "ERR RANGE"
    };
    const char *led = next->led ? "ON" : "OFF";
    const unsigned long interval = (unsigned long)next->interval;
    int n;
    switch (reply) {
    case STATUS:
        n = snprintf(out, out_cap, "OK LED=%s INTERVAL=%lu\n", led, interval);
        break;
    case LED_VALUE:
        n = snprintf(out, out_cap, "OK LED=%s\n", led);
        break;
    case INTERVAL_VALUE:
        n = snprintf(out, out_cap, "OK INTERVAL=%lu\n", interval);
        break;
    default:
        n = snprintf(out, out_cap, "%s\n", text[reply]);
        break;
    }
    if (n < 0 || (size_t)n >= out_cap) {
        if (out_cap > 0) {
            out[0] = '\0';
        }
        return CLI_OUTPUT_ERROR;
    }
    return reply == BYE ? CLI_EXIT : CLI_REPLY;
}

cli_result_t cli_execute(const char *line, device_ctx_t *dev, char *out_buf, size_t out_cap)
{
    if (line == NULL || dev == NULL || out_buf == NULL || dev->set_led == NULL) {
        return CLI_OUTPUT_ERROR;
    }
    char copy[64];
    const char *tokens[4];
    size_t count = 0;
    const size_t len = strlen(line);
    if (len >= sizeof copy) {
        return CLI_OUTPUT_ERROR;
    }
    memcpy(copy, line, len + 1u);
    char *cursor = copy;
    /* A fourth word suffices to reject any excess arguments. */
    while (*cursor && count < 4u) {
        if (*cursor == ' ') {
            ++cursor;
            continue;
        }
        tokens[count++] = cursor;
        while (*cursor && *cursor != ' ') {
            ++cursor;
        }
        if (*cursor) {
            *cursor++ = '\0';
        }
    }
    if (count == 0) {
        return CLI_SILENT;
    }

    device_ctx_t next = *dev;
    reply_t reply = BAD_CMD;
    bool drive_led = false;
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; ++i) {
        const command_t *cmd = &commands[i];
        if (strcmp(tokens[0], cmd->name) != 0) {
            continue;
        }
        if (cmd->run == exit_cmd && !dev->allow_exit) {
            break;
        }
        reply = count == cmd->argc + 1u ? cmd->run(&next, tokens + 1) : BAD_ARG;
        drive_led = (cmd->run == led_cmd && reply == LED_VALUE) || reply == RESET;
        break;
    }
    const cli_result_t result = format_reply(reply, &next, out_buf, out_cap);
    if (result == CLI_REPLY && (drive_led || reply == INTERVAL_VALUE)) {
        *dev = next;
        if (drive_led) {
            dev->set_led(dev->led);
        }
    }
    return result;
}
