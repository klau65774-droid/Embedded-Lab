#include "ring_buffer.h"

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "ISR needs lock-free unsigned atomics");

void ring_init(ring_buffer_t *q)
{
    atomic_init(&q->head, 0u);
    atomic_init(&q->tail, 0u);
    atomic_init(&q->overflow, 0u);
}

void ring_mark_overflow(ring_buffer_t *q)
{
    atomic_store_explicit(&q->overflow, 1u, memory_order_release);
}

bool ring_push(ring_buffer_t *q, uint8_t byte)
{
    const unsigned head = atomic_load_explicit(&q->head, memory_order_relaxed);
    const unsigned next = (head + 1u) % RING_SIZE;
    const unsigned tail = atomic_load_explicit(&q->tail, memory_order_acquire);
    if (next == tail) {
        ring_mark_overflow(q);
        return false;
    }
    q->data[head] = byte;
    atomic_store_explicit(&q->head, next, memory_order_release);
    return true;
}

bool ring_pop(ring_buffer_t *q, uint8_t *byte)
{
    const unsigned tail = atomic_load_explicit(&q->tail, memory_order_relaxed);
    const unsigned head = atomic_load_explicit(&q->head, memory_order_acquire);
    if (head == tail) {
        return false;
    }
    *byte = q->data[tail];
    atomic_store_explicit(&q->tail, (tail + 1u) % RING_SIZE, memory_order_release);
    return true;
}

bool ring_take_overflow(ring_buffer_t *q)
{
    return atomic_exchange_explicit(&q->overflow, 0u, memory_order_acq_rel) != 0u;
}

void ring_discard_backlog(ring_buffer_t *q)
{
    /* Only the consumer moves tail, even during recovery. */
    const unsigned head = atomic_load_explicit(&q->head, memory_order_acquire);
    atomic_store_explicit(&q->tail, head, memory_order_release);
}
