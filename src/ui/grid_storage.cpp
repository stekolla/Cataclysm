#include "grid_storage.h"

#include "catacharset.h"
#include "wcwidth.h"

#include <cstdint>

// Get a sequence of Unicode code points, store them in target
// return the display width of the extracted string.
static int read_glyph(const char*& fmt, int& len, std::string& target) {
    const char* const start = fmt;
    int dlen = 0;             // display width
    const char* tmpptr = fmt; // pointer for UTF8_getch, which increments it
    int tmplen = len;
    while (tmplen > 0) {
        const uint32_t ch = UTF8_getch(&tmpptr, &tmplen);
        // UNKNOWN_UNICODE is most likely a (vertical/horizontal) line or similar
        const int cw = ch == UNKNOWN_UNICODE ? 1 : mk_wcwidth(ch);
        if (cw > 0 && dlen > 0) {
            // Stop at the *second* non-zero-width character
            break;
        } else if (cw == -1 && start == fmt) {
            // First char is a control character: they only disturb the screen,
            // so replace it with a single space (e.g. instead of a '\t').
            // Newlines at the begin of a sequence are handled in grid_storage::print
            target.assign(" ", 1);
            len = tmplen;
            fmt = tmpptr;
            return 1; // the space
        } else if (cw == -1) {
            // Control character but behind some other characters, finish the sequence.
            // The character will either by handled by grid_storage::print (if it's a newline),
            // or by the next call to this function (replaced with a space).
            break;
        }
        fmt = tmpptr;
        dlen += cw;
    }
    target.assign(start, fmt - start);
    len -= target.length();
    return dlen;
}


void grid_storage::print(point at, const std::string& text) {
    if (at.x < 0 || at.y < 0 || at.x >= width || at.y >= height) { return; }
    cursor = at;
    const auto next_row = [&]() {
        if (cursor.y + 1 >= height) { return false; }
        cursor = point(0, cursor.y + 1);
        return true;
    };
    const auto clear_glyph = [&](text_row& row, int x) {
        if (x > 0 && row.chars[x].ch.empty()) { row.chars[x - 1].ch = " "; }
        if (x + 1 < width && row.chars[x + 1].ch.empty()) { row.chars[x + 1].ch = " "; }
    };
    const char* data = text.data();
    int remaining = static_cast<int>(text.size());
    std::string glyph;
    while (remaining > 0) {
        if (*data == '\n') {
            if (!next_row()) { return; }
            ++data;
            --remaining;
            continue;
        }
        const int columns = read_glyph(data, remaining, glyph);
        if (columns <= 0) { continue; }
        if (cursor.x >= width) { return; }
        if (columns > width - cursor.x) {
            auto& row = line[cursor.y];
            clear_glyph(row, cursor.x);
            row.chars[cursor.x].ch = " ";
            row.touched = true;
            if (columns > width || !next_row()) { return; }
        }
        auto& row = line[cursor.y];
        row.touched = true;
        for (int n = 0; n < columns; ++n) {
            clear_glyph(row, cursor.x);
            auto& cell = row.chars[cursor.x++];
            cell.FG = FG;
            cell.BG = BG;
            cell.paint = paint;
            if (n == 0) {
                cell.ch = glyph;
            } else {
                cell.ch.clear();
            }
        }
        if (cursor.x == width && !next_row()) { return; }
    }
}
