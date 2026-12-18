#include "../stm32/ring_buffer.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    ring_buffer_t q;
    uint8_t byte = 42;
    ring_init(&q);
    assert(!ring_pop(&q, &byte) && byte == 42);
    assert(!ring_take_overflow(&q));
    puts("PASS empty read");
    for (unsigned i = 0; i < 127; ++i) {
        assert(ring_push(&q, (uint8_t)i));
    }
    assert(!ring_take_overflow(&q));
    assert(!ring_push(&q, 127));
    assert(!ring_push(&q, 255));
    assert(ring_take_overflow(&q));
    assert(!ring_take_overflow(&q));
    puts("PASS 127 accepted, 128th refused, sticky overflow consumed once");
    for (unsigned i = 0; i < 64; ++i) {
        assert(ring_pop(&q, &byte) && byte == i);
    }
    for (unsigned i = 127; i < 191; ++i) {
        assert(ring_push(&q, (uint8_t)i));
    }
    for (unsigned i = 64; i < 191; ++i) {
        assert(ring_pop(&q, &byte) && byte == i);
    }
    assert(!ring_pop(&q, &byte));
    assert(!ring_take_overflow(&q));
    puts("PASS read 64, write 64, FIFO 64..190 across wrap");
    for (unsigned i = 0; i < 127; ++i) {
        assert(ring_push(&q, 'X'));
    }
    assert(!ring_push(&q, 'Y'));
    assert(ring_take_overflow(&q));
    ring_discard_backlog(&q);
    assert(!ring_pop(&q, &byte));
    ring_mark_overflow(&q);
    assert(ring_take_overflow(&q));
    assert(!ring_take_overflow(&q));
    for (unsigned i = 0; i < 65536; ++i) {
        assert(ring_push(&q, (uint8_t)i));
        assert(ring_pop(&q, &byte) && byte == (uint8_t)i);
    }
    puts("PASS flush, new event, recovery, 65536 push/pop pairs");
    return 0;
}
