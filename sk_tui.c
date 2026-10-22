#define _XOPEN_SOURCE 700
#include <unistd.h>
#include <sys/ioctl.h>
#include "sk_tui.h"
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>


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
    int w = snprintf(buf + n, cap - n, "\033[%d;%dH", p.row, p.col);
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

int fill_bar(POS start, POS end, char *buf, int n, size_t cap) {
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
    return reset_color(buf, n, cap);
}

int fill_line(POS start, POS end, char *buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap) return n;
    if(start.row == end.row) {
        n = mov_cur(start, buf, n, cap);
        for (int i = 0; i < (end.col - start.col) && n < (cap - 64); i++) {
            buf[n] = '\xE2';
            buf[n+1] = '\x94';
            buf[n+2] = '\x80';
            n += 3;
        }
        n = reset_color(buf, n, cap);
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

int fill_text(POS start, const char* text, int text_len, char* buf, int n, size_t cap) {
    if (n < 0 || (size_t)n >= cap || text_len < 0) return n;
    n = mov_cur(start, buf, n, cap);
    if (n < 0 || (size_t)n >= cap) return n;
    size_t count = (size_t)text_len;
    if (count > cap - (size_t)n) count = cap - (size_t)n;
    memcpy(buf + n, text, count);
    return n + (int)count;
}

// 按终端列宽裁剪文字，避免截断 UTF-8 字符，并替换不可显示的控制字符。
int fill_text_clipped(POS start, const char *text, int columns, char *buf,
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
