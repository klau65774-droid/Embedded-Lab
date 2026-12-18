#include "../core/line.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    line_parser_t p = {0};
    for (size_t i = 0; i < 63; ++i) {
        assert(line_feed(&p, 'X') == LINE_WAIT);
    }
    assert(line_feed(&p, '\r') == LINE_WAIT);
    assert(line_feed(&p, '\n') == LINE_READY && strlen(p.buf) == 63);
    assert(line_feed(&p, '\r') == LINE_WAIT);
    assert(line_feed(&p, '\r') == LINE_WAIT);
    assert(line_feed(&p, '\n') == LINE_CHAR);
    for (size_t i = 0; i < 63; ++i) {
        assert(line_feed(&p, 'X') == LINE_WAIT);
    }
    assert(line_feed(&p, '\r') == LINE_WAIT);
    assert(line_feed(&p, 'A') == LINE_WAIT);
    assert(line_feed(&p, '\n') == LINE_LONG);
    for (size_t i = 0; i < 70; ++i) {
        assert(line_feed(&p, i == 4 ? '\t' : 'X') == LINE_WAIT);
    }
    assert(line_feed(&p, '\n') == LINE_LONG);
    puts("PASS LONG for 63 printable + CR + A and 4 printable + TAB + 65 printable");
    assert(line_feed(&p, 0) == LINE_WAIT);
    for (size_t i = 0; i < 63; ++i) {
        assert(line_feed(&p, ' ') == LINE_WAIT);
    }
    assert(line_feed(&p, '\n') == LINE_LONG);
    for (size_t i = 0; i < 1000; ++i) {
        assert(line_feed(&p, 255) == LINE_WAIT);
    }
    line_overflow(&p);
    assert(line_feed(&p, '\n') == LINE_OVERFLOW);
    assert(line_feed(&p, 'A') == LINE_WAIT);
    assert(line_feed(&p, '\n') == LINE_READY && strcmp(p.buf, "A") == 0);
    puts("PASS CRLF / isolated CR / LONG > CHAR / overflow > LONG / recovery");
    return 0;
}
