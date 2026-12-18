#define _XOPEN_SOURCE 700
#include <sys/ioctl.h>
#include "tui.h"
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>

static int valid_output(char *buf, int n, size_t cap) {
    if (!buf || n < 0 || (size_t)n > cap) { errno = EINVAL; return 0; }
    if (cap > INT_MAX) { errno = EOVERFLOW; return 0; }
    return 1;
}

// 内部调用方已检查输出参数；这里只检查实际追加长度。
static int append_bytes(const char *bytes, size_t length, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (length > cap - (size_t)n) { errno = ENOSPC; return -1; }
    memcpy(buf + n, bytes, length);
    return n + (int)length;
}

// 固定格式的控制序列先在局部数组生成，不把 snprintf 的 NUL 或截断结果追加出去。
static int append_command(char *buf, int n, size_t cap, const char *format, ...) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    char command[128];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    if (length < 0) { errno = EILSEQ; return -1; }
    if ((size_t)length >= sizeof(command)) { errno = EOVERFLOW; return -1; }
    return append_bytes(command, (size_t)length, buf, n, cap);
}

int get_terminal_width() {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        return w.ws_col;
    }
    return 80;  // default 80
}


int get_terminal_height() {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        return w.ws_row;
    }
    return 24; // default 24
}

int set_cur_visible(int visible, char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033[?25%c", visible ? 'h' : 'l');
}

int mov_cur(POS p, char* buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!p.row || !p.col) { errno = EINVAL; return -1; }
    return append_command(buf, n, cap, "\033[%u;%uH", p.row, p.col);
}

int set_cur_color(Color c, char* buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033]12;#%02X%02X%02X\007",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int set_cur_pattern(int pattern, char* buf, int n, size_t cap) {
    if (n < 0) return n;
    if (pattern < 0 || pattern > 7) { errno = EINVAL; return -1; }
    return append_command(buf, n, cap, "\033[%d q", pattern);
}

void w_reset_cursor() {
    char command[64];
    Color origin = {0xFF,0xFF,0xFF};
    int n = set_cur_color(origin, command, 0, sizeof(command));
    n = set_cur_pattern(1, command, n, sizeof(command));
    n = set_cur_visible(1, command, n, sizeof(command));
    if (n >= 0) write(STDOUT_FILENO, command, (size_t)n);
}


void w_clear_screen() {
    write(STDOUT_FILENO, "\033[2J", 4);
}

void w_enter_alt_screen() {
    write(STDOUT_FILENO, "\033[?1049h", 8);
}

void w_exit_alt_screen() {
    write(STDOUT_FILENO, "\033[?1049l", 8);
}

int set_fg(Color c, char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033[38;2;%u;%u;%um",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int set_bg(Color c, char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033[48;2;%u;%u;%um",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int reset_color(char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033[0m");
}

static int render_axis(POS start, POS end, Glyph horizontal, Glyph vertical,
                       char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!start.row || !start.col || !end.row || !end.col) { errno = EINVAL; return -1; }
    if (start.row == end.row && end.col >= start.col) {
        unsigned int length = end.col - start.col;
        if (length > INT_MAX) { errno = EOVERFLOW; return -1; }
        return render_horizontal(start, horizontal, (int)length, buf, n, cap);
    }
    if (start.col == end.col && end.row >= start.row) {
        unsigned int length = end.row - start.row;
        if (length > INT_MAX) { errno = EOVERFLOW; return -1; }
        return render_vertical(start, vertical, (int)length, buf, n, cap);
    }
    errno = EINVAL;
    return -1;
}

int render_bar(POS start, POS end, char *buf, int n, size_t cap) {
    Glyph space = {" ", 1, 1};
    return render_axis(start, end, space, space, buf, n, cap);
}

int render_line(POS start, POS end, char *buf, int n, size_t cap) {
    return render_axis(start, end, BORDER_SINGLE.top, BORDER_SINGLE.left, buf, n, cap);
}

int render_horizontal(POS start, Glyph glyph, int length, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!start.row || !start.col || length < 0 ||
        !glyph.bytes || !glyph.byte_length || glyph.width <= 0) { errno = EINVAL; return -1; }
    size_t count = (size_t)(length / glyph.width);
    if (!count) return n;
    size_t columns = count * (size_t)glyph.width;
    if (columns - 1 > UINT_MAX - start.col) { errno = EOVERFLOW; return -1; }
    n = mov_cur(start, buf, n, cap);
    if (n < 0) return n;
    if (count > (cap - (size_t)n) / glyph.byte_length) { errno = ENOSPC; return -1; }
    for (size_t i = 0; i < count; i++) {
        memcpy(buf + n, glyph.bytes, glyph.byte_length);
        n += (int)glyph.byte_length;
    }
    return n;
}

int render_vertical(POS start, Glyph glyph, int length, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!start.row || !start.col || length < 0 ||
        !glyph.bytes || !glyph.byte_length || glyph.width <= 0) { errno = EINVAL; return -1; }
    if (!length) return n;
    if ((unsigned int)(length - 1) > UINT_MAX - start.row ||
        (unsigned int)(glyph.width - 1) > UINT_MAX - start.col) { errno = EOVERFLOW; return -1; }
    for (int i = 0; i < length && n >= 0; i++) {
        POS position = {start.row + (unsigned int)i, start.col};
        n = mov_cur(position, buf, n, cap);
        n = append_bytes(glyph.bytes, glyph.byte_length, buf, n, cap);
    }
    return n;
}

int render_text(POS start, const char *text, int text_len, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!start.row || !start.col || text_len < 0 || (!text && text_len)) { errno = EINVAL; return -1; }
    if (!text_len) return n;
    n = mov_cur(start, buf, n, cap);
    return append_bytes(text, (size_t)text_len, buf, n, cap);
}

int render_text_clipped(POS start, const char *text, int columns, int *columns_used,
                        char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!start.row || !start.col || !text || columns < 0) { errno = EINVAL; return -1; }
    if (!columns || !*text) {
        if (columns_used) *columns_used = 0;
        return n;
    }
    n = mov_cur(start, buf, n, cap);
    if (n < 0) return n;
    mbstate_t state = {0};
    size_t remaining = strlen(text);
    int used = 0;
    while (remaining && used < columns) {
        wchar_t ch;
        size_t count = mbrtowc(&ch, text, remaining, &state);
        int width;
        if (count == (size_t)-1 || count == (size_t)-2) {
            memset(&state, 0, sizeof(state));
            count = 1;
            width = -1;
        } else {
            if (!count) break;
            width = wcwidth(ch);
        }
        const char *bytes = width < 0 ? "?" : text;
        size_t byte_length = width < 0 ? 1 : count;
        if (width < 0) width = 1;
        if (width > columns - used) break; // 正常裁剪，不输出半个码点。
        if (width && (unsigned int)(used + width - 1) > UINT_MAX - start.col) {
            errno = EOVERFLOW;
            return -1;
        }
        n = append_bytes(bytes, byte_length, buf, n, cap);
        if (n < 0) return n;
        used += width;
        text += count;
        remaining -= count;
    }
    if (columns_used) *columns_used = used;
    return n;
}

int render_rect(Rect *r, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!r) { errno = EINVAL; return -1; }
    if (!valid_output(buf, n, cap)) return -1;
    if (!r->width || !r->height) return n;
    unsigned int sides = r->style.borders;
    if (!r->position.row || !r->position.col || (sides & ~(unsigned int)BORDER_ALL) ||
        (sides && (r->width < 2 || r->height < 2))) { errno = EINVAL; return -1; }
    if (r->width > INT_MAX || r->height > INT_MAX ||
        r->width - 1 > UINT_MAX - r->position.col ||
        r->height - 1 > UINT_MAX - r->position.row) { errno = EOVERFLOW; return -1; }
    if (!sides && !r->style.fill_background) return n;

    const BorderGlyphs *g = r->style.border_glyphs ? r->style.border_glyphs : &BORDER_SINGLE;
    if (sides) {
        Glyph glyphs[] = {g->top, g->right, g->bottom, g->left,
                          g->top_left, g->top_right, g->bottom_left, g->bottom_right};
        unsigned int required[] = {BORDER_TOP, BORDER_RIGHT, BORDER_BOTTOM, BORDER_LEFT,
            BORDER_TOP | BORDER_LEFT, BORDER_TOP | BORDER_RIGHT,
            BORDER_BOTTOM | BORDER_LEFT, BORDER_BOTTOM | BORDER_RIGHT};
        for (size_t i = 0; i < sizeof(glyphs) / sizeof(*glyphs); i++) {
            if ((sides & required[i]) == required[i] &&
                (!glyphs[i].bytes || !glyphs[i].byte_length || glyphs[i].width != 1)) {
                errno = EINVAL;
                return -1;
            }
        }
    }

    unsigned int x = r->position.col, y = r->position.row;
    unsigned int last_x = x + (unsigned int)(r->width - 1);
    unsigned int last_y = y + (unsigned int)(r->height - 1);
    int top = !!(sides & BORDER_TOP), bottom = !!(sides & BORDER_BOTTOM);
    int left = !!(sides & BORDER_LEFT), right = !!(sides & BORDER_RIGHT);
    if (r->style.fill_background) {
        n = set_bg(r->style.background_color, buf, n, cap);
        Glyph space = {" ", 1, 1};
        for (size_t row = 0; row < r->height && n >= 0; row++)
            n = render_horizontal((POS){y + (unsigned int)row, x}, space, (int)r->width, buf, n, cap);
    }
    if (sides && n >= 0) {
        n = set_fg(r->style.border_color, buf, n, cap);
        int horizontal = (int)r->width - left - right;
        int vertical = (int)r->height - top - bottom;
        if (top) n = render_horizontal((POS){y, x + left}, g->top, horizontal, buf, n, cap);
        if (bottom) n = render_horizontal((POS){last_y, x + left}, g->bottom, horizontal, buf, n, cap);
        if (left) n = render_vertical((POS){y + top, x}, g->left, vertical, buf, n, cap);
        if (right) n = render_vertical((POS){y + top, last_x}, g->right, vertical, buf, n, cap);
        if (top && left) n = render_horizontal((POS){y, x}, g->top_left, 1, buf, n, cap);
        if (top && right) n = render_horizontal((POS){y, last_x}, g->top_right, 1, buf, n, cap);
        if (bottom && left) n = render_horizontal((POS){last_y, x}, g->bottom_left, 1, buf, n, cap);
        if (bottom && right) n = render_horizontal((POS){last_y, last_x}, g->bottom_right, 1, buf, n, cap);
    }
    return reset_color(buf, n, cap);
}
