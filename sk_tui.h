#ifndef SK_TUI
#define SK_TUI
#include <stddef.h>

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

void clear_screen();
int mov_cur(POS p, char* buf, int n , size_t cap);
int set_cur_color(Color c, char* buf, int n, size_t cap);
int set_cur_pattern(int pattern, char* buf, int n, size_t cap);
void reset_cursor();
int fill_text(POS start, const char* text, int text_len, char* buf, int n, size_t cap);
// columns 为最大显示列数；columns_used 可为 NULL，返回实际使用的列数。
int fill_text_clipped(POS start, const char *text, int columns, char *buf,
                      int n, size_t cap, int *columns_used);
int fill_bar(POS start, POS end, char *buf, int n, size_t cap);
int fill_line(POS start, POS end, char *buf, int n, size_t cap);
void enter_alt_screen();
void exit_alt_screen();
int get_terminal_width();
int get_terminal_height();
int set_fg(char *buf, int n, size_t cap, Color c);
int set_bg(char *buf, int n, size_t cap, Color c);
int reset_color(char *buf, int n, size_t cap);



#endif
