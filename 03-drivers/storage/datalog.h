#ifndef DATALOG_H
#define DATALOG_H
#include "w25qxx.h"
#include <assert.h>

enum { LOG_SIZE = 16, LOG_MAGIC = 0xa55a };
typedef uint8_t log_bytes_t[LOG_SIZE];
static_assert(sizeof(log_bytes_t) == 16, "wire size");
static_assert(W25Q_PAGE % LOG_SIZE == 0 && W25Q_SECTOR % LOG_SIZE == 0, "geometry");
typedef struct {
    uint32_t seq, timestamp_s;
    int16_t temp_c_x100;
    uint16_t flags;
} log_record_t;
typedef enum { SLOT_VALID, SLOT_EMPTY, SLOT_CORRUPT_TORN, SLOT_IO } slot_t;
typedef enum { STORAGE_OFFLINE, STORAGE_READY, STORAGE_FULL } storage_state_t;
enum { LOG_OK, LOG_ERR_FULL = 30, LOG_ERR_IO, LOG_ERR_RANGE };
typedef void (*corrupt_fn)(uint32_t addr);
typedef struct {
    w25q_t *flash;
    uint32_t begin, end, write_addr, last_valid_seq, next_seq;
    uint32_t corrupt_cnt, last_corrupt_addr;
    storage_state_t state;
} datalog_t;

uint16_t log_crc16(const uint8_t *bytes, size_t n);
void log_encode(log_bytes_t bytes, const log_record_t *record);
slot_t log_read(const datalog_t *log, uint32_t addr, log_record_t *out);
int log_mount(datalog_t *log, w25q_t *flash, uint32_t begin, uint32_t sectors,
              corrupt_fn report);
int log_append(datalog_t *log, uint32_t timestamp_s, int16_t temp, uint16_t flags);
#endif
