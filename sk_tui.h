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



void clear_screen();
int mov_cur(POS p, char* buf, int n , size_t cap);
int fill_text(POS start, char* text, int text_len, char* buf, int n, size_t cap);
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
