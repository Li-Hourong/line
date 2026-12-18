#define _POSIX_C_SOURCE 200809L
#include "ui/input.h"
#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

static int width = 100, height = 41;
int __wrap_get_terminal_width(void) { return width; }
int __wrap_get_terminal_height(void) { return height; }

static void geometry(Viewport *v, unsigned int row, unsigned int col, size_t w, size_t h) {
    assert(v->rect.position.row == row && v->rect.position.col == col);
    assert(v->rect.width == w && v->rect.height == h);
}

static void input(void) {
    Screen s;
    screen_init(&s);
    assert(!s.focus && s.mode == SCREEN_CONTENT && s.view_list.count == 0);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_TAB, &s) == INPUT_NONE);
    assert(handle_key(KEY_F2, &s) == INPUT_NONE);
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    ViewportNode *a = s.focus;
    Viewport *v = &a->viewport;
    geometry(v, 11, 26, 50, 20);
    assert(handle_key(KEY_UP, &s) == INPUT_REDRAW); geometry(v, 10, 26, 50, 21);
    assert(handle_key(KEY_DOWN, &s) == INPUT_REDRAW); geometry(v, 11, 26, 50, 20);
    assert(handle_key(KEY_SHIFT_UP, &s) == INPUT_REDRAW); geometry(v, 11, 26, 50, 19);
    assert(handle_key(KEY_SHIFT_DOWN, &s) == INPUT_REDRAW); geometry(v, 11, 26, 50, 20);
    assert(handle_key(KEY_LEFT, &s) == INPUT_REDRAW); geometry(v, 11, 25, 51, 20);
    assert(handle_key(KEY_RIGHT, &s) == INPUT_REDRAW); geometry(v, 11, 26, 50, 20);
    assert(handle_key(KEY_SHIFT_LEFT, &s) == INPUT_REDRAW); geometry(v, 11, 26, 49, 20);
    assert(handle_key(KEY_SHIFT_RIGHT, &s) == INPUT_REDRAW); geometry(v, 11, 26, 50, 20);
    for (int i = 0; i < 100; i++) handle_key(KEY_UP, &s);
    for (int i = 0; i < 100; i++) handle_key(KEY_LEFT, &s);
    geometry(v, 1, 1, 75, 30);
    for (int i = 0; i < 100; i++) handle_key(KEY_SHIFT_DOWN, &s);
    for (int i = 0; i < 100; i++) handle_key(KEY_SHIFT_RIGHT, &s);
    geometry(v, 1, 1, 100, 40);
    assert(v->rect.position.row + v->rect.height - 1 == (size_t)height - 1);
    assert(handle_key(KEY_SHIFT_DOWN, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_RIGHT, &s) == INPUT_NONE);
    for (int i = 0; i < 100; i++) handle_key(KEY_DOWN, &s);
    for (int i = 0; i < 100; i++) handle_key(KEY_RIGHT, &s);
    geometry(v, 37, 91, 10, 4);
    assert(handle_key(KEY_DOWN, &s) == INPUT_NONE);
    assert(handle_key(KEY_RIGHT, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_LEFT, &s) == INPUT_NONE);

    RPOS position = v->position; Size size = v->size;
    width = 99; height = 40;
    screen_resize(&s);
    assert(v->position.row == position.row && v->position.col == position.col);
    assert(v->size.height == size.height && v->size.width == size.width);
    width = 100; height = 41;
    screen_resize(&s); geometry(v, 37, 91, 10, 4);

    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW); ViewportNode *b = s.focus;
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW); ViewportNode *c = s.focus;
    assert(a->id < b->id && b->id < c->id);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == c);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == c);
    screen_focus_viewport(&s, a);
    screen_focus_viewport(&s, c);
    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(s.mode == SCREEN_CONTENT && s.view_list.head == a);
    s.switch_until_ms = 0; // 模拟超时，重新从最近访问的视口开始。
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == c);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(handle_key(KEY_TAB, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_REDRAW);
    assert(handle_key(':', &s) == INPUT_REDRAW);
    assert(handle_key('x', &s) == INPUT_REDRAW);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(s.cli.active && s.cli.cursor == 1 && !strcmp(s.cli.text, "x"));
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == c);
    assert(handle_key(KEY_ESC, &s) == INPUT_REDRAW);
    screen_remove_viewport(&s, b);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == c);

    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW && s.mode == SCREEN_CONTENT);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_TAB, &s) == INPUT_NONE && s.focus == c);
    assert(handle_key((Key)'q', &s) == INPUT_NONE);
    assert(handle_key((Key)'R', &s) == INPUT_NONE && s.view_list.count == 2);
    assert(handle_key(KEY_CTRL('Q'), &s) == INPUT_QUIT);
    assert(handle_key(KEY_F2, &s) == INPUT_NONE);
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    assert(handle_key(KEY_UP, &s) == INPUT_REDRAW);
    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW);
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    assert(handle_key((Key)'R', &s) == INPUT_REDRAW);
    assert(!s.focus && !s.view_list.count && s.mode == SCREEN_LAYOUT);
    assert(handle_key((Key)'q', &s) == INPUT_QUIT);
    width = 10; height = 4;
    screen_resize(&s);
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_NONE);
    width = 10; height = 5;
    screen_resize(&s);
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    geometry(&s.focus->viewport, 1, 1, 10, 4);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_LEFT, &s) == INPUT_NONE);
    screen_free(&s);
}

static void transformations(void) {
    width = 101;
    height = 44;
    Screen s;
    screen_init(&s);
    handle_key(KEY_CTRL('P'), &s);
    assert(handle_key(KEY_CTRL('F'), &s) == INPUT_NONE);
    handle_key(KEY_CTRL('N'), &s);
    Viewport *v = &s.focus->viewport;
    geometry(v, 11, 26, 50, 22);
    handle_key(KEY_CTRL_UP, &s);    geometry(v, 10, 26, 50, 22);
    handle_key(KEY_CTRL_LEFT, &s);  geometry(v, 10, 25, 50, 22);
    handle_key(KEY_CTRL_DOWN, &s);  geometry(v, 11, 25, 50, 22);
    handle_key(KEY_CTRL_RIGHT, &s); geometry(v, 11, 26, 50, 22);
    for (int i = 0; i < 101; i++) {
        handle_key(KEY_CTRL_RIGHT, &s);
        handle_key(KEY_CTRL_DOWN, &s);
    }
    geometry(v, 22, 52, 50, 22);
    for (int i = 0; i < 101; i++) {
        handle_key(KEY_CTRL_LEFT, &s);
        handle_key(KEY_CTRL_UP, &s);
    }
    geometry(v, 1, 1, 50, 22);
    handle_key(KEY_CTRL('N'), &s);
    Viewport *other = &s.focus->viewport;
    handle_key(KEY_CTRL('W'), &s); geometry(other, 1, 26, 50, 32);
    handle_key(KEY_CTRL('A'), &s); geometry(other, 1, 1, 75, 32);
    handle_key(KEY_CTRL('S'), &s); geometry(other, 1, 1, 75, 43);
    handle_key(KEY_CTRL('D'), &s); geometry(other, 1, 1, 101, 43);
    handle_key(KEY_SHIFT_TAB, &s);
    assert(&s.focus->viewport == v);
    handle_key(KEY_CTRL('F'), &s); geometry(v, 1, 1, 101, 43);
    width = 80;
    height = 24;
    screen_resize(&s);
    geometry(v, 1, 1, 80, 23);
    screen_free(&s);
}

int main(void) { input(); transformations(); return 0; }
