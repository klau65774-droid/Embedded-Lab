#include "line.h"

void line_overflow(line_parser_t *p)
{
    p->state = DISCARD_OVERFLOW;
}

const char *line_error(line_event_t event)
{
    switch (event) {
    case LINE_CHAR: return "ERR CHAR\n";
    case LINE_LONG: return "ERR LONG\n";
    case LINE_OVERFLOW: return "ERR RX_OVERFLOW\n";
    default: return NULL;
    }
}

/* Keep counting even after an invalid byte. Saturate at the first excess byte. */
static void body_byte(line_parser_t *p, uint8_t byte)
{
    if (p->len == sizeof p->buf - 1u) {
        p->state = DISCARD_LONG;
        return;
    }
    if (byte < 0x20u || byte > 0x7eu) {
        p->state = DISCARD_CHAR;
    }
    if (p->state == NORMAL) {
        p->buf[p->len] = (char)byte;
    }
    ++p->len;
}

line_event_t line_feed(line_parser_t *p, uint8_t byte)
{
    if (p->state == PENDING_CR) {
        p->state = p->before_cr;
        if (byte != '\n') {
            body_byte(p, '\r');
        }
    }
    if (byte == '\n') {
        const line_state_t completed = p->state;
        p->buf[p->len] = '\0';
        p->len = 0;
        p->state = NORMAL;
        switch (completed) {
        case DISCARD_OVERFLOW: return LINE_OVERFLOW;
        case DISCARD_LONG: return LINE_LONG;
        case DISCARD_CHAR: return LINE_CHAR;
        default: return LINE_READY;
        }
    }
    if (p->state != DISCARD_OVERFLOW && p->state != DISCARD_LONG) {
        if (byte == '\r') {
            p->before_cr = p->state;
            p->state = PENDING_CR;
        } else {
            body_byte(p, byte);
        }
    }
    return LINE_WAIT;
}
