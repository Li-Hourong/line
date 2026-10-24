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

void reset_cursor() {
    char command[64];
    Color origin = {0xFF,0xFF,0xFF};
    int n = set_cur_color(origin, command, 0, sizeof(command));
    n = set_cur_pattern(1, command, n, sizeof(command));
    write(STDOUT_FILENO, command, n);
}


void clear_screen() {
    write(STDOUT_FILENO, "\033[2J", 4);
}

void enter_alt_screen() {
    write(STDOUT_FILENO, "\033[?1049h", 8);

}

void exit_alt_screen() {
    write(STDOUT_FILENO, "\033[?1049l", 8);
}

int set_fg(char *buf, int n, size_t cap, Color c) {
    if (n < 0 || (size_t)n >= cap) return n;
    int w = snprintf(buf + n, cap - n,
                     "\033[38;2;%d;%d;%dm", c.r, c.g, c.b);
    if (w < 0 || (size_t)w >= cap - n) return (int)cap;  // 截断
    return n + w;
}

int set_bg(char *buf, int n, size_t cap, Color c) {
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
    if (start.row == end.row && end.col >= start.col && end.col - start.col <= INT_MAX)
        return render_horizontal(start, (int)(end.col - start.col), buf, n, cap, BORDER_SINGLE.top);
    if (start.col == end.col && end.row >= start.row && end.row - start.row <= INT_MAX)
        return render_vertical(start, (int)(end.row - start.row), buf, n, cap, BORDER_SINGLE.left);
    errno = EINVAL;
    return -1;
}

int render_text(POS start, const char* text, int text_len, char* buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap || text_len < 0) return n;
    n = mov_cur(start, buf, n, cap);
    if (n < 0 || (size_t)n >= cap) return n;
    size_t count = (size_t)text_len;
    if (count > cap - (size_t)n) count = cap - (size_t)n;
    memcpy(buf + n, text, count);
    return n + (int)count;
}

// 按终端列宽裁剪文字，避免截断 UTF-8 字符，并替换不可显示的控制字符。
int render_text_clipped(POS start, const char *text, int columns, char *buf,
                      int n, size_t cap, int *columns_used) {
    if (columns_used) *columns_used = 0;
    if (n < 0 || (size_t)n >= cap) return n;
    n = mov_cur(start, buf, n, cap);
    if (n < 0 || (size_t)n >= cap) return n;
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
            if (count == 0) break;
            width = wcwidth(ch);
        }
        const char *bytes = width < 0 ? "?" : text;
        size_t bytes_count = width < 0 ? 1 : count;
        if (width < 0) width = 1;
        if (width > columns - used || bytes_count > cap - (size_t)n) break;
        memcpy(buf + n, bytes, bytes_count);
        n += (int)bytes_count;
        used += width;
        text += count;
        remaining -= count;
    }
    if (columns_used) *columns_used = used;
    return n;
}

// 先测量再填充，失败不会在调用方缓冲区留下半个字素或半段命令。
typedef struct {
    char *bytes; // NULL 表示测量阶段
    size_t used, capacity;
    int error;
} DrawBuffer;

static void draw_append(DrawBuffer *out, const char *bytes, size_t length) {
    if (out->error) return;
    if (length > out->capacity - out->used) { out->error = ENOSPC; return; }
    if (out->bytes && length) memcpy(out->bytes + out->used, bytes, length);
    out->used += length;
}

static void draw_move(DrawBuffer *out, POS position) {
    char command[64];
    int n = mov_cur(position, command, 0, sizeof(command));
    draw_append(out, command, (size_t)n);
}

static int valid_glyph(Grapheme glyph) {
    return glyph.bytes != NULL && glyph.byte_length > 0 && glyph.width > 0;
}

static int valid_output(char *buf, int n, size_t cap) {
    if (!buf || n < 0 || (size_t)n > cap) { errno = EINVAL; return 0; }
    if (cap > INT_MAX) { errno = EOVERFLOW; return 0; }
    return 1;
}

static void draw_horizontal(DrawBuffer *out, POS start, int length, Grapheme glyph) {
    size_t count = (size_t)length / (size_t)glyph.width;
    if (!count) return;
    draw_move(out, start);
    if (out->error) return;
    if (count > (out->capacity - out->used) / glyph.byte_length) {
        out->error = ENOSPC;
        return;
    }
    if (out->bytes) {
        for (size_t i = 0; i < count; i++) {
            memcpy(out->bytes + out->used, glyph.bytes, glyph.byte_length);
            out->used += glyph.byte_length;
        }
    } else out->used += count * glyph.byte_length;
}

static void draw_vertical(DrawBuffer *out, POS start, int length, Grapheme glyph) {
    for (int i = 0; i < length && !out->error; i++) {
        POS position = {start.row + (unsigned int)i, start.col};
        draw_move(out, position);
        draw_append(out, glyph.bytes, glyph.byte_length);
    }
}

static int render_repeat(POS start, int length, char *buf, int n, size_t cap,
                         Grapheme glyph, int vertical) {
    if (!valid_output(buf, n, cap)) return -1;
    if (length < 0) { errno = EINVAL; return -1; }
    if (!length) return n;
    if (!start.row || !start.col || !valid_glyph(glyph)) { errno = EINVAL; return -1; }
    size_t columns = vertical ? (size_t)glyph.width :
        (size_t)(length / glyph.width) * (size_t)glyph.width;
    if ((vertical && (unsigned int)(length - 1) > UINT_MAX - start.row) ||
        (columns && columns - 1 > UINT_MAX - start.col)) {
        errno = EOVERFLOW;
        return -1;
    }
    DrawBuffer out = {NULL, (size_t)n, cap, 0};
    if (vertical) draw_vertical(&out, start, length, glyph);
    else draw_horizontal(&out, start, length, glyph);
    if (out.error) { errno = out.error; return -1; }
    out = (DrawBuffer){buf, (size_t)n, cap, 0};
    if (vertical) draw_vertical(&out, start, length, glyph);
    else draw_horizontal(&out, start, length, glyph);
    return (int)out.used;
}

int render_vertical(POS start, int length, char *buf, int n, size_t cap, Grapheme c) {
    return render_repeat(start, length, buf, n, cap, c, 1);
}

int render_horizontal(POS start, int length, char *buf, int n, size_t cap, Grapheme c) {
    return render_repeat(start, length, buf, n, cap, c, 0);
}

static int border_valid(unsigned int sides, const BorderGlyphs *g) {
    Grapheme glyphs[] = {g->top, g->right, g->bottom, g->left,
                        g->top_left, g->top_right, g->bottom_left, g->bottom_right};
    unsigned int required[] = {BORDER_TOP, BORDER_RIGHT, BORDER_BOTTOM, BORDER_LEFT,
        BORDER_TOP | BORDER_LEFT, BORDER_TOP | BORDER_RIGHT,
        BORDER_BOTTOM | BORDER_LEFT, BORDER_BOTTOM | BORDER_RIGHT};
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(*glyphs); i++) {
        if ((sides & required[i]) == required[i] &&
            (!valid_glyph(glyphs[i]) || glyphs[i].width != 1)) return 0;
    }
    return 1;
}

static void draw_color(DrawBuffer *out, Color color, int background) {
    char command[64];
    int n = background ? set_bg(command, 0, sizeof(command), color)
                       : set_fg(command, 0, sizeof(command), color);
    draw_append(out, command, (size_t)n);
}

static void draw_rectangle(DrawBuffer *out, const Rect *r, const BorderGlyphs *g) {
    unsigned int sides = r->style.borders;
    int top = !!(sides & BORDER_TOP), bottom = !!(sides & BORDER_BOTTOM);
    int left = !!(sides & BORDER_LEFT), right = !!(sides & BORDER_RIGHT);
    unsigned int x = r->position.col, y = r->position.row;
    unsigned int last_x = x + (unsigned int)r->width - 1;
    unsigned int last_y = y + (unsigned int)r->height - 1;
    if (r->style.fill_background) {
        draw_color(out, r->style.background_color, 1);
        Grapheme space = {" ", 1, 1};
        for (size_t row = 0; row < r->height && !out->error; row++)
            draw_horizontal(out, (POS){y + (unsigned int)row, x}, (int)r->width, space);
    }
    if (sides) {
        draw_color(out, r->style.border_color, 0);
        if (top) draw_horizontal(out, (POS){y, x + left}, (int)r->width - left - right, g->top);
        if (bottom) draw_horizontal(out, (POS){last_y, x + left}, (int)r->width - left - right, g->bottom);
        if (left) draw_vertical(out, (POS){y + top, x}, (int)r->height - top - bottom, g->left);
        if (right) draw_vertical(out, (POS){y + top, last_x}, (int)r->height - top - bottom, g->right);
        if (top && left) draw_horizontal(out, (POS){y, x}, 1, g->top_left);
        if (top && right) draw_horizontal(out, (POS){y, last_x}, 1, g->top_right);
        if (bottom && left) draw_horizontal(out, (POS){last_y, x}, 1, g->bottom_left);
        if (bottom && right) draw_horizontal(out, (POS){last_y, last_x}, 1, g->bottom_right);
    }
    draw_append(out, "\033[0m", 4);
}

int render_rect(char *buf, int n, size_t cap, Rect r) {
    if (!valid_output(buf, n, cap)) return -1;
    if (!r.width || !r.height) return n;
    if (!r.position.row || !r.position.col || (r.style.borders & ~(unsigned int)BORDER_ALL) ||
        (r.style.borders && (r.width < 2 || r.height < 2))) { errno = EINVAL; return -1; }
    if (r.width > INT_MAX || r.height > INT_MAX ||
        r.width - 1 > UINT_MAX - r.position.col || r.height - 1 > UINT_MAX - r.position.row) {
        errno = EOVERFLOW;
        return -1;
    }
    if (!r.style.borders && !r.style.fill_background) return n;
    const BorderGlyphs *glyphs = r.style.border_glyphs ? r.style.border_glyphs : &BORDER_SINGLE;
    if (r.style.borders && !border_valid(r.style.borders, glyphs)) { errno = EINVAL; return -1; }
    DrawBuffer out = {NULL, (size_t)n, cap, 0};
    draw_rectangle(&out, &r, glyphs);
    if (out.error) { errno = out.error; return -1; }
    out = (DrawBuffer){buf, (size_t)n, cap, 0};
    draw_rectangle(&out, &r, glyphs);
    return (int)out.used;
}
