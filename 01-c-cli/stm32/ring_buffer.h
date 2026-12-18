#ifndef P01_RING_BUFFER_H
#define P01_RING_BUFFER_H
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>

enum { RING_SIZE = 128 };
typedef struct {
    uint8_t data[RING_SIZE];
    atomic_uint head;      /* ISR writes, main reads */
    atomic_uint tail;      /* main writes, ISR reads */
    atomic_uint overflow;  /* ISR sets, main exchanges */
} ring_buffer_t;

void ring_init(ring_buffer_t *q);
bool ring_push(ring_buffer_t *q, uint8_t byte);
void ring_mark_overflow(ring_buffer_t *q);
bool ring_pop(ring_buffer_t *q, uint8_t *byte);
bool ring_take_overflow(ring_buffer_t *q);
void ring_discard_backlog(ring_buffer_t *q);
#endif
