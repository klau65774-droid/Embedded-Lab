#include "../stm32/rx_line.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void enqueue(ring_buffer_t *q, const char *text)
{
    while (*text) {
        assert(ring_push(q, (uint8_t)*text++));
    }
}

int main(void)
{
    ring_buffer_t q;
    line_parser_t p = {0};
    ring_init(&q);
    enqueue(&q, "LED");
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    enqueue(&q, " ON\r");
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    enqueue(&q, "\nSTATUS\nSTATUS\n");
    assert(rx_line_next(&q, &p) == LINE_READY && strcmp(p.buf, "LED ON") == 0);
    for (int i = 0; i < 2; ++i) {
        assert(rx_line_next(&q, &p) == LINE_READY && strcmp(p.buf, "STATUS") == 0);
    }
    puts("PASS split CRLF and consecutive lines");
    enqueue(&q, "LED ");
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    enqueue(&q, "ON\n");
    for (int i = 3; i < 127; ++i) {
        assert(ring_push(&q, 'X'));
    }
    assert(!ring_push(&q, 'Y'));
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    ring_mark_overflow(&q);
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    enqueue(&q, "ON\nSTATUS\n");
    assert(rx_line_next(&q, &p) == LINE_OVERFLOW);
    assert(rx_line_next(&q, &p) == LINE_READY && strcmp(p.buf, "STATUS") == 0);
    assert(rx_line_next(&q, &p) == LINE_WAIT);
    puts("PASS discard stale LF / repeated loss / single overflow / STATUS recovery");
    return 0;
}
