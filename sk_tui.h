#ifndef SK_TUI
#define SK_TUI
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    unsigned char r, g, b;
} Color;

typedef struct {
    // 终端坐标：第一行、第一列均为 1。
    unsigned int row, col;
} POS;

typedef struct Cursor {
    Color cursor_color;
    Color line_color;
    int pattern; // 1, 2 for block 3, 4 for underscore 5, 6 for |
} Cursor;

typedef struct Grapheme {
    const char *bytes;   // 非拥有的 UTF-8 字素视图，调用方保证生命周期
    size_t byte_length;  // 不含字符串结束符
    int width;          // 按当前显示策略计算的终端列数
} Grapheme;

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
    Grapheme top;
    Grapheme bottom;
    Grapheme left;
    Grapheme right;

    Grapheme top_left;
    Grapheme top_right;
    Grapheme bottom_left;
    Grapheme bottom_right;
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

// 以下向 buf 追加命令的 int 接口统一约定：
// - 成功返回新的已用字节数 n，不添加 NUL，恰好写满 cap 也是成功。
// - 容量不足返回 -1 / ENOSPC，参数错误返回 -1 / EINVAL，长度溢出为 EOVERFLOW。
// - 失败不修改 buf；传入 n < 0 时原样返回 n，保持 errno，支持错误链式传播。
// - 调用方必须检查最终 n >= 0 后才能将其作为 write() 的长度。
// - text / Grapheme 的源数据不可与 buf 的输出范围重叠。
void clear_screen();
int mov_cur(POS p, char* buf, int n , size_t cap);
int set_cur_color(Color c, char* buf, int n, size_t cap);
int set_cur_pattern(int pattern, char* buf, int n, size_t cap); // pattern: 0..7
void reset_cursor();
int render_text(POS start, const char* text, int text_len, char* buf, int n, size_t cap);
// columns 为最大显示列数；columns_used 可为 NULL，成功时写入实际使用的列数。
// 按 columns 裁剪是正常操作；缓冲区放不下裁剪后的结果则返回 -1。
int render_text_clipped(POS start, const char *text, int columns, char *buf,
                      int n, size_t cap, int *columns_used);
int render_bar(POS start, POS end, char *buf, int n, size_t cap);
int render_line(POS start, POS end, char *buf, int n, size_t cap);
// 仅向 buf 追加命令；成功返回新的字节数，失败返回 -1 并设置 errno，buf 不变。
// 调用方提供一个完整字素及其正确列宽；无需以 NUL 结束，字素宽度必须为正。
// vertical 的 length 是行数；horizontal 的 length 是列数，不输出放不下的字素。
int render_vertical(POS start, int length, char *buf, int n, size_t cap, Grapheme c);
int render_horizontal(POS start, int length, char *buf, int n, size_t cap, Grapheme c);
void enter_alt_screen();
void exit_alt_screen();
int get_terminal_width();
int get_terminal_height();
int set_fg(char *buf, int n, size_t cap, Color c);
int set_bg(char *buf, int n, size_t cap, Color c);
int reset_color(char *buf, int n, size_t cap);
// 边框字素必须为 1 列；有边框时矩形至少 2×2，无边框时可为 1×1。
// 只绘制启用的边，相邻两边启用时绘制对应拐角；结束后恢复默认颜色。
// 容量/参数错误时返回 -1、设置 errno 且 buf 不变；宽或高为 0 时不输出。
int render_rect(char* buf, int n, size_t cap, Rect r);


#endif
