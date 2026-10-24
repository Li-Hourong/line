#define _XOPEN_SOURCE 700
#include "sk_tui.h"
#include <unistd.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>

// NULL bytes 表示预先测量：任何失败都在修改调用方缓冲区前发现。
typedef struct {
    char *bytes;
    size_t used, capacity;
    int error;
} DrawBuffer;

static int valid_output(char *buf, int n, size_t cap) {
    if (!buf || n < 0 || (size_t)n > cap) { errno = EINVAL; return 0; }
    if (cap > INT_MAX) { errno = EOVERFLOW; return 0; }
    return 1;
}

static void draw_append(DrawBuffer *out, const char *bytes, size_t length) {
    if (out->error) return;
    if (length > out->capacity - out->used) { out->error = ENOSPC; return; }
    if (out->bytes && length) memcpy(out->bytes + out->used, bytes, length);
    out->used += length;
}

static void draw_move(DrawBuffer *out, POS position) {
    if (out->error) return;
    char command[64];
    int n = mov_cur(position, command, 0, sizeof(command));
    if (n < 0) { out->error = errno; return; }
    draw_append(out, command, (size_t)n);
}

static int valid_glyph(Grapheme glyph) {
    return glyph.bytes != NULL && glyph.byte_length > 0 && glyph.width > 0;
}

// 所有控制序列先在局部数组中生成，不把 snprintf 的截断结果交给终端。
static int append_command(char *buf, int n, size_t cap, const char *format, ...) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    char command[128];
    va_list args;
    va_start(args, format);
    int count = vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    if (count < 0) return -1;
    if ((size_t)count >= sizeof(command)) { errno = EOVERFLOW; return -1; }
    if ((size_t)count > cap - (size_t)n) { errno = ENOSPC; return -1; }
    memcpy(buf + n, command, (size_t)count);
    return n + count;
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

int mov_cur(POS p, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!p.row || !p.col) { errno = EINVAL; return -1; }
    return append_command(buf, n, cap, "\033[%u;%uH", p.row, p.col);
}

int set_cur_color(Color c, char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033]12;#%02X%02X%02X\007",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int set_cur_pattern(int pattern, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (pattern < 0 || pattern > 7) { errno = EINVAL; return -1; }
    return append_command(buf, n, cap, "\033[%d q", pattern);
}

void reset_cursor(void) {
    char command[64];
    Color origin = {0xFF, 0xFF, 0xFF};
    int n = set_cur_color(origin, command, 0, sizeof(command));
    n = set_cur_pattern(1, command, n, sizeof(command));
    if (n >= 0) write(STDOUT_FILENO, command, (size_t)n);
}

void clear_screen(void) {
    write(STDOUT_FILENO, "\033[2J", 4);
}

void enter_alt_screen(void) {
    write(STDOUT_FILENO, "\033[?1049h", 8);
}

void exit_alt_screen(void) {
    write(STDOUT_FILENO, "\033[?1049l", 8);
}

int set_fg(char *buf, int n, size_t cap, Color c) {
    return append_command(buf, n, cap, "\033[38;2;%u;%u;%um",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int set_bg(char *buf, int n, size_t cap, Color c) {
    return append_command(buf, n, cap, "\033[48;2;%u;%u;%um",
                          (unsigned int)c.r, (unsigned int)c.g, (unsigned int)c.b);
}

int reset_color(char *buf, int n, size_t cap) {
    return append_command(buf, n, cap, "\033[0m");
}

static int render_axis(POS start, POS end, char *buf, int n, size_t cap,
                       Grapheme horizontal, Grapheme vertical) {
    if (n < 0) return n;
    if (!start.row || !start.col || !end.row || !end.col) { errno = EINVAL; return -1; }
    if (start.row == end.row && end.col >= start.col) {
        unsigned int length = end.col - start.col;
        if (length > INT_MAX) { errno = EOVERFLOW; return -1; }
        return render_horizontal(start, (int)length, buf, n, cap, horizontal);
    }
    if (start.col == end.col && end.row >= start.row) {
        unsigned int length = end.row - start.row;
        if (length > INT_MAX) { errno = EOVERFLOW; return -1; }
        return render_vertical(start, (int)length, buf, n, cap, vertical);
    }
    errno = EINVAL;
    return -1;
}

int render_bar(POS start, POS end, char *buf, int n, size_t cap) {
    Grapheme space = {" ", 1, 1};
    return render_axis(start, end, buf, n, cap, space, space);
}

int render_line(POS start, POS end, char *buf, int n, size_t cap) {
    return render_axis(start, end, buf, n, cap, BORDER_SINGLE.top, BORDER_SINGLE.left);
}

int render_text(POS start, const char *text, int text_len, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (text_len < 0 || (!text && text_len)) { errno = EINVAL; return -1; }
    if (!text_len) return n;
    DrawBuffer out = {NULL, (size_t)n, cap, 0};
    draw_move(&out, start);
    draw_append(&out, text, (size_t)text_len);
    if (out.error) { errno = out.error; return -1; }
    out = (DrawBuffer){buf, (size_t)n, cap, 0};
    draw_move(&out, start);
    draw_append(&out, text, (size_t)text_len);
    return (int)out.used;
}

static void draw_clipped_text(DrawBuffer *out, POS start, const char *text,
                              int columns, int *columns_used) {
    draw_move(out, start);
    mbstate_t state = {0};
    size_t remaining = strlen(text);
    int used = 0;
    while (remaining && used < columns && !out->error) {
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
        if (width > columns - used) break; // 按显示列裁剪是正常操作，容量不足则是错误。
        draw_append(out, bytes, bytes_count);
        if (out->error) break;
        used += width;
        text += count;
        remaining -= count;
    }
    *columns_used = used;
}

int render_text_clipped(POS start, const char *text, int columns, char *buf,
                         int n, size_t cap, int *columns_used) {
    if (n < 0) return n;
    if (!valid_output(buf, n, cap)) return -1;
    if (!text || columns < 0) { errno = EINVAL; return -1; }
    if (!columns || !*text) {
        if (columns_used) *columns_used = 0;
        return n;
    }
    int used;
    DrawBuffer out = {NULL, (size_t)n, cap, 0};
    draw_clipped_text(&out, start, text, columns, &used);
    if (out.error) { errno = out.error; return -1; }
    out = (DrawBuffer){buf, (size_t)n, cap, 0};
    draw_clipped_text(&out, start, text, columns, &used);
    if (columns_used) *columns_used = used;
    return (int)out.used;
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
    if (n < 0) return n;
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
    if (n < 0) { if (!out->error) out->error = errno; return; }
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
    if (n < 0) return n;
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
