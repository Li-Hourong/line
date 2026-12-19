#include "screen.h"
#include "config.h"
#include "tui/tui.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <errno.h>
#include <assert.h>

void screen_init(Screen* s) {
    assert(s != NULL);
    s->cli = (CLI){0};
    viewport_list_init(&s->view_list);
    s->switch_prev = NULL;
    s->focus = NULL;
    s->mode = SCREEN_CONTENT;
    s->workspace_width = 0;
    s->workspace_height = 0;
    screen_resize(s);
}

void screen_resize(Screen *s) {
    assert(s != NULL);
    int width = get_terminal_width();
    int height = get_terminal_height();
    size_t workspace_width = width > 0 ? (size_t)width : 0;
    size_t workspace_height = height > 1 ? (size_t)(height - 1) : 0;

    s->terminal_height = height;
    s->workspace_width = workspace_width;
    s->workspace_height = workspace_height;
    for (ViewportNode *node = s->view_list.head; node; node = node->next)
        if (viewport_update_rect(&node->viewport, workspace_width, workspace_height) < 0)
            strcpy(s->cli.message, "Payload resize failed");
}

void screen_free(Screen* s) {
    if (!s) return;
    viewport_list_clear(&s->view_list);
    s->switch_prev = NULL;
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
    s->switch_prev = NULL;
    s->focus = node;
    return 0;
}

void screen_focus_viewport(Screen *s, ViewportNode *node) {
    assert(s != NULL);
    viewport_list_move_front(&s->view_list, node);
    s->switch_prev = NULL;
    s->focus = node;
}

void screen_remove_viewport(Screen *s, ViewportNode *node) {
    assert(s != NULL);
    s->switch_prev = NULL;
    int was_focused = node == s->focus;
    viewport_list_remove(&s->view_list, node);
    if (was_focused) s->focus = s->view_list.head;
}

static void render_footer(Screen *s, bool focus_drawn);

void render_screen(Screen* s){
    assert(s != NULL);
    size_t cap = 4096;
    char *command = malloc(cap);
    if (!command) return;
    bool focus_drawn = false;
    // 表尾为底层，沿 prev 向顶层绘制。
    for (ViewportNode *node = s->view_list.tail; node; node = node->prev) {
        Viewport viewport = node->viewport; // 只读借用内容，焦点边框只改副本
        if (viewport.rect.style.borders && (viewport.rect.width < 2 || viewport.rect.height < 2)) continue;
        if (node == s->focus) viewport.rect.style.border_color = config.cursor_config.cursor_color;
        for (;;) {
            int n = render_viewport(&viewport, command, 0, cap);
            if (n >= 0) {
                if (node == s->focus) focus_drawn = true;
                if (n) write(STDOUT_FILENO, command, (size_t)n);
                break;
            }
            if (errno != ENOSPC || cap == INT_MAX) {
                strcpy(s->cli.message, "Viewport render failed");
                break;
            }
            size_t next_cap = cap > (size_t)INT_MAX / 2 ? INT_MAX : cap * 2;
            char *next = realloc(command, next_cap);
            if (!next) { free(command); return; }
            command = next;
            cap = next_cap;
        }
    }
    free(command);
    render_footer(s, focus_drawn);
}

static void render_footer(Screen *s, bool focus_drawn) {
    const CLI *c = &s->cli;
    size_t width = s->workspace_width;
    unsigned row = s->terminal_height > 0 ? (unsigned)s->terminal_height : 0;
    char buf[sizeof(c->text) + sizeof(c->message) + 128];
    int n = 0;
    Cursor cursor = config.cursor_config;
    cursor.visible = row && width && c->active;
    if (!c->active && s->mode == SCREEN_CONTENT && s->focus && focus_drawn)
        viewport_get_cursor(&s->focus->viewport, &cursor);
    if (cursor.visible) {
        n = set_cur_color(cursor.cursor_color, buf, n, sizeof(buf));
        n = set_cur_pattern(cursor.pattern, buf, n, sizeof(buf));
    }
    const char *mode = s->mode == SCREEN_CONTENT ? "CONTENT MODE" : "LAYOUT MODE";
    size_t label = strlen(mode);
    // 左侧至少保留提示符和一个输入列，模式名与左侧间隔一列。
    if (row && width >= label + 4) {
        n = render_text((POS){row, width - label + 1}, mode, label, buf, n, sizeof(buf));
        width -= label + 1;
    }
    if (row && width && c->active) {
        // 提示符可缩到零列，始终为插入光标留一列。
        size_t prompt = width > 2 ? 2 : width - 1;
        size_t room = width - prompt;
        size_t start = c->cursor >= room ? c->cursor - room + 1 : 0;
        size_t count = c->length - start;
        if (count > room) count = room;
        n = render_text((POS){row, 1}, c->input_error ? "! " : ": ", prompt, buf, n, sizeof(buf));
        n = render_text((POS){row, prompt + 1}, c->text + start, count, buf, n, sizeof(buf));
        cursor.position = (POS){row, prompt + 1 + c->cursor - start};
    } else if (row && width) {
        n = render_text_clipped((POS){row, 1}, c->message, width, NULL, buf, n, sizeof(buf));
    }
    if (cursor.visible) n = mov_cur(cursor.position, buf, n, sizeof(buf));
    n = set_cur_visible(cursor.visible, buf, n, sizeof(buf));
    if (n >= 0) write(STDOUT_FILENO, buf, (size_t)n);
}


void render_cli(Screen *s) {
    render_footer(s, true);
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
