#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "event_internal.h"
#include "config.h"
#include "ui/screen.h"
#include "vterm/terminal.h"
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

enum { KEY_TIMEOUT_MS = 100, FRAME_INTERVAL_MS = 16 };

typedef struct {
    EventLoop *loop;
    Screen screen;
    KeyDecoder decoder;
    EventWatcher *key_timer, *frame_timer;
    uint64_t next_frame;
    bool frame_pending;
    uv_signal_t signals[3];
    uv_tty_t input;
    char bytes[4096];
    bool resize, exiting;
    int status;
} App;

static OpenResult open_payload(void *context, Viewport *target,
                               const char *type, const char *args) {
    App *app = context;
    if (strcmp(type, "vterm") != 0) return OPEN_UNAVAILABLE;
    if (target->payload.ops) return OPEN_FAILED;

    Payload payload = {0};
    if (terminal_payload_create(&payload, app->loop, *args ? args : NULL) < 0)
        return OPEN_FAILED;
    if (viewport_bind_payload(target, &payload) < 0) {
        payload.ops->destroy(payload.data);
        return OPEN_FAILED;
    }
    return OPEN_CONTENT;
}

void refresh(Screen *screen, bool resize) {
    if (resize) screen_resize(screen);
    render_screen(screen);
}

static void draw_frame(void *data, int events) {
    (void)events;
    App *app = data;
    app->frame_pending = false;
    if (app->exiting) return;
    app->next_frame = uv_now(&app->loop->uv) + FRAME_INTERVAL_MS;
    refresh(&app->screen, app->resize);
    app->resize = false;
}

// 空闲后的第一帧立即输出。持续输出时只安排一个尾帧，不推迟已有期限。
static void redraw(void *data) {
    App *app = data;
    if (app->exiting || app->frame_pending) return;
    uint64_t now = uv_now(&app->loop->uv);
    if (now < app->next_frame &&
        event_timer_start(app->frame_timer, app->next_frame - now, 0) == 0)
        app->frame_pending = true;
    else
        draw_frame(app, 0);
}

static void quit(App *app, int status) {
    app->exiting = true;
    app->status = status;
    event_stop(app->loop);
}

static void on_signal(uv_signal_t *signal, int number) {
    App *app = signal->data;
    if (number == SIGWINCH) {
        app->resize = true;
        event_request_redraw(app->loop);
    } else {
        quit(app, EXIT_SUCCESS);
    }
}

static void dispatch(App *app, KeyEvent event) {
    if (app->exiting || event.key == KEY_NONE) return;
    InputAction action = handle_key(&event, &app->screen);
    if (action == INPUT_QUIT) quit(app, EXIT_SUCCESS);
    if (action == INPUT_ERROR) write(STDOUT_FILENO, "\a", 1);
    if (action == INPUT_REDRAW || action == INPUT_ERROR)
        event_request_redraw(app->loop);
}

static void key_timeout(void *data, int events) {
    (void)events;
    App *app = data;
    dispatch(app, key_decoder_timeout(&app->decoder));
}

static void input_buffer(uv_handle_t *handle, size_t suggested, uv_buf_t *buf) {
    (void)suggested;
    App *app = handle->data;
    *buf = uv_buf_init(app->bytes, sizeof(app->bytes));
}

static void on_input(uv_stream_t *stream, ssize_t count, const uv_buf_t *buf) {
    App *app = stream->data;
    if (app->exiting || count == 0) return;
    if (count < 0) {
        quit(app, count == UV_EOF ? EXIT_SUCCESS : EXIT_FAILURE);
        return;
    }
    for (ssize_t i = 0; i < count && !app->exiting; i++)
        dispatch(app, key_decoder_feed(&app->decoder, (unsigned char)buf->base[i]));

    if (app->decoder.state == KEY_INITIAL)
        event_timer_stop(app->key_timer);
    else if (event_timer_start(app->key_timer, KEY_TIMEOUT_MS, 0) < 0)
        quit(app, EXIT_FAILURE);
}

static int start_input(App *app) {
    const int numbers[] = {SIGINT, SIGTERM, SIGWINCH};
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); i++) {
        uv_signal_t *handle = &app->signals[i];
        int rc = uv_signal_init(&app->loop->uv, handle);
        if (rc < 0) return rc;
        handle->data = app;
        rc = uv_signal_start(handle, on_signal, numbers[i]);
        if (rc < 0) return rc;
    }
    app->frame_timer = event_timer(app->loop, draw_frame, app);
    if (!app->frame_timer) return -errno;
    app->key_timer = event_timer(app->loop, key_timeout, app);
    if (!app->key_timer) return -errno;
    int rc = uv_tty_init(&app->loop->uv, &app->input, STDIN_FILENO, 1);
    if (rc < 0) return rc;
    app->input.data = app;
    return uv_read_start((uv_stream_t *)&app->input, input_buffer, on_input);
}

static int set_terminal(const struct termios *mode) {
    int rc;
    do {
        rc = tcsetattr(STDIN_FILENO, TCSAFLUSH, mode);
    } while (rc < 0 && errno == EINTR);
    return rc;
}

int app_run(void) {
    App app = {.status = EXIT_FAILURE};
    struct termios original;
    if (tcgetattr(STDIN_FILENO, &original) < 0) {
        perror("line: terminal");
        return EXIT_FAILURE;
    }
    app.loop = event_loop_create(redraw, &app);
    if (!app.loop) {
        perror("line: event loop");
        return EXIT_FAILURE;
    }
    screen_init(&app.screen);
    app.screen.cli.open = open_payload;
    app.screen.cli.open_context = &app;
    int rc = start_input(&app);
    if (rc < 0) {
        fprintf(stderr, "line: input: %s\n", uv_strerror(rc));
        goto done;
    }

    // 让 Ctrl+C、Ctrl+Z、Ctrl+\ 进入按键路由，外部信号仍由 libuv 处理。
    struct termios raw = original;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG);
    raw.c_iflag &= ~(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (set_terminal(&raw) < 0) {
        perror("line: raw mode");
        goto done;
    }

    w_enter_alt_screen();
    char command[32];
    int n = set_cur_color(config.cursor_config.cursor_color, command, 0, sizeof(command));
    n = set_cur_pattern(config.cursor_config.pattern, command, n, sizeof(command));
    if (n >= 0) {
        write(STDOUT_FILENO, command, (size_t)n);
        app.status = EXIT_SUCCESS;
        event_request_redraw(app.loop);
        event_run(app.loop);
    }
    w_exit_alt_screen();
    w_reset_cursor();
    if (set_terminal(&original) < 0) {
        perror("line: restore terminal");
        app.status = EXIT_FAILURE;
    }
done:
    screen_free(&app.screen);
    event_loop_destroy(app.loop);
    return app.status;
}
