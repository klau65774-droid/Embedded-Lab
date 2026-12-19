#ifndef P06_MODBUS_RTU_SLAVE_H
#define P06_MODBUS_RTU_SLAVE_H

#include "reg_map.h"
#include <stddef.h>

#define MB_RTU_MAX_ADU 256u
#define MB_RTU_SLAVE_ID 1u
#define MB_RTU_MAX_REPLY 13u

/* Process one delimited ADU. Serialize calls and protect regs against writers.
 * Supply separate request and reply buffers. Zero means do not enable TX
 * (discarded frame, invalid argument or insufficient output space).
 * A reply buffer of MB_RTU_MAX_REPLY bytes covers every supported response.
 */
size_t mb_rtu_handle(mb_registers_t *regs, const uint8_t *req, size_t len,
                     uint8_t *rsp, size_t capacity);

#endif
