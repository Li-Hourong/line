#define _XOPEN_SOURCE 700
#include "screen.h"
#include "config.h"
#include "buffer.h"
#include "sk_tui.h"
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define MAX_BUF 16

void screen_init(Screen* s) {
    s->buf_list = (Buffer**)malloc(MAX_BUF*sizeof(Buffer*));
    s->buf_count = 0;
    s->focus = 0;
}

void screen_free(Screen* s) {
    for(int i = 0;i<s->buf_count;i++) {
        buffer_free(s->buf_list[i]);
    }
    free(s->buf_list);
}

void render_screen(Screen* s){
    for(int i = 0;i<s->buf_count;i++) {
        render_buffer(s->buf_list[i]);
    }

    render_state(s);
    
    POS start = s->buf_list[s->focus]->position;
    start.row += s->buf_list[s->focus]->actual_cur_pos.row - s->buf_list[s->focus]->top;
    start.col += s->buf_list[s->focus]->actual_cur_pos.col - s->buf_list[s->focus]->left_col;
    char t[64];
    int n = 0;
    n = mov_cur(start, t, n, sizeof(t));
    write(STDOUT_FILENO, t, n);
}

void add_buf(Screen* s, Buffer* buf) {
    s->buf_list[s->buf_count] = buf;
    s->buf_count++;
}

void render_cli();


// 按终端列宽截断文件名，避免长路径覆盖右侧位置；控制字符显示为 ?。
static void state_text(const char *text, int columns) {
    mbstate_t state = {0};
    size_t remaining = strlen(text);
    while (remaining && columns > 0) {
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
        if (width < 0) {
            write(STDOUT_FILENO, "?", 1);
            columns--;
        } else {
            if (width > columns) break;
            write(STDOUT_FILENO, text, count);
            columns -= width;
        }
        text += count;
        remaining -= count;
    }
}

void render_state(Screen* s) {
    if (s == NULL || s->buf_list == NULL || s->focus < 0 || s->focus >= s->buf_count)
        return;
    Buffer *b = s->buf_list[s->focus];
    if (b == NULL) return;
    int height = get_terminal_height();
    int cols = get_terminal_width();
    if (height < 2 || cols < 1) return;

    POS begin = {(unsigned int)height - 1, 1};
    char command[128];
    int n = mov_cur(begin, command, 0, sizeof(command));
    n = set_bg(command, n, sizeof(command), config.state_bar_bg);
    n = set_fg(command, n, sizeof(command), config.state_bar_txt);
    write(STDOUT_FILENO, command, n);

    // 分块填满整行，不受固定命令缓冲区长度限制。
    char spaces[256];
    memset(spaces, ' ', sizeof(spaces));
    for (int remaining = cols; remaining > 0;) {
        int count = remaining > (int)sizeof(spaces) ? (int)sizeof(spaces) : remaining;
        write(STDOUT_FILENO, spaces, count);
        remaining -= count;
    }

    char location[64];
    int location_length = snprintf(location, sizeof(location), "%lld:%lld",
        (long long)b->actual_cur_pos.row + 1, (long long)b->actual_cur_pos.col + 1);
    int right_edge = cols > 1 ? cols - 1 : cols;
    int visible = location_length < right_edge ? location_length : right_edge;
    POS right = {begin.row, (unsigned int)(right_edge - visible + 1)};
    n = mov_cur(right, command, 0, sizeof(command));
    write(STDOUT_FILENO, command, n);
    write(STDOUT_FILENO, location + location_length - visible, visible);

    // 两端留一个空格；窄窗口中优先显示光标位置。
    int left_col = cols > 2 ? 2 : 1;
    int available = (int)right.col - left_col - 1;
    if (available > 0) {
        POS left = {begin.row, (unsigned int)left_col};
        n = mov_cur(left, command, 0, sizeof(command));
        write(STDOUT_FILENO, command, n);
        const char *marker = b->modified ? " [+]" : "";
        int marker_width = (int)strlen(marker);
        if (marker_width > available) marker_width = 0;
        const char *filename = b->filename && b->filename[0] ? b->filename : "[No Name]";
        state_text(filename, available - marker_width);
        if (marker_width) write(STDOUT_FILENO, marker, marker_width);
    }
    write(STDOUT_FILENO, "\033[0m", 4);

    // 状态栏绘制不能改变用户的编辑位置。
    POS cursor = b->position;
    cursor.row += b->actual_cur_pos.row - b->top;
    cursor.col += b->actual_cur_pos.col - b->left_col;
    n = mov_cur(cursor, command, 0, sizeof(command));
    write(STDOUT_FILENO, command, n);
}
