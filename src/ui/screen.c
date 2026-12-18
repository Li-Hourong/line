#include "screen.h"
#include "config.h"
#include "tui/tui.h"
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>
#include <errno.h>
#include <assert.h>

void screen_init(Screen* s) {
    assert(s != NULL);
    viewport_list_init(&s->view_list);
    s->focus = NULL;
    s->mode = SCREEN_LAYOUT;
    s->workspace_width = 0;
    s->workspace_height = 0;
    screen_resize(s);
}

void screen_resize(Screen *s) {
    assert(s != NULL);
    int width = get_terminal_width();
    int height = get_terminal_height();
    size_t workspace_width = width > 0 ? (size_t)width : 0;
    size_t workspace_height = height > 2 ? (size_t)(height - 2) : 0;

    s->workspace_width = workspace_width;
    s->workspace_height = workspace_height;
    for (ViewportNode *node = s->view_list.head; node; node = node->next)
        viewport_update_rect(&node->viewport, workspace_width, workspace_height);
}

void screen_free(Screen* s) {
    if (!s) return;
    viewport_list_clear(&s->view_list);
    s->focus = NULL;
    s->mode = SCREEN_LAYOUT;
}

int new_viewport(Screen *s, RPOS position, Size size) {
    assert(s != NULL);
    Viewport viewport;
    viewport_init(&viewport, s->workspace_width, s->workspace_height);
    if (viewport_set_layout(&viewport, position, size) < 0) return -1;
    ViewportNode *node = viewport_list_push_front(&s->view_list, &viewport);
    if (!node) return -1;
    s->focus = node;
    return 0;
}

void screen_focus_viewport(Screen *s, ViewportNode *node) {
    assert(s != NULL);
    viewport_list_move_front(&s->view_list, node);
    s->focus = node;
}

void screen_remove_viewport(Screen *s, ViewportNode *node) {
    assert(s != NULL);
    int was_focused = node == s->focus;
    viewport_list_remove(&s->view_list, node);
    if (was_focused) s->focus = s->view_list.head;
}

void render_screen(Screen* s){
    assert(s != NULL);
    size_t cap = 4096;
    char *command = malloc(cap);
    if (!command) return;
    // 表尾为底层，沿 prev 向顶层绘制。
    for (ViewportNode *node = s->view_list.tail; node; node = node->prev) {
        Viewport viewport = node->viewport;
        if (viewport.rect.style.borders && (viewport.rect.width < 2 || viewport.rect.height < 2)) continue;
        if (node == s->focus) viewport.rect.style.border_color = config.cursor_config.cursor_color;
        for (;;) {
            int n = render_viewport(&viewport, command, 0, cap);
            if (n >= 0) {
                if (n) write(STDOUT_FILENO, command, (size_t)n);
                break;
            }
            if (errno != ENOSPC || cap == INT_MAX) { free(command); return; }
            size_t next_cap = cap > (size_t)INT_MAX / 2 ? INT_MAX : cap * 2;
            char *next = realloc(command, next_cap);
            if (!next) { free(command); return; }
            command = next;
            cap = next_cap;
        }
    }
    free(command);
    // render_state 暂时隔离，等待 payload 接入。
    // 内容光标定位在 viewport 的 payload 接入后处理。
}

void render_cli(Screen* s) {
    (void)s;
}


// void render_state(Screen* s) {
//     if (!s || !s->focus) return;
//     int height = get_terminal_height(), cols = get_terminal_width();
//     if (height < 2 || cols < 1) return;

//     size_t cap = (size_t)cols * (MB_LEN_MAX + 1) + 256;
//     char *command = malloc(cap);
//     if (command == NULL) return;
//     POS begin = {(unsigned int)height - 1, 1};
//     POS end = {begin.row, (unsigned int)cols + 1}; // render_bar 的终点不包含在内
//     int n = set_bg(config.state_bar_bg, command, 0, cap);
//     n = render_bar(begin, end, command, n, cap);
//     //n = set_bg(command, n, cap, config.state_bar_bg);
//     n = set_fg(config.state_bar_txt, command, n, cap);

//     char location[64];
//     int length = snprintf(location, sizeof(location), "%lld/%lld:%lld",
//         (long long)b->actual_cur_pos.row + 1,
//         (long long)b->line_count,
//         (long long)get_display_col(b, b->actual_cur_pos.row, b->actual_cur_pos.col) + 1);
//     int right_edge = cols > 4 ? cols - 4 : cols;
//     int visible = length < right_edge ? length : right_edge;
//     POS right = {begin.row, (unsigned int)(right_edge - visible + 1)};
//     n = render_text(right, location + length - visible, visible, command, n, cap);

//     POS left = {begin.row, cols > 4 ? 5u : 1u};
//     int available = (int)right.col - (int)left.col - 1;
//     if (available > 0) {
//         const char *filename = b->filename && b->filename[0] ? b->filename : "[No Name]";
//         int marker = b->modified && available >= 4 ? 4 : 0;
//         int used = 0;
//         n = render_text_clipped(left, filename, available - marker, &used, command, n, cap);
//         left.col += used;
//         if (marker) n = render_text(left, " [+]", marker, command, n, cap);
//     }
//     n = reset_color(command, n, cap);
//     POS cursor = buffer_cursor_position(b);
//     n = mov_cur(cursor, command, n, cap);
//     if (n >= 0) write(STDOUT_FILENO, command, (size_t)n);
//     free(command);
// }
