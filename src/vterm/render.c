#define _XOPEN_SOURCE 700
#include "internal.h"
#include "config.h"
#include <wchar.h>

static Color rgb(const Terminal *t, VTermColor color) {
    if (VTERM_COLOR_IS_DEFAULT_FG(&color)) return config.global_fg;
    if (VTERM_COLOR_IS_DEFAULT_BG(&color)) return config.global_bg;
    vterm_screen_convert_color_to_rgb(t->screen, &color);
    return (Color){color.rgb.red, color.rgb.green, color.rgb.blue};
}

static bool same(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

// 缩窄网格后宽字符可能失去续格。右侧放不下时用空格覆盖残留内容。
static int cell_text(const Terminal *t, VTermPos pos, const VTermScreenCell *cell,
                     int width, char *text) {
    uint32_t ch = cell->chars[0];
    if (ch >= 32 && ch != UINT32_MAX && !(ch >= 127 && ch < 160) &&
        !cell->attrs.conceal && cell->width == width && wcwidth(ch) <= width) {
        VTermRect rect = {pos.row, pos.row + 1, pos.col, pos.col + 1};
        return (int)vterm_screen_get_text(t->screen, text, 4 * VTERM_MAX_CHARS_PER_CELL, rect);
    }
    for (int i = 0; i < width; i++) text[i] = ' ';
    return width;
}

static int render_rows(const Terminal *t, const PayloadArea *area, bool partial,
                       char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (t->paused || !t->vt || !area->rows || !area->cols) return n;
    int rows, cols;
    vterm_get_size(t->vt, &rows, &cols);
    if (area->rows < (size_t)rows) rows = (int)area->rows;
    if (area->cols < (size_t)cols) cols = (int)area->cols;

    int start_row = partial ? t->dirty_start : 0;
    if (partial && rows > t->dirty_end) rows = t->dirty_end;
    if (start_row >= rows) return n;

    // 同色连续单元合并成一条 TUI 文本命令。所有临时状态只属于本次绘制。
    Color fg = {0}, bg = {0};
    bool first = true;
    for (int row = start_row; row < rows; row++) {
        char run[1024];
        int len = 0;
        POS start = {area->origin.row + row, area->origin.col};
        for (int col = 0; col < cols;) {
            VTermPos pos = {row, col};
            VTermScreenCell cell;
            vterm_screen_get_cell(t->screen, pos, &cell);
            Color next_fg = rgb(t, cell.attrs.reverse ? cell.bg : cell.fg);
            Color next_bg = rgb(t, cell.attrs.reverse ? cell.fg : cell.bg);
            bool change = first || !same(fg, next_fg) || !same(bg, next_bg);
            if (len && (change || sizeof(run) - len < 4 * VTERM_MAX_CHARS_PER_CELL)) {
                n = render_text(start, run, len, buf, n, cap);
                if (n < 0) return n;
                len = 0;
                start.col = area->origin.col + col;
            }
            if (change) {
                if (first || !same(fg, next_fg)) n = set_fg(next_fg, buf, n, cap);
                if (first || !same(bg, next_bg)) n = set_bg(next_bg, buf, n, cap);
                if (n < 0) return n;
                fg = next_fg;
                bg = next_bg;
                first = false;
            }
            int width = cell.width == 2 && col + 1 < cols ? 2 : 1;
            len += cell_text(t, pos, &cell, width, run + len);
            col += width;
        }
        n = render_text(start, run, len, buf, n, cap);
        if (n < 0) return n;
    }
    return reset_color(buf, n, cap);
}

int terminal_render(const void *data, const PayloadArea *area, char *buf, int n, size_t cap) {
    return render_rows(data, area, false, buf, n, cap);
}

int terminal_render_damage(const void *data, const PayloadArea *area, char *buf, int n, size_t cap) {
    return render_rows(data, area, true, buf, n, cap);
}
