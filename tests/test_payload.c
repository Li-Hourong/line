#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

static int width = 80, height = 25;
static char output[32768];
static size_t used;
int __wrap_get_terminal_width(void) { return width; }
int __wrap_get_terminal_height(void) { return height; }
ssize_t __wrap_write(int fd, const void *bytes, size_t size) {
    assert(fd == STDOUT_FILENO && used + size < sizeof(output));
    memcpy(output + used, bytes, size);
    used += size;
    output[used] = 0;
    return size;
}

typedef struct {
    const char *text;
    int resizes, keys, destroyed;
    bool fail, outside;
    size_t rows, cols;
    unsigned char received[128];
    size_t length;
    Key last;
} Mock;

static int resize(void *data, size_t rows, size_t cols) {
    Mock *m = data;
    if (m->fail) { errno = ENOMEM; return -1; }
    m->resizes++;
    m->rows = rows;
    m->cols = cols;
    return 0;
}

static int render(const void *data, const PayloadArea *area, char *buf, int n, size_t cap) {
    const Mock *m = data;
    assert(area->rows && area->cols && m->rows == area->rows && m->cols == area->cols);
    if (cap < 5000) { errno = ENOSPC; return -1; }
    return render_text(area->origin, m->text, strlen(m->text), buf, n, cap);
}

static PayloadResult key(void *data, const KeyEvent *event) {
    Mock *m = data;
    Key k = event->key;
    m->last = k;
    assert(event->length <= sizeof(m->received) - m->length);
    if (event->length) memcpy(m->received + m->length, event->bytes, event->length);
    m->length += event->length;
    m->keys++;
    if (k == 'e') { errno = EIO; return PAYLOAD_ERROR; }
    return k == 'x' ? PAYLOAD_REDRAW : PAYLOAD_NONE;
}

static void cursor(const void *data, const PayloadArea *area, Cursor *c) {
    const Mock *m = data;
    c->visible = true;
    c->position = area->origin;
    if (m->outside) c->position.col += area->cols;
    c->pattern = 5;
}

static void destroy(void *data) {
    Mock *m = data;
    assert(++m->destroyed == 1);
}

static const PayloadOps ops = {
    .render = render, .destroy = destroy, .resize = resize, .get_cursor = cursor, .handle_key = key
};

static Mock first = {.text = "first"}, second = {.text = "second"};
static OpenResult open_mock(void *context, Viewport *v, const char *type, const char *args) {
    (void)context;
    assert(!strcmp(type, "mock") && !*args);
    Payload p = {&first, &ops};
    assert(viewport_bind_payload(v, &p) == 0 && !p.data && !p.ops);
    return OPEN_CONTENT;
}

static InputAction press(Key k, Screen *s) {
    return handle_key(&(KeyEvent){.key = k}, s);
}

static void decoded_input(Screen *s) {
    KeyDecoder decoder = {0};
    const unsigned char bytes[] = "qQ\033OQ\0\033j\033[15~\n\r\b\177\033";
    for (size_t i = 0; i < sizeof(bytes) - 1; i++) {
        KeyEvent event = key_decoder_feed(&decoder, bytes[i]);
        assert(handle_key(&event, s) == INPUT_NONE);
        if (i == 4) assert(second.last == KEY_F2);
        if (i == 5) assert(second.last == KEY_UNKNOWN);
    }
    KeyEvent esc = key_decoder_timeout(&decoder);
    assert(handle_key(&esc, s) == INPUT_NONE && second.last == KEY_ESC);
    assert(second.length == sizeof(bytes) - 1 && !memcmp(second.received, bytes, second.length));
    assert(first.length == 0 && first.keys == 3);
}

int main(void) {
    Screen s;
    screen_init(&s);
    s.cli.open = open_mock;
    assert(press(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    ViewportNode *a = s.focus;
    Viewport *v = &a->viewport;
    v->rect.style.borders = BORDER_TOP | BORDER_RIGHT;
    PayloadArea area = viewport_get_area(v);
    assert(area.origin.row == 8 && area.origin.col == 21 && area.rows == 11 && area.cols == 39);
    Payload p = {&second, &ops};
    second.fail = true;
    assert(viewport_bind_payload(v, &p) == -1 && errno == ENOMEM);
    assert(!v->payload.ops && p.data == &second && !second.destroyed);
    second.fail = false;
    for (const char *c = ":open mock"; *c; c++) press((Key)*c, &s);
    assert(press(KEY_ENTER, &s) == INPUT_REDRAW && s.mode == SCREEN_CONTENT);
    assert(first.rows == 11 && first.cols == 39 && first.resizes == 1);
    assert(viewport_bind_payload(v, &p) == -1 && errno == EBUSY && p.data == &second);
    assert(press((Key)'x', &s) == INPUT_REDRAW);
    assert(press((Key)'e', &s) == INPUT_ERROR && errno == EIO);
    assert(press(KEY_UP, &s) == INPUT_NONE && first.keys == 3);
    assert(press(KEY_CTRL('P'), &s) == INPUT_REDRAW);
    press((Key)'x', &s);
    assert(first.keys == 3);
    assert(new_viewport(&s, (RPOS){0,0}, (Size){1,1}) == 0);
    assert(viewport_bind_payload(&s.focus->viewport, &p) == 0);
    press(KEY_ENTER, &s);
    press((Key)'x', &s);
    assert(second.keys == 1 && first.keys == 3);
    decoded_input(&s);
    render_screen(&s);
    char *one = strstr(output, "first"), *two = strstr(output, "second");
    assert(one && two && one < two && strstr(output, "\033[2;2H\033[?25h"));
    screen_focus_viewport(&s, a);
    used = 0;
    render_screen(&s);
    assert(strstr(output, "\033[5 q") && strstr(output, "\033[8;21H\033[?25h"));
    assert(run_action(&s, ACT_COMMAND, 0) == INPUT_REDRAW);
    used = 0;
    render_screen(&s);
    assert(strstr(output, "\033[25;3H\033[?25h") && !strstr(output, "\033[5 q"));
    assert(press(KEY_ESC, &s) == INPUT_REDRAW);
    first.outside = true;
    Cursor c;
    viewport_get_cursor(v, &c);
    assert(!c.visible);
    first.outside = false;
    assert(viewport_relocate(v, (RPOS){0,0}) == 0 && first.resizes == 1);
    first.fail = true;
    assert(viewport_resize(v, (Size){1,1}) == -1 && v->rect.width == 40 && !v->resize_failed);
    width = 60;
    screen_resize(&s);
    assert(v->rect.width == 30 && v->resize_failed && second.cols == 58);
    viewport_get_cursor(v, &c);
    assert(!c.visible && press((Key)'x', &s) == INPUT_ERROR);
    used = 0;
    render_screen(&s);
    assert(!strstr(output, "first") && strstr(output, "second"));
    first.fail = false;
    screen_resize(&s);
    assert(!v->resize_failed && first.cols == 29);
    height = 1;
    screen_resize(&s);
    assert(first.rows == 0 && second.rows == 0);
    used = 0;
    render_screen(&s);
    assert(!strstr(output, "first") && !strstr(output, "second"));
    height = 25;
    screen_resize(&s);
    assert(first.rows == 11 && second.rows == 22);
    assert(press(KEY_CTRL('Q'), &s) == INPUT_REDRAW);
    assert(first.keys == 3 && s.focus && s.focus->viewport.payload.data == &second);
    int previous_keys = second.keys;
    assert(press(KEY_CTRL('N'), &s) == INPUT_REDRAW);
    assert(second.keys == previous_keys && !s.focus->viewport.payload.ops);
    assert(first.destroyed == 1 && !second.destroyed);
    screen_free(&s);
    screen_free(&s);
    assert(second.destroyed == 1);

    // 无可选回调，带内容的视口入链时移交唯一所有权。
    Viewport standalone;
    viewport_init(&standalone, 80, 24);
    standalone.rect.style.borders = BORDER_NONE;
    area = viewport_get_area(&standalone);
    assert(area.rows == 12 && area.cols == 40);
    Mock third = {0};
    const PayloadOps minimal = {.render = render, .destroy = destroy};
    p = (Payload){&third, &minimal};
    assert(viewport_bind_payload(&standalone, &p) == 0);
    assert(viewport_list_push_front(&s.view_list, &standalone));
    assert(!standalone.payload.ops);
    viewport_destroy_payload(&standalone);
    assert(!third.destroyed);
    viewport_get_cursor(&s.view_list.head->viewport, &c);
    assert(!c.visible);
    assert(viewport_handle_key(&s.view_list.head->viewport, &(KeyEvent){.key = KEY_UP}) == PAYLOAD_NONE);
    screen_free(&s);
    assert(third.destroyed == 1);
}
