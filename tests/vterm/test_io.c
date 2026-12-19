#define _POSIX_C_SOURCE 200809L
#include "io.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

enum { BULK = 256 * 1024 };
typedef struct {
    TerminalIO io;
    char buf[1024];
    size_t used;
} Stream;

typedef struct {
    EventLoop *loop;
    Stream a, b;
    int frames;
} Fixture;

static void capture(void *data, const char *bytes, size_t len) {
    Stream *s = data;
    assert(len < sizeof(s->buf) - s->used);
    memcpy(s->buf + s->used, bytes, len);
    s->used += len;
    s->buf[s->used] = 0;
}

static void send_text(Stream *s, const char *text) {
    assert(terminal_io_send(&s->io, text, strlen(text)) == 0);
}

static void draw(void *data) {
    Fixture *f = data;
    f->frames++;
    event_stop(f->loop);
}

static void expired(void *data, int events) {
    (void)data;
    (void)events;
    assert(0 && "terminal events timed out");
}

static void start(Fixture *f, Stream *s) {
    *s = (Stream){0};
    assert(terminal_io_start(&s->io, f->loop, "/bin/sh", 24, 80, capture, s) == 0);
}

static void wait_for(Fixture *f, Stream *s, const char *text) {
    while (!strstr(s->buf, text)) {
        assert(s->io.watch);
        event_run(f->loop);
    }
}

static void wait_exit(Fixture *f, Stream *s) {
    pid_t pid = s->io.session.pid;
    while (s->io.watch || s->io.timer) event_run(f->loop);
    assert(!s->io.error && !s->io.session.pid && s->io.session.master == -1);
    if (pid) assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
    assert(terminal_io_send(&s->io, "x", 1) == -1 && errno == EPIPE);
    terminal_io_close(&s->io);
}

static void two_shells(Fixture *f) {
    Stream *a = &f->a, *b = &f->b;
    start(f, a);
    start(f, b);
    send_text(a, "sleep 0.15; printf 'late%s\\n' A; exit\r");
    send_text(b, "printf 'live%s\\n' B\r");
    wait_for(f, b, "liveB");
    // 不再发送输入，仅通过事件循环等待延迟输出。
    wait_exit(f, a);
    assert(strstr(a->buf, "lateA") && !strstr(a->buf, "liveB"));
    assert(!strstr(b->buf, "lateA"));
    send_text(b, "printf 'still%s\\n' B\r");
    wait_for(f, b, "stillB");
    pid_t pid = b->io.session.pid;
    send_text(b, "ignored\r");
    terminal_io_close(&b->io);
    assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
}

typedef struct {
    size_t received;
    int sent;
    Stream *stream;
} Transfer;

static void verify(void *data, const char *bytes, size_t len) {
    Transfer *t = data;
    Stream *s = t->stream;
    if (!t->sent) {
        capture(s, bytes, len);
        if (!strstr(s->buf, "GO!")) return;
        t->sent = 1;
        char chunk[4096];
        for (size_t i = 0; i < BULK / sizeof(chunk); i++) {
            memset(chunk, (int)i, sizeof(chunk));
            assert(terminal_io_send(&s->io, chunk, sizeof(chunk)) == 0);
        }
        assert(s->io.pending == BULK);
        return;
    }
    for (size_t i = 0; i < len; i++, t->received++)
        assert((unsigned char)bytes[i] == t->received / 4096);
}

static void count_bytes(void *data, const char *bytes, size_t len) {
    (void)bytes;
    Stream *s = data;
    s->used += len;
}

static void busy_shell(Fixture *f) {
    Stream *a = &f->a, *b = &f->b;
    *a = (Stream){0};
    assert(terminal_io_start(&a->io, f->loop, "/bin/sh", 24, 80, count_bytes, a) == 0);
    start(f, b);
    send_text(a, "exec yes busy\r");
    while (a->used < BULK) event_run(f->loop);
    send_text(b, "printf 'res%s\\n' ponsive\r");
    wait_for(f, b, "responsive");
    assert(a->io.watch && a->io.session.pid);
    terminal_io_close(&a->io);
    size_t before = a->used;
    send_text(b, "printf 'sur%s\\n' vived; exit\r");
    wait_exit(f, b);
    assert(strstr(b->buf, "survived") && a->used == before);
}

static void bulk(Fixture *f) {
    Stream *s = &f->a;
    Transfer t = {.stream = s};
    assert(terminal_io_start(&s->io, f->loop, "/bin/sh", 24, 80, verify, &t) == 0);
    send_text(s, "stty raw -echo; printf 'GO%s' '!'; sleep 0.05; exec head -c 262144\r");
    wait_exit(f, s);
    assert(t.received == BULK && !s->io.pending);
}

int main(void) {
    assert(setenv("PS1", "", 1) == 0 && unsetenv("ENV") == 0);
    Fixture f = {0};
    f.loop = event_loop_create(draw, &f);
    assert(f.loop);
    EventWatcher *guard = event_timer(f.loop, expired, NULL);
    assert(guard && event_timer_start(guard, 8000, 0) == 0);
    assert(terminal_io_start(&f.a.io, f.loop, "/missing/line-shell", 24, 80,
                             capture, &f.a) == -1 && errno == ENOENT);
    terminal_io_close(&f.a.io);
    two_shells(&f);
    bulk(&f);
    busy_shell(&f);
    assert(f.frames > 1);
    event_unwatch(guard);
    event_loop_destroy(f.loop);
    puts("PASS test_io");
}
