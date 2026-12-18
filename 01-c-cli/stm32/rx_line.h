#ifndef P01_RX_LINE_H
#define P01_RX_LINE_H
#include "ring_buffer.h"
#include "../core/line.h"

/* Main only. Returns LINE_WAIT when the queue has been drained. */
line_event_t rx_line_next(ring_buffer_t *q, line_parser_t *parser);
#endif
