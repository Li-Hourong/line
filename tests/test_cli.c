#include "ui/screen.h"
#include <assert.h>
#include <string.h>

int __wrap_get_terminal_width(void) { return 80; }
int __wrap_get_terminal_height(void) { return 24; }

static Viewport *expected;
static OpenResult mock_open(Viewport *target, const char *type, const char *args) {
    assert(target == expected);
    assert(!strcmp(type, "test") && !strcmp(args, "a b"));
    return OPEN_CONTENT;
}

static void begin(Screen *s, const char *text) {
    assert(handle_key(':', s) == INPUT_REDRAW && s->cli.active);
    while (*text) assert(handle_key(*text++, s) == INPUT_REDRAW);
}

static void command(Screen *s, const char *text, const char *result) {
    begin(s, text);
    assert(handle_key(KEY_ENTER, s) == INPUT_REDRAW);
    assert(!s->cli.active && strstr(s->cli.message, result));
}

int main(void) {
    Screen s;
    screen_init(&s);
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_REDRAW && !s.cli.active);
    assert(handle_key(KEY_ENTER, &s) == INPUT_REDRAW && s.mode == SCREEN_CONTENT);
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    command(&s, "   ", "Empty");
    command(&s, "xxx", "Unknown");
    command(&s, "help", "open");
    command(&s, "open", "Usage");
    command(&s, "open test", "No focused");
    command(&s, "close", "No focused");
    command(&s, "new", "New viewport");
    ViewportNode *first = s.focus;
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    assert(!strcmp(s.cli.message, "Ctrl+N  new viewport"));
    ViewportNode *second = s.focus;
    command(&s, "open test", "unavailable");
    expected = &second->viewport;
    s.cli.open = mock_open;
    command(&s, "  open  test   a b", "Opened");
    assert(s.mode == SCREEN_CONTENT);
    assert(handle_key(':', &s) == INPUT_NONE);
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_REDRAW);
    unsigned col = second->viewport.rect.position.col;
    begin(&s, "qr");
    assert(handle_key(KEY_CTRL('N'), &s) == INPUT_NONE);
    assert(handle_key(KEY_F2, &s) == INPUT_NONE);
    handle_key(KEY_LEFT, &s);
    handle_key('X', &s);
    assert(!strcmp(s.cli.text, "qXr"));
    handle_key(KEY_HOME, &s);
    handle_key(KEY_DELETE, &s);
    handle_key(KEY_END, &s);
    handle_key(KEY_BACKSPACE, &s);
    assert(!strcmp(s.cli.text, "X"));
    handle_key(KEY_ESC, &s);
    assert(!s.cli.active && s.focus == second && s.mode == SCREEN_LAYOUT);
    begin(&s, "quit");
    assert(handle_key(KEY_CTRL('P'), &s) == INPUT_NONE && s.cli.active);
    assert(handle_key(':', &s) == INPUT_REDRAW);
    assert(second->viewport.rect.position.col == col);
    assert(handle_key(KEY_LEFT, &s) == INPUT_REDRAW);
    assert(second->viewport.rect.position.col == col - 1);
    assert(!s.cli.active && s.view_list.count == 2);
    begin(&s, "");
    for (size_t i = 1; i < sizeof(s.cli.text); i++) assert(handle_key('a', &s) == INPUT_REDRAW);
    assert(handle_key('b', &s) == INPUT_ERROR);
    handle_key(KEY_ENTER, &s);
    assert(strstr(s.cli.message, "too long"));
    command(&s, "close", "Closed");
    assert(s.focus == first);
    command(&s, "close", "Closed");
    assert(!s.focus && s.mode == SCREEN_LAYOUT);
    begin(&s, "quit");
    assert(handle_key(KEY_ENTER, &s) == INPUT_QUIT);
    screen_free(&s);
    return 0;
}
