#include "modbus_rtu_slave.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Only stdin has a transport prefix (big-endian length). stdout is raw RTU.
 * A rejected ADU produces no output at all, including no empty record.
 */
int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
        _setmode(_fileno(stdout), _O_BINARY) == -1) {
        return 1;
    }
#endif
    mb_registers_t regs;
    mb_registers_init(&regs);
    uint8_t req[MB_RTU_MAX_ADU];
    uint8_t rsp[MB_RTU_MAX_REPLY];
    for (;;) {
        const int hi = fgetc(stdin);
        if (hi == EOF) {
            return ferror(stdin) ? 2 : 0;
        }
        const int lo = fgetc(stdin);
        if (lo == EOF) {
            return 2;
        }
        const size_t len = (size_t)hi * 256u + (size_t)lo;
        /* Drain an entire oversize record. Never interpret its tail as an ADU. */
        size_t remaining = len;
        while (remaining != 0u) {
            const size_t chunk = remaining > sizeof req ? sizeof req : remaining;
            if (fread(req, 1, chunk, stdin) != chunk) {
                return 2;
            }
            remaining -= chunk;
        }
        if (len > sizeof req) {
            continue;
        }
        const size_t n = mb_rtu_handle(&regs, req, len, rsp, sizeof rsp);
        if (n && (fwrite(rsp, 1, n, stdout) != n || fflush(stdout) != 0)) {
            return 3;
        }
    }
}
