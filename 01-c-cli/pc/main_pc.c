#include "device_pc.h"
#include "../core/cli.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
        _setmode(_fileno(stdout), _O_BINARY) == -1) {
        return 1;
    }
#endif
    line_parser_t parser = {0};
    device_ctx_t dev = device_pc_init();
    char out[CLI_REPLY_CAP];
    int byte;
    while ((byte = fgetc(stdin)) != EOF) {
        const line_event_t event = line_feed(&parser, (uint8_t)byte);
        if (event == LINE_WAIT) {
            continue;
        }
        const char *reply = line_error(event);
        cli_result_t result = CLI_REPLY;
        if (event == LINE_READY) {
            result = cli_execute(parser.buf, &dev, out, sizeof out);
            if (result == CLI_SILENT) {
                continue;
            }
            if (result == CLI_OUTPUT_ERROR) {
                return 1;
            }
            reply = out;
        }
        if (fputs(reply, stdout) == EOF || fflush(stdout) == EOF) {
            return 1;
        }
        if (result == CLI_EXIT) {
            return 0;
        }
    }
    return ferror(stdin) ? 1 : 0;
}
