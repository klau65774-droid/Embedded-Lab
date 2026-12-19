#ifndef MOCK_W25Q_H
#define MOCK_W25Q_H
#include "w25qxx.h"
typedef struct {
    uint8_t mem[1u << 24], id[3];
    bool powered, floating, wel, force_wel_fail;
    uint32_t now, busy_ms, cut_after;
    unsigned wrens, programs, erases, polls;
    uint32_t pp_addr[2];
    size_t pp_len[2];
} mock_w25q_t;
hal_spi_bus_t mock_flash_init(mock_w25q_t *m, uint8_t capacity_code);
void mock_power_on(mock_w25q_t *m);
#endif
