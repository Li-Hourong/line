#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <string.h>
#include <sys/types.h>

static int terminal_width = 100, terminal_height = 41;
static int cleared, rendered;
int __wrap_get_terminal_width(void) { return terminal_width; }
int __wrap_get_terminal_height(void) { return terminal_height; }

ssize_t __wrap_write(int fd, const void *bytes, size_t length) {
    (void)fd;
    assert(length == 4 && memcmp(bytes, "\033[2J", 4) == 0);
    cleared++;
    return (ssize_t)length;
}

static void synchronized(Screen *s) {
    assert(s->workspace_width == (terminal_width > 0 ? (size_t)terminal_width : 0));
    assert(s->workspace_height == (terminal_height > 1 ? (size_t)(terminal_height - 1) : 0));
    for (ViewportNode *node = s->view_list.head; node; node = node->next) {
        Viewport *v = &node->viewport;
        assert(v->base_width == s->workspace_width && v->base_height == s->workspace_height);
        if (v->rect.width) assert(v->rect.position.col - 1 + v->rect.width <= s->workspace_width);
        if (v->rect.height) assert(v->rect.position.row - 1 + v->rect.height <= s->workspace_height);
    }
}

// 隔离尚在迁移的绘制实现，验证真正的 refresh() 在重绘前完成尺寸同步。
void __wrap_render_screen(Screen *s) {
    assert(cleared == rendered + 1);
    synchronized(s);
    rendered++;
}
void refresh(Screen *s, bool resize);

int main(void) {
    Screen s;
    screen_init(&s);
    assert(!s.view_list.head && !s.view_list.tail && s.view_list.count == 0 && !s.focus);
    synchronized(&s);
    ViewportNode *nodes[3];
    for (int i = 0; i < 3; i++) {
        assert(new_viewport(&s, (RPOS){0.25f, 0.25f}, (Size){0.5f, 0.5f}) == 0);
        nodes[i] = s.focus;
        assert(s.view_list.head == nodes[i]);
    }
    assert(viewport_relocate(&nodes[0]->viewport, (RPOS){0, 0}) == 0);
    assert(viewport_resize(&nodes[0]->viewport, (Size){1, 0.5f}) == 0);
    assert(viewport_relocate(&nodes[1]->viewport, (RPOS){0, 0.5f}) == 0);
    assert(viewport_resize(&nodes[1]->viewport, (Size){1, 0.5f}) == 0);
    nodes[2]->viewport.rect.style.border_color = (Color){1, 2, 3};

    // 同时应用位置和大小：靠近边缘的小窗口不能受到默认半屏大小的限制。
    assert(new_viewport(&s, (RPOS){0.9f, 0.9f}, (Size){0.1f, 0.1f}) == 0);
    ViewportNode *edge = s.focus;
    assert(edge->viewport.rect.position.row == 37 && edge->viewport.rect.position.col == 91);
    assert(edge->viewport.rect.width == 10 && edge->viewport.rect.height == 4);
    assert(new_viewport(&s, (RPOS){0.9f, 0.9f}, (Size){0.2f, 0.2f}) == -1 && errno == EINVAL);
    assert(new_viewport(&s, (RPOS){NAN, 0}, (Size){0.1f, 0.1f}) == -1 && errno == EINVAL);
    assert(s.focus == edge && s.view_list.head == edge && s.view_list.count == 4);
    screen_remove_viewport(&s, edge);
    assert(s.focus == nodes[2]);

    const int sizes[][2] = {{99, 41}, {80, 24}, {1, 2}, {0, 1}, {99, 0}, {100, 41}};
    for (int repeat = 0; repeat < 20; repeat++) {
        for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); i++) {
            terminal_width = sizes[i][0]; terminal_height = sizes[i][1];
            refresh(&s, true);
            synchronized(&s);
            assert(s.focus == nodes[2]);
            assert(nodes[0]->viewport.position.col == 0 && nodes[0]->viewport.size.width == 0.5f);
            assert(nodes[1]->viewport.position.col == 0.5f && nodes[1]->viewport.size.width == 0.5f);
            assert(nodes[0]->viewport.rect.width + nodes[1]->viewport.rect.width == s.workspace_width);
            assert(nodes[2]->viewport.rect.style.border_color.b == 3);
        }
    }
    assert(rendered == 120 && cleared == rendered);
    assert(nodes[2]->viewport.rect.position.row == 11 && nodes[2]->viewport.rect.position.col == 26);
    assert(nodes[2]->viewport.rect.width == 50 && nodes[2]->viewport.rect.height == 20);

    // 无效布局在修改入口拒绝，screen_resize 只处理已经合法的布局。
    terminal_width = 80; terminal_height = 24;
    assert(viewport_set_layout(&nodes[0]->viewport, (RPOS){0, 0}, (Size){1, NAN}) == -1 && errno == EINVAL);
    assert(s.workspace_width == 100 && s.workspace_height == 40);
    for (int i = 0; i < 3; i++)
        assert(nodes[i]->viewport.base_width == 100 && nodes[i]->viewport.base_height == 40);
    screen_resize(&s);
    synchronized(&s);
    screen_focus_viewport(&s, nodes[0]);
    assert(s.focus == nodes[0] && s.view_list.head == nodes[0] && s.view_list.tail == nodes[1]);
    screen_remove_viewport(&s, nodes[2]);
    assert(s.focus == nodes[0]);
    screen_remove_viewport(&s, nodes[0]);
    assert(s.focus == nodes[1]);
    screen_remove_viewport(&s, nodes[1]);
    assert(!s.focus && !s.view_list.head && !s.view_list.tail);
    for (int i = 0; i < 32; i++)
        assert(new_viewport(&s, (RPOS){0.25f, 0.25f}, (Size){0.5f, 0.5f}) == 0);
    assert(s.view_list.count == 32);
    screen_resize(&s);
    synchronized(&s);
    screen_free(&s);
    screen_free(&s);
    assert(!s.focus && s.view_list.count == 0 && !s.view_list.head && !s.view_list.tail);
    Screen empty = {0};
    screen_resize(&empty);
    synchronized(&empty);
    Screen collapsed = {0};
    assert(new_viewport(&collapsed, (RPOS){0, 0}, (Size){1, 1}) == 0);
    assert(collapsed.focus->viewport.rect.width == 0 && collapsed.focus->viewport.rect.height == 0);
    screen_free(&collapsed);
    return 0;
}
