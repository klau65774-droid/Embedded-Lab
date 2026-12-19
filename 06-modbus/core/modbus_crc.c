#include "modbus_crc.h"

uint16_t mb_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            const uint16_t feedback = (crc & 1u) ? 0xA001u : 0u;
            crc = (uint16_t)((crc >> 1) ^ feedback);
        }
    }
    return crc;
}
