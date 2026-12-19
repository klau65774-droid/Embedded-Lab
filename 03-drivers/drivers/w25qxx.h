#ifndef W25QXX_H
#define W25QXX_H
#include "hal_bus.h"
enum { W25Q_PAGE = 256, W25Q_SECTOR = 4096, PROG_MS = 10, ERASE_MS = 1000 };
enum { W25Q_OK, W25Q_ERR_IO = 20, W25Q_ERR_ID, W25Q_ERR_RANGE,
       W25Q_ERR_DIRTY, W25Q_ERR_TIMEOUT, W25Q_ERR_WEL, W25Q_ERR_PARAM };
typedef struct {
    hal_spi_bus_t bus;
    uint32_t capacity;
} w25q_t;
int w25q_init(w25q_t *d, hal_spi_bus_t bus);
int w25q_wait_ready(w25q_t *d, uint32_t ms);
int w25q_read(w25q_t *d, uint32_t addr, uint8_t *data, size_t n);
int w25q_write_bytes(w25q_t *d, uint32_t addr, const uint8_t *data, size_t n);
int w25q_erase_sector(w25q_t *d, uint32_t addr);
#endif
