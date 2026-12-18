#ifndef P01_LINE_H
#define P01_LINE_H
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NORMAL, PENDING_CR, DISCARD_CHAR, DISCARD_LONG, DISCARD_OVERFLOW
} line_state_t;

typedef struct {
    char buf[64];
    size_t len;
    line_state_t state;
    line_state_t before_cr;
} line_parser_t;

typedef enum { LINE_WAIT, LINE_READY, LINE_CHAR, LINE_LONG, LINE_OVERFLOW } line_event_t;

/* Zero-initialize. On LINE_READY, buf is valid until the next feed. */
line_event_t line_feed(line_parser_t *p, uint8_t byte);
void line_overflow(line_parser_t *p);
const char *line_error(line_event_t event);
#endif
