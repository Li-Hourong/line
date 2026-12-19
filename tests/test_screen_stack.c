#include "ui/screen.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

static int width = 100, height = 42;
static const int *expected;
static const char *mode;
static int count, writes, large_frame;
int __wrap_get_terminal_width(void) { return width; }
int __wrap_get_terminal_height(void) { return height; }

ssize_t __wrap_write(int fd, const void *bytes, size_t length) {
    (void)fd;
    // 同一帧合并提交，按底层到顶层的顺序检查窗口，再检查底栏。
    const char *at = bytes, *end = at + length;
    assert(length > 4 && !memcmp(at, "\033[2J", 4));
    for (int i = 0; i < count; i++) {
        char prefix[64];
        int n = snprintf(prefix, sizeof(prefix), "\033[48;2;%d;0;0m", expected[i]);
        while (end - at >= n && memcmp(at, prefix, n)) at++;
        assert(end - at >= n);
        at += n;
    }
    char footer[64];
    int n = snprintf(footer, sizeof(footer), "\033[%d;%zuH%s\033[?25l",
                     height, width - strlen(mode) + 1, mode);
    assert(end - at >= n && !memcmp(end - n, footer, n));
    if (large_frame) assert(length > 4096);
    writes++;
    return (ssize_t)length;
}

static void frame(Screen *s, const int *values, int length) {
    mode = s->mode == SCREEN_CONTENT ? "CONTENT MODE" : "LAYOUT MODE";
    expected = values; count = length; writes = 0;
    render_screen(s);
    assert(writes == 1);
    render_screen(s);
    assert(writes == 1);
}

int main(void) {
    Screen s;
    screen_init(&s);
    ViewportNode *nodes[3];
    for (int i = 0; i < 3; i++) {
        assert(new_viewport(&s, (RPOS){0.25f, 0.25f}, (Size){0.5f, 0.5f}) == 0);
        nodes[i] = s.focus;
        nodes[i]->viewport.rect.style.background_color = (Color){i + 1, 0, 0};
    }
    frame(&s, (int[]){1, 2, 3}, 3);
    screen_focus_viewport(&s, nodes[0]);
    frame(&s, (int[]){2, 3, 1}, 3);
    screen_remove_viewport(&s, nodes[2]);
    frame(&s, (int[]){2, 1}, 2);

    width = 220; height = 82; large_frame = 1;
    screen_resize(&s);
    for (ViewportNode *node = s.view_list.head; node; node = node->next) {
        assert(viewport_relocate(&node->viewport, (RPOS){0, 0}) == 0);
        assert(viewport_resize(&node->viewport, (Size){1, 1}) == 0);
    }
    frame(&s, (int[]){2, 1}, 2);
    screen_free(&s);
    large_frame = 0;
    frame(&s, NULL, 0);
    screen_free(&s);
    return 0;
}
