#ifndef P01_CLI_H
#define P01_CLI_H
#include "device.h"
#include "line.h"

enum { CLI_REPLY_CAP = 128 };
typedef enum { CLI_SILENT, CLI_REPLY, CLI_EXIT, CLI_OUTPUT_ERROR } cli_result_t;

/* Input is a complete LINE_READY string, up to 63 bytes. Replies include LF. */
cli_result_t cli_execute(const char *line, device_ctx_t *dev, char *out_buf, size_t out_cap);
#endif
