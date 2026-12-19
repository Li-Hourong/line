#include "ui/screen.h"
#include <assert.h>
#include <string.h>

static InputAction press(Key key, Screen *s) {
    return handle_key(&(KeyEvent){.key = key}, s);
}

int __wrap_get_terminal_width(void) { return 80; }
int __wrap_get_terminal_height(void) { return 24; }

static Viewport *expected;
static OpenResult mock_open(void *context, Viewport *target, const char *type, const char *args) {
    (void)context;
    assert(target == expected);
    assert(!strcmp(type, "test") && !strcmp(args, "a b"));
    return OPEN_CONTENT;
}

static void begin(Screen *s, const char *text) {
    assert(press(':', s) == INPUT_REDRAW && s->cli.active);
    while (*text) assert(press(*text++, s) == INPUT_REDRAW);
}

static void command(Screen *s, const char *text, const char *result) {
    begin(s, text);
    assert(press(KEY_ENTER, s) == INPUT_REDRAW);
    assert(!s->cli.active && strstr(s->cli.message, result));
}

int main(void) {
    Screen s;
    screen_init(&s);
    assert(press(KEY_CTRL('P'), &s) == INPUT_REDRAW && !s.cli.active);
    assert(press(KEY_ENTER, &s) == INPUT_REDRAW && s.mode == SCREEN_CONTENT);
    assert(press(KEY_CTRL('P'), &s) == INPUT_REDRAW && s.mode == SCREEN_LAYOUT);
    command(&s, "   ", "Empty");
    command(&s, "xxx", "Unknown");
    command(&s, "help", "open");
    assert(strstr(s.cli.message, "exit") && strstr(s.cli.message, "quit"));
    command(&s, "exit now", "Unexpected arguments");
    command(&s, "quit now", "Unexpected arguments");
    begin(&s, "exit");
    assert(press(KEY_ENTER, &s) == INPUT_QUIT);
    command(&s, "open", "Usage");
    command(&s, "open test", "No focused");
    command(&s, "close", "No focused");
    command(&s, "new", "New viewport");
    ViewportNode *first = s.focus;
    assert(press(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    assert(!strcmp(s.cli.message, "Ctrl+N  new viewport"));
    ViewportNode *second = s.focus;
    command(&s, "open test", "unavailable");
    expected = &second->viewport;
    s.cli.open = mock_open;
    command(&s, "  open  test   a b", "Opened");
    assert(s.mode == SCREEN_CONTENT);
    assert(press(':', &s) == INPUT_NONE);
    assert(press(KEY_CTRL('P'), &s) == INPUT_REDRAW);
    unsigned col = second->viewport.rect.position.col;
    const KeyEvent unknown = {KEY_UNKNOWN, (const unsigned char *)"\033[99R", 5};
    assert(handle_key(&unknown, &s) == INPUT_NONE && s.focus == second);
    begin(&s, "qQ");
    assert(handle_key(&unknown, &s) == INPUT_NONE);
    assert(press(KEY_CTRL('Q'), &s) == INPUT_NONE);
    assert(s.cli.active && s.focus == second && s.view_list.count == 2);
    assert(s.cli.cursor == 2 && !strcmp(s.cli.text, "qQ"));
    assert(press(KEY_CTRL('N'), &s) == INPUT_NONE);
    assert(press(KEY_F2, &s) == INPUT_NONE);
    press(KEY_LEFT, &s);
    press('X', &s);
    assert(!strcmp(s.cli.text, "qXQ"));
    press(KEY_HOME, &s);
    press(KEY_DELETE, &s);
    press(KEY_END, &s);
    press(KEY_BACKSPACE, &s);
    assert(!strcmp(s.cli.text, "X"));
    press(KEY_ESC, &s);
    assert(!s.cli.active && s.focus == second && s.mode == SCREEN_LAYOUT);
    begin(&s, "quit");
    assert(press(KEY_CTRL('P'), &s) == INPUT_NONE && s.cli.active);
    assert(press(':', &s) == INPUT_REDRAW);
    assert(second->viewport.rect.position.col == col);
    assert(press(KEY_LEFT, &s) == INPUT_REDRAW);
    assert(second->viewport.rect.position.col == col - 1);
    assert(!s.cli.active && s.view_list.count == 2);
    begin(&s, "");
    for (size_t i = 1; i < sizeof(s.cli.text); i++) assert(press('a', &s) == INPUT_REDRAW);
    assert(press('b', &s) == INPUT_ERROR);
    press(KEY_ENTER, &s);
    assert(strstr(s.cli.message, "too long"));
    command(&s, "close", "Closed");
    assert(s.focus == first);
    command(&s, "close", "Closed");
    assert(!s.focus && s.mode == SCREEN_LAYOUT);
    begin(&s, "quit");
    assert(press(KEY_ENTER, &s) == INPUT_QUIT);
    screen_free(&s);
    return 0;
}
