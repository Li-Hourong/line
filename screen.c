#include "screen.h"
#include "config.h"
#include "buffer.h"
#include "sk_tui.h"
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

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
    
    POS start = buffer_cursor_position(s->buf_list[s->focus]);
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


void render_state(Screen* s) {
    if (s == NULL || s->buf_list == NULL || s->focus < 0 || s->focus >= s->buf_count)
        return;
    Buffer *b = s->buf_list[s->focus];
    int height = get_terminal_height(), cols = get_terminal_width();
    if (b == NULL || height < 2 || cols < 1) return;

    size_t cap = (size_t)cols * (MB_LEN_MAX + 1) + 256;
    char *command = malloc(cap);
    if (command == NULL) return;
    POS begin = {(unsigned int)height - 1, 1};
    POS end = {begin.row, (unsigned int)cols + 1}; // render_bar 的终点不包含在内
    int n = set_bg(command, 0, cap, config.state_bar_bg);
    n = render_bar(begin, end, command, n, cap);
    //n = set_bg(command, n, cap, config.state_bar_bg);
    n = set_fg(command, n, cap, config.state_bar_txt);

    char location[64];
    int length = snprintf(location, sizeof(location), "%lld/%lld:%lld",
        (long long)b->actual_cur_pos.row + 1,
        (long long)b->line_count,
        (long long)get_display_col(b, b->actual_cur_pos.row, b->actual_cur_pos.col) + 1);
    int right_edge = cols > 4 ? cols - 4 : cols;
    int visible = length < right_edge ? length : right_edge;
    POS right = {begin.row, (unsigned int)(right_edge - visible + 1)};
    n = render_text(right, location + length - visible, visible, command, n, cap);

    POS left = {begin.row, cols > 4 ? 5u : 1u};
    int available = (int)right.col - (int)left.col - 1;
    if (available > 0) {
        const char *filename = b->filename && b->filename[0] ? b->filename : "[No Name]";
        int marker = b->modified && available >= 4 ? 4 : 0;
        int used = 0;
        n = render_text_clipped(left, filename, available - marker, command, n, cap, &used);
        left.col += used;
        if (marker) n = render_text(left, " [+]", marker, command, n, cap);
    }
    n = reset_color(command, n, cap);
    POS cursor = buffer_cursor_position(b);
    n = mov_cur(cursor, command, n, cap);
    write(STDOUT_FILENO, command, n);
    free(command);
}
