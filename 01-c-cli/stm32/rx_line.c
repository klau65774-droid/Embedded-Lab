#include "rx_line.h"

line_event_t rx_line_next(ring_buffer_t *q, line_parser_t *parser)
{
    for (;;) {
        uint8_t byte;
        const bool available = ring_pop(q, &byte);
        /* Sample after pop so a post-loss byte cannot bypass the loss flag. */
        if (ring_take_overflow(q)) {
            ring_discard_backlog(q);
            line_overflow(parser);
            continue;
        }
        if (!available) {
            return LINE_WAIT;
        }
        const line_event_t event = line_feed(parser, byte);
        if (event != LINE_WAIT) {
            return event;
        }
    }
}
