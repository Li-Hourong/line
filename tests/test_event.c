#include "core/event.h"
#include <assert.h>
#include <unistd.h>
#include <sys/socket.h>

typedef struct {
    EventLoop *loop;
    EventWatcher *io, *timer;
    int sockets[2];
    int ticks, frames;
} Fixture;

static void draw(void *data) {
    Fixture *f = data;
    assert(++f->frames == 1);
    event_stop(f->loop);
}

static void tick(void *data, int events) {
    Fixture *f = data;
    assert(events == EVENT_TIMEOUT);
    if (++f->ticks == 2) {
        event_unwatch(f->timer);
        assert(write(f->sockets[1], "x", 1) == 1);
    }
}

static void io(void *data, int events) {
    Fixture *f = data;
    if (events == EVENT_WRITE) {
        assert(event_update_fd(f->io, EVENT_READ) == 0);
        assert(event_timer_start(f->timer, 0, 1) == 0);
        return;
    }
    assert(events == EVENT_READ);
    char byte;
    assert(read(f->sockets[0], &byte, 1) == 1 && byte == 'x');
    event_unwatch(f->io);
    close(f->sockets[0]);
    event_request_redraw(f->loop);
    event_request_redraw(f->loop);
}

static void unexpected(void *data, int events) {
    (void)data;
    (void)events;
    assert(0 && "cancelled timer fired or loop timed out");
}

int main(void) {
    Fixture f = {0};
    f.loop = event_loop_create(draw, &f);
    assert(f.loop && socketpair(AF_UNIX, SOCK_STREAM, 0, f.sockets) == 0);
    f.io = event_watch_fd(f.loop, f.sockets[0], EVENT_WRITE, io, &f);
    f.timer = event_timer(f.loop, tick, &f);
    EventWatcher *guard = event_timer(f.loop, unexpected, NULL);
    assert(f.io && f.timer && guard);
    assert(event_timer_start(guard, 0, 0) == 0);
    event_timer_stop(guard);
    assert(event_timer_start(guard, 2000, 0) == 0);
    event_run(f.loop);
    assert(f.ticks == 2 && f.frames == 1);
    event_loop_destroy(f.loop);
    close(f.sockets[1]);
}
