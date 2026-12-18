#ifndef __H_TUI__
#define __H_TUI__
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    unsigned char r, g, b;
} Color;

typedef struct {
    // 终端坐标：第一行、第一列均为 1。
    unsigned int row, col;
} POS;

typedef struct  {
    float height, width; // 比例：0.5f 表示占参考区域的一半
} Size;

typedef struct {
    float row, col; // 相对参考区域左上角的位置，范围 [0, 1]
} RPOS;

typedef struct Cursor {
    POS position;       // 终端实际坐标，从 (1, 1) 开始；局部偏移须先换算
    bool visible;       // 是否显示真实终端光标
    Color cursor_color;
    Color line_color;
    int pattern;        // 终端光标样式，沿用 set_cur_pattern() 的编号
} Cursor;

typedef struct Glyph {
    const char *bytes;   // 非拥有的 UTF-8 字素视图，调用方保证生命周期
    size_t byte_length;  // 不含字符串结束符
    int width;          // 按当前显示策略计算的终端列数
} Glyph;

typedef enum {
    BORDER_NONE   = 0,
    BORDER_TOP    = 1 << 0,
    BORDER_RIGHT  = 1 << 1,
    BORDER_BOTTOM = 1 << 2,
    BORDER_LEFT   = 1 << 3,
    BORDER_ALL    = BORDER_TOP | BORDER_RIGHT |
                    BORDER_BOTTOM | BORDER_LEFT
} BorderSides;

typedef struct {
    Glyph top;
    Glyph bottom;
    Glyph left;
    Glyph right;

    Glyph top_left;
    Glyph top_right;
    Glyph bottom_left;
    Glyph bottom_right;
} BorderGlyphs;

static const BorderGlyphs BORDER_SINGLE = {
    .top          = {"─", sizeof("─") - 1, 1},
    .bottom       = {"─", sizeof("─") - 1, 1},
    .left         = {"│", sizeof("│") - 1, 1},
    .right        = {"│", sizeof("│") - 1, 1},
    .top_left     = {"┌", sizeof("┌") - 1, 1},
    .top_right    = {"┐", sizeof("┐") - 1, 1},
    .bottom_left  = {"└", sizeof("└") - 1, 1},
    .bottom_right = {"┘", sizeof("┘") - 1, 1},
};

typedef struct {
    unsigned int borders;
    const BorderGlyphs *border_glyphs; // NULL 时使用 BORDER_SINGLE

    Color background_color;
    Color border_color;
    bool fill_background;
} RectStyle;

typedef struct Rect {
    POS position;
    size_t width;  // 包含边框的总列数
    size_t height; // 包含边框的总行数
    RectStyle style;
} Rect;

/*
    w_开头函数直接调用write写入, 其他函数则需要传入buf
    不以w_开头的函数, 一般把payload放在前几个参数, 把buf, n, cap放在最后
*/

// 以下向 buf 追加命令的 int 接口（含 mov_cur、set_*、reset_color、render_*）统一约定：
// - 成功返回新的已用字节数 n，不添加 NUL，恰好写满 cap 也是成功。
// - 容量不足返回 -1 / ENOSPC，参数错误返回 -1 / EINVAL，长度溢出为 EOVERFLOW。
// - 失败可能已修改 buf，应放弃本次输出；传入 n < 0 时原样返回 n，保持 errno。
// - 调用方必须检查最终 n >= 0 后才能将其作为 write() 的长度。
// - text / Glyph 的源数据不可与 buf 的输出范围重叠。
// - cap 不得超过 INT_MAX；不需要输出时允许 n == cap，否则返回 ENOSPC。
int get_terminal_width();
int get_terminal_height();
void w_clear_screen();
void w_enter_alt_screen();
void w_exit_alt_screen();
void w_reset_cursor();
int set_cur_visible(int visible, char *buf, int n, size_t cap);
int mov_cur(POS p, char* buf, int n , size_t cap);
int set_cur_color(Color c, char* buf, int n, size_t cap);
int set_cur_pattern(int pattern, char* buf, int n, size_t cap); // pattern: 0..7
// text_len 为字节数，原样追加文本，不做显示列裁剪；零长度不输出。
int render_text(POS start, const char* text, int text_len, char* buf, int n, size_t cap);
// columns 为最大显示列数；columns_used 可为 NULL，成功时写入实际使用的列数。
// 按 columns 裁剪是正常操作；缓冲区放不下裁剪后的结果则返回 -1。
// 按当前 locale 逐码点计算列宽，非打印字符或无效编码替换为 '?'。
int render_text_clipped(POS start, const char *text, int columns, int *columns_used,
                        char *buf, int n, size_t cap);
// 起点包含、终点不包含；仅支持向右的水平线或向下的垂直线。
// 起终点相同不输出；斜线或反向区间返回 -1 / EINVAL。
int render_bar(POS start, POS end, char *buf, int n, size_t cap);
int render_line(POS start, POS end, char *buf, int n, size_t cap);
// 仅向 buf 追加命令；成功返回新的字节数，失败返回 -1 并设置 errno。
// 调用方提供一个完整字素及其正确列宽；无需以 NUL 结束，字素宽度必须为正。
// vertical 的 length 是行数；horizontal 的 length 是列数，不输出放不下的字素。
int render_vertical(POS start, Glyph c, int length, char *buf, int n, size_t cap);
int render_horizontal(POS start, Glyph c, int length, char *buf, int n, size_t cap);
int set_fg(Color c, char *buf, int n, size_t cap);
int set_bg(Color c, char *buf, int n, size_t cap);
int reset_color(char *buf, int n, size_t cap);
// 边框字素必须为 1 列；有边框时矩形至少 2×2，无边框时可为 1×1。
// 只绘制启用的边，相邻两边启用时绘制对应拐角；结束后恢复默认颜色。
// 容量/参数错误时返回 -1、设置 errno，buf 可能已部分修改；宽或高为 0 时不输出。
int render_rect(Rect* r, char* buf, int n, size_t cap);


#endif
