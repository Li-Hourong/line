#define _POSIX_C_SOURCE 200809L
#include "ui/input.h"
#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

static int width = 100, height = 42;
int __wrap_get_terminal_width(void) { return width; }
int __wrap_get_terminal_height(void) { return height; }

static void keys(void) {
    const char bytes[] = "\016\021\003\t\033[Z\033OQ\033[12~"
        "\033[A\033[B\033[C\033[D\033[1;2A\033[1;2B\033[1;2C\033[1;2D"
        "\033OD\r\177\033[3~\033[1~\033[4~\033[1;5A\023qR";
    const Key expected[] = {KEY_NEW_VIEWPORT, KEY_QUIT, KEY_QUIT, KEY_TAB, KEY_SHIFT_TAB,
        KEY_TOGGLE_MODE, KEY_TOGGLE_MODE, KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT,
        KEY_SHIFT_UP, KEY_SHIFT_DOWN, KEY_SHIFT_RIGHT, KEY_SHIFT_LEFT,
        KEY_LEFT, KEY_ENTER, KEY_BACKSPACE, KEY_DELETE, KEY_HOME, KEY_END, KEY_NONE,
        KEY_SAVE, (Key)'q', (Key)'R'};
    int fds[2];
    assert(pipe(fds) == 0);
    assert(write(fds[1], bytes, sizeof(bytes) - 1) == (ssize_t)sizeof(bytes) - 1);
    close(fds[1]);
    assert(dup2(fds[0], STDIN_FILENO) == STDIN_FILENO);
    close(fds[0]);
    for (size_t i = 0; i < sizeof(expected) / sizeof(*expected); i++) assert(get_key() == expected[i]);
    assert(get_key() == KEY_NONE);
}

static void geometry(Viewport *v, unsigned int row, unsigned int col, size_t w, size_t h) {
    assert(v->rect.position.row == row && v->rect.position.col == col);
    assert(v->rect.width == w && v->rect.height == h);
}

static void input(void) {
    Screen s;
    screen_init(&s);
    assert(!s.focus && s.mode == SCREEN_LAYOUT && s.view_list.count == 0);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_TAB, &s) == INPUT_NONE);
    assert(handle_key(KEY_TOGGLE_MODE, &s) == INPUT_NONE);
    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_REDRAW);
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
    width = 99; height = 41;
    screen_resize(&s);
    assert(v->position.row == position.row && v->position.col == position.col);
    assert(v->size.height == size.height && v->size.width == size.width);
    width = 100; height = 42;
    screen_resize(&s); geometry(v, 37, 91, 10, 4);

    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_REDRAW); ViewportNode *b = s.focus;
    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_REDRAW); ViewportNode *c = s.focus;
    assert(a->id < b->id && b->id < c->id);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == c);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == b);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_SHIFT_TAB, &s) == INPUT_REDRAW && s.focus == c);
    screen_remove_viewport(&s, b);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == a);
    assert(handle_key(KEY_TAB, &s) == INPUT_REDRAW && s.focus == c);

    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW && s.mode == SCREEN_CONTENT);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_TAB, &s) == INPUT_NONE && s.focus == c);
    assert(handle_key((Key)'q', &s) == INPUT_NONE);
    assert(handle_key((Key)'R', &s) == INPUT_NONE && s.view_list.count == 2);
    assert(handle_key(KEY_QUIT, &s) == INPUT_QUIT);
    assert(handle_key(KEY_TOGGLE_MODE, &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW);
    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    assert(handle_key((Key)'R', &s) == INPUT_REDRAW);
    assert(!s.focus && !s.view_list.count && s.mode == SCREEN_LAYOUT);
    assert(handle_key((Key)'q', &s) == INPUT_QUIT);
    width = 9; height = 5;
    screen_resize(&s);
    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_NONE);
    width = 10; height = 6;
    screen_resize(&s);
    assert(handle_key(KEY_NEW_VIEWPORT, &s) == INPUT_REDRAW);
    geometry(&s.focus->viewport, 1, 1, 10, 4);
    assert(handle_key(KEY_UP, &s) == INPUT_NONE);
    assert(handle_key(KEY_SHIFT_LEFT, &s) == INPUT_NONE);
    screen_free(&s);
}

int main(void) { keys(); input(); return 0; }
