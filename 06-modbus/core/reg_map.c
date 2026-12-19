#include "reg_map.h"

void mb_registers_init(mb_registers_t *regs)
{
    /* Deterministic fixture until a board application publishes measurements. */
    *regs = (mb_registers_t){.temperature = -55, .humidity = 625,
                             .threshold = 300, .led = 0};
}

mb_status_t mb_read(const mb_registers_t *regs, uint16_t start,
                    uint16_t qty, uint16_t *words)
{
    if (qty == 0u || qty > MB_REG_COUNT) {
        return MB_ILLEGAL_VALUE;
    }
    if ((uint32_t)start + qty > MB_REG_COUNT) {
        return MB_ILLEGAL_ADDRESS;
    }
    const uint16_t snapshot[MB_REG_COUNT] = {
        [MB_TEMPERATURE] = (uint16_t)regs->temperature,
        [MB_HUMIDITY] = regs->humidity,
        [MB_THRESHOLD] = (uint16_t)regs->threshold,
        [MB_LED] = regs->led
    };
    for (uint16_t i = 0; i < qty; ++i) {
        words[i] = snapshot[start + i];
    }
    return MB_OK;
}

mb_status_t mb_write(mb_registers_t *regs, uint16_t start,
                     uint16_t qty, const uint16_t *words)
{
    if (qty == 0u) {
        return MB_ILLEGAL_VALUE;
    }
    /* The only writable interval is [2, 4). Check the whole span before data. */
    if (start < MB_THRESHOLD || (uint32_t)start + qty > MB_REG_COUNT) {
        return MB_ILLEGAL_ADDRESS;
    }

    mb_registers_t next = *regs;
    for (uint16_t i = 0; i < qty; ++i) {
        const uint16_t raw = words[i];
        if (start + i == MB_THRESHOLD) {
            /* Avoid implementation-defined conversion of 0x8000..0xFFFF. */
            const int32_t value = raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 65536;
            if (value < -200 || value > 800) {
                return MB_ILLEGAL_VALUE;
            }
            next.threshold = (int16_t)value;
        } else {
            if (raw > 1u) {
                return MB_ILLEGAL_VALUE;
            }
            next.led = raw;
        }
    }
    /* One logical commit under the caller's exclusive ownership. */
    *regs = next;
    return MB_OK;
}
