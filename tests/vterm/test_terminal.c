#define _POSIX_C_SOURCE 200809L
#include "internal.h"
#include <assert.h>
#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static EventLoop *loop;
static const PayloadArea area = {{5, 9}, 8, 52};

static void draw(void *data) {
    (void)data;
    event_stop(loop);
}

static void timeout(void *data, int events) {
    (void)data;
    (void)events;
    assert(0 && "terminal timed out");
}

static Payload start(void) {
    Payload p = {0};
    char path[] = "/bin/sh";
    assert(terminal_payload_create(&p, loop, path) == 0);
    path[1] = 'X';
    assert(p.ops->resize(p.data, 0, 0) == 0);
    assert(!((Terminal *)p.data)->vt);
    assert(p.ops->resize(p.data, area.rows, area.cols) == 0);
    return p;
}

static void feed(Payload p, const char *s) {
    Terminal *t = p.data;
    t->io.output(t->io.data, s, strlen(s));
}

static void send_event(Payload p, Key k, const unsigned char *bytes, size_t length) {
    KeyEvent event = {k, bytes, length};
    assert(p.ops->handle_key(p.data, &event) == PAYLOAD_NONE);
}

static void key(Payload p, Key k) {
    unsigned char byte = k == KEY_ENTER ? '\r' : (unsigned char)k;
    send_event(p, k, &byte, 1);
}

static void command(Payload p, const char *s) {
    while (*s) key(p, (unsigned char)*s++);
    key(p, KEY_ENTER);
}

static int render(Payload p, PayloadArea a, char *out, size_t cap) {
    int n = p.ops->render(p.data, &a, out, 0, cap - 1);
    assert(n >= 0);
    out[n] = 0;
    return n;
}

static void wait_for(Payload p, const char *text) {
    char out[8192];
    while (1) {
        render(p, area, out, sizeof(out));
        if (strstr(out, text)) return;
        assert(((Terminal *)p.data)->io.watch);
        event_run(loop);
    }
}

static void screen_test(void) {
    Payload p = start();
    Terminal *t = p.data;
    char out[8192], retry[8192];
    Cursor c;
    feed(p, "\033[2J\033[H\033[38;2;11;22;33;48;2;44;55;66mA中B\033[7mR\033[0m\033[3;7H");
    p.ops->get_cursor(p.data, &area, &c);
    assert(c.visible && c.position.row == 7 && c.position.col == 15);
    int n = render(p, area, out, sizeof(out));
    assert(strstr(out, "\033[38;2;11;22;33m\033[48;2;44;55;66m\033[5;9HA中B"));
    assert(strstr(out, "\033[38;2;44;55;66m\033[48;2;11;22;33m\033[5;13HR"));
    assert(!strcmp(out + n - 4, "\033[0m") && !strstr(out, "\033[2J"));
    assert(p.ops->render(p.data, &area, retry, 0, n - 1) == -1 && errno == ENOSPC);
    assert(p.ops->render(p.data, &area, retry, 0, n) == n && !memcmp(out, retry, n));
    errno = ERANGE;
    assert(p.ops->render(p.data, &area, NULL, -7, 0) == -7 && errno == ERANGE);
    PayloadArea small = {{5, 9}, 1, 2};
    render(p, small, out, sizeof(out));
    assert(strstr(out, "\033[5;9HA \033[0m") && !strstr(out, "中"));
    p.ops->get_cursor(p.data, &small, &c);
    assert(!c.visible);
    feed(p, "\033[?25l\033[2J");
    p.ops->get_cursor(p.data, &area, &c);
    assert(!c.visible);
    render(p, area, out, sizeof(out));
    assert(!strstr(out, "中"));
    feed(p, "\033[?25h\033[2;4H\033[6n\033[?1h");
    send_event(p, KEY_UP, (const unsigned char *)"\033[A", 3);
    key(p, KEY_CTRL('C'));
    const char response[] = "\033[2;4R\033OA\003";
    assert(t->io.pending == sizeof(response) - 1);
    assert(!memcmp(t->io.queue, response, sizeof(response) - 1));
    assert(p.ops->resize(p.data, 0, 1) == 0);
    assert(render(p, area, out, sizeof(out)) == 0);
    p.ops->get_cursor(p.data, &area, &c);
    assert(!c.visible);
    assert(p.ops->resize(p.data, 1, 1) == 0);
    feed(p, "\033[H中");
    small.cols = 1;
    render(p, small, out, sizeof(out));
    assert(!strstr(out, "中"));
    p.ops->destroy(p.data);
}

static void raw_input(void) {
    Payload p = start();
    command(p, "stty raw -echo; printf 'ready%s' OK; head -c14 | od -An -tx1; exit");
    wait_for(p, "readyOK");
    unsigned char bytes[] = {0, 27, 'j', 27, '[', '1', '5', '~', 10, 8, 127, 13};
    send_event(p, KEY_UNKNOWN, bytes, 1);
    send_event(p, KEY_UNKNOWN, bytes + 1, 2);
    send_event(p, KEY_UNKNOWN, bytes + 3, 5);
    send_event(p, KEY_ENTER, bytes + 8, 1);
    send_event(p, KEY_BACKSPACE, bytes + 9, 1);
    send_event(p, KEY_BACKSPACE, bytes + 10, 1);
    feed(p, "\033[20h");
    send_event(p, KEY_ENTER, bytes + 11, 1);
    key(p, KEY_CTRL('C'));
    memset(bytes, 0xff, sizeof(bytes)); // 模拟解码器在异步写入前复用缓冲区
    wait_for(p, "00 1b 6a 1b 5b 31 35 7e 0a 08 7f 0d 0a 03");
    p.ops->destroy(p.data);
}

static void query(void) {
    Payload p = start();
    command(p, "stty raw -echo; printf '\\033[2;4H\\033[6n'; head -c6 | od -An -tx1; exit");
    Terminal *t = p.data;
    while (t->io.watch || t->io.timer) event_run(loop);
    // PTY 对端实际收到 ESC [ 2 ; 4 R。
    wait_for(p, "1b 5b 32 3b 34 52");
    p.ops->destroy(p.data);
}

static void shells(void) {
    Payload a = start(), b = start();
    Terminal *t = a.data;
    command(a, "sleep 0.2; printf 'late%s' A");
    command(b, "printf 'live%s' B");
    wait_for(b, "liveB");
    wait_for(a, "lateA");
    char out[8192];
    render(b, area, out, sizeof(out));
    assert(!strstr(out, "lateA"));
    assert(a.ops->resize(a.data, 0, 0) == 0);
    command(a, "printf 'hidden%s' A; exit");
    while (t->io.watch || t->io.timer) event_run(loop);
    assert(a.ops->resize(a.data, area.rows, area.cols) == 0);
    wait_for(a, "hiddenA");
    Cursor c;
    a.ops->get_cursor(a.data, &area, &c);
    assert(!c.visible);
    a.ops->destroy(a.data);
    assert(b.ops->resize(b.data, 7, 43) == 0);
    command(b, "stty size");
    wait_for(b, "7 43");
    command(b, "printf '汉字%s' OK");
    wait_for(b, "汉字OK");
    command(b, "sh -c 'printf running%s X; exec sleep 30'");
    wait_for(b, "runningX");
    key(b, KEY_CTRL('C'));
    command(b, "printf 'interrupted%s' OK");
    wait_for(b, "interruptedOK");
    b.ops->destroy(b.data);
}

int main(void) {
    assert(setlocale(LC_CTYPE, "C.UTF-8"));
    assert(setenv("PS1", "", 1) == 0 && unsetenv("ENV") == 0);
    loop = event_loop_create(draw, NULL);
    assert(loop);
    EventWatcher *guard = event_timer(loop, timeout, NULL);
    assert(guard && event_timer_start(guard, 6000, 0) == 0);
    Payload bad = {0};
    assert(terminal_payload_create(&bad, loop, "/missing/line-shell") == 0);
    assert(bad.ops->resize(bad.data, 5, 20) == -1 && errno == ENOENT);
    bad.ops->destroy(bad.data);
    screen_test();
    raw_input();
    query();
    shells();
    event_unwatch(guard);
    event_loop_destroy(loop);
    puts("PASS test_terminal");
}
