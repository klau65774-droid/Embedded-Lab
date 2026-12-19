#include "datalog.h"
#include <string.h>

uint16_t log_crc16(const uint8_t *bytes, size_t n)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < n; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0u));
    }
    return crc;
}

static void put_le(uint8_t *p, uint32_t value, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static uint32_t get_le(const uint8_t *p, unsigned n)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

void log_encode(log_bytes_t bytes, const log_record_t *r)
{
    put_le(bytes, LOG_MAGIC, 2);
    put_le(bytes + 2, r->seq, 4);
    put_le(bytes + 6, r->timestamp_s, 4);
    put_le(bytes + 10, (uint16_t)r->temp_c_x100, 2);
    put_le(bytes + 12, r->flags, 2);
    put_le(bytes + 14, log_crc16(bytes, 14), 2);
}

slot_t log_read(const datalog_t *log, uint32_t addr, log_record_t *out)
{
    log_bytes_t bytes;
    if (addr < log->begin || addr >= log->end || addr % LOG_SIZE) return SLOT_IO;
    if (w25q_read(log->flash, addr, bytes, LOG_SIZE)) return SLOT_IO;
    unsigned i = 0;
    while (i < LOG_SIZE && bytes[i] == 0xff) ++i;
    if (i == LOG_SIZE) return SLOT_EMPTY;
    if (get_le(bytes, 2) != LOG_MAGIC || get_le(bytes + 14, 2) != log_crc16(bytes, 14))
        return SLOT_CORRUPT_TORN;
    uint32_t seq = get_le(bytes + 2, 4);
    if (seq == 0 || seq == UINT32_MAX) return SLOT_CORRUPT_TORN;
    int32_t temp = (int32_t)get_le(bytes + 10, 2);
    *out = (log_record_t){seq, get_le(bytes + 6, 4),
                          (int16_t)(temp >= 32768 ? temp - 65536 : temp),
                          (uint16_t)get_le(bytes + 12, 2)};
    return SLOT_VALID;
}

int log_mount(datalog_t *log, w25q_t *flash, uint32_t begin, uint32_t sectors,
              corrupt_fn report)
{
    *log = (datalog_t){.flash = flash, .begin = begin, .write_addr = begin,
                       .next_seq = 1, .last_corrupt_addr = UINT32_MAX};
    if (!sectors || begin % W25Q_SECTOR || begin >= flash->capacity ||
        sectors > (flash->capacity - begin) / W25Q_SECTOR) return LOG_ERR_RANGE;
    log->end = begin + sectors * W25Q_SECTOR;
    for (; log->write_addr < log->end; log->write_addr += LOG_SIZE) {
        log_record_t r;
        slot_t slot = log_read(log, log->write_addr, &r);
        if (slot == SLOT_IO) return LOG_ERR_IO;
        if (slot == SLOT_EMPTY) break;
        if (slot == SLOT_CORRUPT_TORN || r.seq <= log->last_valid_seq) {
            log->last_corrupt_addr = log->write_addr;
            ++log->corrupt_cnt;
            if (report) report(log->write_addr);
            continue;
        }
        log->last_valid_seq = r.seq;
        log->next_seq = log->last_valid_seq + 1;
    }
    log->state = log->write_addr == log->end ? STORAGE_FULL : STORAGE_READY;
    return LOG_OK;
}

int log_append(datalog_t *log, uint32_t timestamp_s, int16_t temp, uint16_t flags)
{
    if (log->state == STORAGE_FULL) return LOG_ERR_FULL;
    if (log->state != STORAGE_READY || log->next_seq == UINT32_MAX) return LOG_ERR_IO;
    log_record_t r = {log->next_seq, timestamp_s, temp, flags};
    log_bytes_t bytes, check;
    log_encode(bytes, &r);
    if (w25q_write_bytes(log->flash, log->write_addr, bytes, LOG_SIZE) ||
        w25q_read(log->flash, log->write_addr, check, LOG_SIZE) ||
        memcmp(bytes, check, LOG_SIZE)) {
        log->state = STORAGE_OFFLINE;
        return LOG_ERR_IO;
    }
    log->last_valid_seq = r.seq;
    log->next_seq = r.seq + 1;
    log->write_addr += LOG_SIZE;
    if (log->write_addr == log->end) log->state = STORAGE_FULL;
    return LOG_OK;
}
