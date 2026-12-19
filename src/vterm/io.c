#include "io.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { IO_BUDGET = 65536, READ_CHUNK = 4096, REAP_MS = 50 };

static void stop_io(TerminalIO *io) {
    event_unwatch(io->watch);
    io->watch = NULL;
    free(io->queue);
    io->queue = NULL;
    io->offset = io->pending = io->capacity = 0;
}

void terminal_io_close(TerminalIO *io) {
    stop_io(io);
    event_unwatch(io->timer);
    io->timer = NULL;
    session_close(&io->session);
}

// EOF 和子进程退出可能以任意顺序到达，分别释放监听器。
static void hangup(TerminalIO *io, int error) {
    stop_io(io);
    close(io->session.master);
    io->session.master = -1;
    io->error = error;
    event_request_redraw(io->loop);
}

static void check_exit(void *data, int events) {
    (void)events;
    TerminalIO *io = data;
    int result = session_reap(&io->session);
    if (result == 0) return;
    if (result < 0) io->error = errno;
    event_unwatch(io->timer);
    io->timer = NULL;
    event_request_redraw(io->loop);
}

int terminal_io_send(TerminalIO *io, const char *bytes, size_t len) {
    if (!len) return 0;
    if (!io->watch || !io->session.pid) {
        errno = EPIPE;
        return -1;
    }
    if (len > SIZE_MAX - io->pending) {
        errno = EOVERFLOW;
        return -1;
    }
    size_t needed = io->pending + len;
    if (needed > io->capacity) {
        size_t cap = io->capacity ? io->capacity : 256;
        while (cap < needed && cap <= SIZE_MAX / 2) cap *= 2;
        if (cap < needed) cap = needed;
        char *queue = realloc(io->queue, cap);
        if (!queue) return -1;
        io->queue = queue;
        io->capacity = cap;
    }
    if (io->offset > io->capacity - needed) {
        memmove(io->queue, io->queue + io->offset, io->pending);
        io->offset = 0;
    }
    if (!io->pending && event_update_fd(io->watch, EVENT_READ | EVENT_WRITE) < 0)
        return -1;
    memcpy(io->queue + io->offset + io->pending, bytes, len);
    io->pending = needed;
    return 0;
}

static void flush_queue(TerminalIO *io) {
    size_t count = io->pending < IO_BUDGET ? io->pending : IO_BUDGET;
    ssize_t n = session_write(&io->session, io->queue + io->offset, count);
    if (n < 0 && errno == EAGAIN) return;
    if (n <= 0) {
        // 对端可能刚刚退出，保留读监听以接收尾部数据。
        io->error = n < 0 ? errno : EIO;
        io->pending = 0;
    } else {
        io->offset += n;
        io->pending -= n;
    }
    if (!io->pending) {
        io->offset = 0;
        if (event_update_fd(io->watch, EVENT_READ) < 0) hangup(io, errno);
    }
}

static void ready(void *data, int events) {
    TerminalIO *io = data;
    if (events & (EVENT_READ | EVENT_ERROR)) {
        char buf[READ_CHUNK];
        size_t total = 0;
        while (total < IO_BUDGET) {
            size_t left = IO_BUDGET - total;
            ssize_t n = session_read(&io->session, buf, left < sizeof(buf) ? left : sizeof(buf));
            if (n < 0 && errno == EAGAIN) {
                if (events & EVENT_ERROR) hangup(io, EIO);
                break;
            }
            if (n <= 0) {
                hangup(io, n < 0 ? errno : io->error);
                return;
            }
            io->output(io->data, buf, (size_t)n);
            total += n;
        }
        if (total) event_request_redraw(io->loop);
        // poll 出错时底层可能已停止监听，预算耗尽后重新注册以继续排空。
        if ((events & EVENT_ERROR) && io->watch &&
            event_update_fd(io->watch, EVENT_READ | (io->pending ? EVENT_WRITE : 0)) < 0)
            hangup(io, errno);
    }
    if ((events & EVENT_WRITE) && io->pending) flush_queue(io);
}

int terminal_io_start(TerminalIO *io, EventLoop *loop, const char *shell,
                      size_t rows, size_t cols, TerminalOutput output, void *data) {
    *io = (TerminalIO){.loop = loop, .output = output, .data = data};
    if (session_start(&io->session, shell, rows, cols) < 0) return -1;
    io->watch = event_watch_fd(loop, io->session.master, EVENT_READ, ready, io);
    if (io->watch) io->timer = event_timer(loop, check_exit, io);
    if (io->timer && event_timer_start(io->timer, REAP_MS, REAP_MS) == 0) return 0;
    int saved = errno;
    terminal_io_close(io);
    errno = saved;
    return -1;
}
