#ifndef P06_MODBUS_CRC_H
#define P06_MODBUS_CRC_H

#include <stddef.h>
#include <stdint.h>

/* Numeric result. Serialize the low byte first. data must contain len bytes. */
uint16_t mb_crc16(const uint8_t *data, size_t len);

#endif
