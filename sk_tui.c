#define _XOPEN_SOURCE 700
#include <unistd.h>
#include <sys/ioctl.h>
#include "sk_tui.h"
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <errno.h>
#include <limits.h>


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

int mov_cur(POS p, char* buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf + n, cap - n, "\033[%u;%uH", p.row, p.col);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;
    return n + w;
}

int set_cur_color(Color c, char* buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf+n, cap-n, "\033]12;#%02X%02X%02X\007",
                     (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;
    return n + w;
}

int set_cur_pattern(int pattern, char* buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf+n, cap-n, "\033[%d q", pattern);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;
    return n + w;
}

void w_reset_cursor() {
    char command[64];
    Color origin = {0xFF,0xFF,0xFF};
    int n = set_cur_color(origin, command, 0, sizeof(command));
    n = set_cur_pattern(1, command, n, sizeof(command));
    write(STDOUT_FILENO, command, n);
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
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf + n, cap - n,
                     "\033[38;2;%d;%d;%dm", c.r, c.g, c.b);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;  // 截断
    return n + w;
}

int set_bg(Color c, char *buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf + n, cap - n,
                     "\033[48;2;%d;%d;%dm", c.r, c.g, c.b);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;
    return n + w;
}

int reset_color(char *buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf + n, cap - n, "\033[0m");
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;
    return n + w;
}

int render_bar(POS start, POS end, char *buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    if (start.row != end.row && start.col != end.col) return n;
    n = mov_cur(start, buf, n, cap);
    if (n < 0 || (size_t)n >= cap) return n;
    if (start.row == end.row) {
        for (unsigned int col = start.col; col < end.col && cap - (size_t)n > 5; col++)
            buf[n++] = ' ';
    } else {
        for (unsigned int row = start.row; row < end.row; row++) {
            POS position = {row, start.col};
            n = mov_cur(position, buf, n, cap);
            if (n < 0 || (size_t)n >= cap || cap - (size_t)n <= 5) break;
            buf[n++] = ' ';
        }
    }
    return n;
}

int render_line(POS start, POS end, char *buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    if(start.row == end.row) {
        n = mov_cur(start, buf, n, cap);
        for (int i = 0; i < (end.col - start.col) && n < (cap - 64); i++) {
            buf[n] = '\xE2';
            buf[n+1] = '\x94';
            buf[n+2] = '\x80';
            n += 3;
        }
        //n = reset_color(buf, n, cap);
    } else if(start.col == end.col) {
        n = mov_cur(start, buf, n, cap);
        for (int i = 0; i < (end.row - start.row) && n < (cap - 64); i++)
        {
            buf[n] = '\xE2';
            buf[n+1] = '\x94';
            buf[n+2] = '\x82';
            n += 3;
            start.row++;
            n = mov_cur(start, buf, n, cap);
        }
    }
    return n;
}

static int valid_output(char *buf, int n, size_t cap) {
    if (!buf || n < 0 || (size_t)n > cap) { errno = EINVAL; return 0; }
    if (cap > INT_MAX) { errno = EOVERFLOW; return 0; }
    return 1;
}

static int append_bytes(const char *bytes, size_t length, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (length > cap - (size_t)n) { errno = ENOSPC; return -1; }
    memcpy(buf + n, bytes, length);
    return n + (int)length;
}

// 先在足够大的局部数组中生成坐标命令，再按实际长度追加，不复制 NUL。
static int append_cursor(POS start, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    char command[64];
    int length = mov_cur(start, command, 0, sizeof(command));
    return append_bytes(command, (size_t)length, buf, n, cap);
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
    n = append_cursor(start, buf, n, cap);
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
        n = append_cursor(position, buf, n, cap);
        n = append_bytes(glyph.bytes, glyph.byte_length, buf, n, cap);
    }
    return n;
}

int render_text(POS start, const char *text, int text_len, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!start.row || !start.col || text_len < 0 || (!text && text_len)) { errno = EINVAL; return -1; }
    if (!text_len) return n;
    n = append_cursor(start, buf, n, cap);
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
    n = append_cursor(start, buf, n, cap);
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
    char command[64];
    if (r->style.fill_background) {
        int length = set_bg(r->style.background_color, command, 0, sizeof(command));
        n = append_bytes(command, (size_t)length, buf, n, cap);
        Glyph space = {" ", 1, 1};
        for (size_t row = 0; row < r->height && n >= 0; row++)
            n = render_horizontal((POS){y + (unsigned int)row, x}, space, (int)r->width, buf, n, cap);
    }
    if (sides && n >= 0) {
        int length = set_fg(r->style.border_color, command, 0, sizeof(command));
        n = append_bytes(command, (size_t)length, buf, n, cap);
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
    return append_bytes("\033[0m", 4, buf, n, cap);
}
