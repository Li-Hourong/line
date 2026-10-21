#include "screen.h"
#include "buffer.h"
#include "sk_tui.h"
#include <stdlib.h>
#include <unistd.h>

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

void render_state_bar();
void render_cli();
