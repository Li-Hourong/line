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
    *s = (Screen){0};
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
    s->rebuild = true;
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
    free(s->frame);
    s->frame = NULL;
    s->frame_cap = s->footer_len = 0;
    s->rebuild = true;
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
    s->rebuild = true;
    viewport_list_move_front(&s->view_list, node);
    s->switch_prev = NULL;
    s->focus = node;
}

void screen_remove_viewport(Screen *s, ViewportNode *node) {
    assert(s != NULL);
    s->switch_prev = NULL;
    int was_focused = node == s->focus;
    s->rebuild = true;
    viewport_list_remove(&s->view_list, node);
    if (was_focused) s->focus = s->view_list.head;
}

// 每帧先在内存中组装。遇到 ENOSPC 只重试当前视口。
static int reserve(Screen *s, size_t needed) {
    if (needed > INT_MAX) return -1;
    if (needed <= s->frame_cap) return 0;
    size_t cap = s->frame_cap ? s->frame_cap : 4096;
    while (cap < needed) cap = cap > INT_MAX / 2 ? INT_MAX : cap * 2;
    char *next = realloc(s->frame, cap);
    if (!next) return -1;
    s->frame = next;
    s->frame_cap = cap;
    return 0;
}

static bool write_frame(const char *bytes, size_t size) {
    while (size) {
        ssize_t count = write(STDOUT_FILENO, bytes, size);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        bytes += count;
        size -= (size_t)count;
    }
    return true;
}

static int footer(Screen *s, bool focus_drawn, int offset) {
    const CLI *c = &s->cli;
    size_t width = s->workspace_width;
    unsigned row = s->terminal_height > 0 ? (unsigned)s->terminal_height : 0;
    char buf[sizeof(s->footer)];
    int n = 0;
    Cursor cursor = config.cursor_config;
    cursor.visible = row && width && c->active;
    if (!c->active && s->mode == SCREEN_CONTENT && s->focus && focus_drawn)
        viewport_get_cursor(&s->focus->viewport, &cursor);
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
    if (n < 0) return -1;
    bool changed = s->rebuild || (size_t)n != s->footer_len || memcmp(s->footer, buf, n);
    bool style = cursor.visible && (s->rebuild || !s->last_cursor.visible ||
        cursor.pattern != s->last_cursor.pattern ||
        memcmp(&cursor.cursor_color, &s->last_cursor.cursor_color, sizeof(Color)));
    if (reserve(s, (size_t)offset + n + 160) < 0) return -1;
    int end = offset;
    if (style) {
        end = set_cur_color(cursor.cursor_color, s->frame, end, s->frame_cap);
        end = set_cur_pattern(cursor.pattern, s->frame, end, s->frame_cap);
    }
    if (changed) {
        // 短提示覆盖长提示时，只清理命令行。
        if (!s->rebuild && row && s->workspace_width) {
            end = mov_cur((POS){row, 1}, s->frame, end, s->frame_cap);
            if (end < 0) return -1;
            memcpy(s->frame + end, "\033[2K", 4);
            end += 4;
        }
        if (end < 0) return -1;
        memcpy(s->frame + end, buf, n);
        end += n;
        memcpy(s->footer, buf, n);
        s->footer_len = n;
    }
    if (cursor.visible && (end || cursor.position.row != s->last_cursor.position.row ||
                           cursor.position.col != s->last_cursor.position.col))
        end = mov_cur(cursor.position, s->frame, end, s->frame_cap);
    if (end || s->last_cursor.visible != cursor.visible)
        end = set_cur_visible(cursor.visible, s->frame, end, s->frame_cap);
    s->last_cursor = cursor;
    return end;
}

static bool overlaps(const Rect *a, const Rect *b) {
    return a->position.row < b->position.row + b->height &&
           b->position.row < a->position.row + a->height &&
           a->position.col < b->position.col + b->width &&
           b->position.col < a->position.col + a->width;
}

// 完全被不透明窗口挡住时保留待绘制内容，露出时由布局重建恢复。
static bool covered(const ViewportNode *node) {
    const Rect *r = &node->viewport.rect;
    for (const ViewportNode *above = node->prev; above; above = above->prev) {
        const Rect *a = &above->viewport.rect;
        if (!a->style.fill_background ||
            (a->style.borders && (a->width < 2 || a->height < 2))) continue;
        if (a->position.row <= r->position.row && a->position.col <= r->position.col &&
            a->position.row + a->height >= r->position.row + r->height &&
            a->position.col + a->width >= r->position.col + r->width)
            return true;
    }
    return false;
}

static int append_view(Screen *s, ViewportNode *node, bool full, int n) {
    Viewport v = node->viewport; // 借用内容，焦点样式只改副本
    if (node == s->focus) v.rect.style.border_color = config.cursor_config.cursor_color;
    const Payload *p = &v.payload;
    if (full || (p->ops && !p->ops->render_damage))
        return render_viewport(&v, s->frame, n, s->frame_cap);
    if (!p->ops || v.resize_failed) return n;
    PayloadArea area = viewport_get_area(&v);
    if (!area.rows || !area.cols) return n;
    int end = p->ops->render_damage(p->data, &area, s->frame, n, s->frame_cap);
    return end > n ? reset_color(s->frame, end, s->frame_cap) : end;
}

void render_screen(Screen *s) {
    assert(s);
    for (ViewportNode *node = s->view_list.head; node; node = node->next)
        if (node->viewport.layout_dirty) s->rebuild = true;

    if (reserve(s, 4096) < 0) goto failed;
    int n = 0;
    if (s->rebuild) {
        memcpy(s->frame, "\033[2J", 4);
        n = 4;
    }
    bool focus_drawn = false, failed_view = false;
    for (ViewportNode *node = s->view_list.tail; node; node = node->prev) {
        const Rect *r = &node->viewport.rect;
        node->painted = false;
        if (!r->width || !r->height || (r->style.borders && (r->width < 2 || r->height < 2)))
            continue;
        if (!s->rebuild && covered(node)) continue;
        bool full = s->rebuild;
        // 下层更新可能覆盖上层，按堆叠顺序恢复与之相交的窗口。
        for (ViewportNode *below = node->next; below && !full; below = below->next)
            full = below->painted && overlaps(r, &below->viewport.rect);
        for (;;) {
            int end = append_view(s, node, full, n);
            if (end >= 0) {
                node->painted = end > n;
                if (node == s->focus) focus_drawn = true;
                n = end;
                break;
            }
            if (errno != ENOSPC) {
                strcpy(s->cli.message, "Viewport render failed");
                failed_view = true;
                break;
            }
            if (reserve(s, s->frame_cap + 1) < 0) goto failed;
        }
    }
    n = footer(s, focus_drawn, n);
    if (n < 0 || !write_frame(s->frame, (size_t)n)) goto failed;
    for (ViewportNode *node = s->view_list.head; node; node = node->next) {
        Viewport *v = &node->viewport;
        v->layout_dirty = false;
        if (node->painted && !v->resize_failed && v->payload.ops && v->payload.ops->presented)
            v->payload.ops->presented(v->payload.data);
    }
    s->rebuild = failed_view;
    return;
failed:
    s->rebuild = true;
}

void render_cli(Screen *s) {
    int n = footer(s, true, 0);
    if (n < 0 || !write_frame(s->frame, (size_t)n)) s->rebuild = true;
}
