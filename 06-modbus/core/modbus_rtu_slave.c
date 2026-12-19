#include "modbus_rtu_slave.h"
#include "modbus_crc.h"

enum { READ_HOLDING = 0x03, WRITE_SINGLE = 0x06, WRITE_MULTIPLE = 0x10 };

static uint16_t get_be(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static size_t finish(uint8_t *rsp, size_t count)
{
    const uint16_t crc = mb_crc16(rsp, count);
    rsp[count] = (uint8_t)crc;
    rsp[count + 1u] = (uint8_t)(crc >> 8);
    return count + 2u;
}

static mb_status_t write_multiple(mb_registers_t *regs, const uint8_t *req, size_t len)
{
    if (len < 9u) {
        return MB_ILLEGAL_VALUE;
    }
    const uint16_t qty = get_be(req + 4);
    const uint8_t bytes = req[6];
    if (qty == 0u || qty > 123u || bytes != 2u * qty || len != 7u + bytes + 2u) {
        return MB_ILLEGAL_VALUE;
    }

    /* Even a well-formed larger write cannot fit in this map. */
    if (qty > MB_REG_COUNT) {
        return MB_ILLEGAL_ADDRESS;
    }
    uint16_t words[MB_REG_COUNT];
    for (uint16_t i = 0; i < qty; ++i) {
        words[i] = get_be(req + 7u + 2u * i);
    }
    return mb_write(regs, get_be(req + 2), qty, words);
}

size_t mb_rtu_handle(mb_registers_t *regs, const uint8_t *req, size_t len,
                     uint8_t *rsp, size_t capacity)
{
    if (regs == NULL || req == NULL || rsp == NULL || capacity < 5u ||
        len < 4u || len > MB_RTU_MAX_ADU || req[0] != MB_RTU_SLAVE_ID) {
        return 0;
    }
    const uint16_t crc = mb_crc16(req, len - 2u);
    if (req[len - 2u] != (uint8_t)crc || req[len - 1u] != (uint8_t)(crc >> 8)) {
        return 0;
    }

    const uint8_t fc = req[1];
    mb_status_t status = MB_ILLEGAL_FUNCTION;
    if (fc == READ_HOLDING && len == 8u) {
        uint16_t words[MB_REG_COUNT];
        const uint16_t qty = get_be(req + 4);
        status = mb_read(regs, get_be(req + 2), qty, words);
        if (status == MB_OK) {
            if (capacity < 5u + 2u * qty) {
                return 0;
            }
            rsp[0] = MB_RTU_SLAVE_ID;
            rsp[1] = fc;
            rsp[2] = (uint8_t)(2u * qty);
            for (uint16_t i = 0; i < qty; ++i) {
                rsp[3u + 2u * i] = (uint8_t)(words[i] >> 8);
                rsp[4u + 2u * i] = (uint8_t)words[i];
            }
            return finish(rsp, 3u + 2u * qty);
        }
    } else if (fc == WRITE_MULTIPLE || (fc == WRITE_SINGLE && len == 8u)) {
        /* Reserve room for the complete acknowledgment before any mutation. */
        if (capacity < 8u) {
            return 0;
        }
        if (fc == WRITE_SINGLE) {
            const uint16_t value = get_be(req + 4);
            status = mb_write(regs, get_be(req + 2), 1u, &value);
        } else {
            status = write_multiple(regs, req, len);
        }
        if (status == MB_OK) {
            for (size_t i = 0; i < 6u; ++i) {
                rsp[i] = req[i];
            }
            return finish(rsp, 6u);
        }
    } else if (fc == READ_HOLDING || fc == WRITE_SINGLE) {
        status = MB_ILLEGAL_VALUE;
    }

    rsp[0] = MB_RTU_SLAVE_ID;
    rsp[1] = (uint8_t)(fc | 0x80u);
    rsp[2] = (uint8_t)status;
    return finish(rsp, 3u);
}
