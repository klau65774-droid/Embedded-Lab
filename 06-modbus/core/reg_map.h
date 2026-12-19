#ifndef P06_REG_MAP_H
#define P06_REG_MAP_H

#include <stdint.h>

enum {
    MB_TEMPERATURE = 0,
    MB_HUMIDITY = 1,
    MB_THRESHOLD = 2,
    MB_LED = 3,
    MB_REG_COUNT = 4
};

typedef struct {
    int16_t temperature;
    uint16_t humidity;
    int16_t threshold;
    uint16_t led;
} mb_registers_t;

typedef enum {
    MB_OK = 0,
    MB_ILLEGAL_FUNCTION = 1,
    MB_ILLEGAL_ADDRESS = 2,
    MB_ILLEGAL_VALUE = 3
} mb_status_t;

void mb_registers_init(mb_registers_t *regs);

/* The caller serializes access and supplies qty words in host byte order. */
mb_status_t mb_read(const mb_registers_t *regs, uint16_t start,
                    uint16_t qty, uint16_t *words);
mb_status_t mb_write(mb_registers_t *regs, uint16_t start,
                     uint16_t qty, const uint16_t *words);

#endif
