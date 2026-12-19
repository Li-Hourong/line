#define _POSIX_C_SOURCE 200809L
#include "event_internal.h"
#include <errno.h>
#include <stdlib.h>

struct EventWatcher {
    union { uv_poll_t poll; uv_timer_t timer; } handle;
    EventCallback callback;
    void *data;
};

static int result(int rc) {
    if (rc >= 0) return 0;
    errno = -rc; // Unix 上 libuv 系统错误为负 errno
    return -1;
}

static void redraw(uv_async_t *handle) {
    EventLoop *loop = handle->data;
    loop->draw(loop->data);
}

EventLoop *event_loop_create(RedrawCallback draw, void *data) {
    EventLoop *loop = malloc(sizeof(*loop));
    if (!loop) return NULL;
    int rc = uv_loop_init(&loop->uv);
    if (rc == 0) {
        rc = uv_async_init(&loop->uv, &loop->redraw, redraw);
        if (rc == 0) {
            loop->redraw.data = loop;
            loop->draw = draw;
            loop->data = data;
            return loop;
        }
        uv_loop_close(&loop->uv);
    }
    free(loop);
    result(rc);
    return NULL;
}

void event_request_redraw(EventLoop *loop) {
    uv_async_send(&loop->redraw);
}

void event_run(EventLoop *loop) {
    uv_run(&loop->uv, UV_RUN_DEFAULT);
}

void event_stop(EventLoop *loop) {
    uv_stop(&loop->uv);
}

static void release(uv_handle_t *handle) {
    free(handle->data);
}

void event_unwatch(EventWatcher *w) {
    if (!w) return;
    w->data = NULL;
    uv_close((uv_handle_t *)&w->handle, release);
}

static void close_remaining(uv_handle_t *handle, void *arg) {
    (void)arg;
    if (uv_is_closing(handle)) return;
    if (handle->type == UV_POLL || handle->type == UV_TIMER)
        event_unwatch(handle->data);
    else
        uv_close(handle, NULL);
}

void event_loop_destroy(EventLoop *loop) {
    uv_walk(&loop->uv, close_remaining, NULL);
    uv_run(&loop->uv, UV_RUN_DEFAULT);
    uv_loop_close(&loop->uv);
    free(loop);
}

static void ready(uv_poll_t *handle, int status, int events) {
    EventWatcher *w = handle->data;
    int flags = 0;
    if (events & UV_READABLE) flags |= EVENT_READ;
    if (events & UV_WRITABLE) flags |= EVENT_WRITE;
    if (status < 0) flags |= EVENT_ERROR;
    w->callback(w->data, flags);
}

int event_update_fd(EventWatcher *w, int events) {
    int flags = 0;
    if (events & EVENT_READ) flags |= UV_READABLE;
    if (events & EVENT_WRITE) flags |= UV_WRITABLE;
    return result(uv_poll_start(&w->handle.poll, flags, ready));
}

EventWatcher *event_watch_fd(EventLoop *loop, int fd, int events,
                             EventCallback callback, void *data) {
    EventWatcher *w = malloc(sizeof(*w));
    if (!w) return NULL;
    int rc = uv_poll_init(&loop->uv, &w->handle.poll, fd);
    if (rc < 0) {
        free(w);
        result(rc);
        return NULL;
    }
    w->handle.poll.data = w;
    w->callback = callback;
    w->data = data;
    if (event_update_fd(w, events) < 0) {
        event_unwatch(w);
        return NULL;
    }
    return w;
}

static void timeout(uv_timer_t *handle) {
    EventWatcher *w = handle->data;
    w->callback(w->data, EVENT_TIMEOUT);
}

EventWatcher *event_timer(EventLoop *loop, EventCallback callback, void *data) {
    EventWatcher *w = malloc(sizeof(*w));
    if (!w) return NULL;
    int rc = uv_timer_init(&loop->uv, &w->handle.timer);
    if (rc < 0) {
        free(w);
        result(rc);
        return NULL;
    }
    w->handle.timer.data = w;
    w->callback = callback;
    w->data = data;
    return w;
}

int event_timer_start(EventWatcher *w, uint64_t delay, uint64_t repeat) {
    return result(uv_timer_start(&w->handle.timer, timeout, delay, repeat));
}

void event_timer_stop(EventWatcher *w) {
    uv_timer_stop(&w->handle.timer);
}
