#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "event_internal.h"
#include "config.h"
#include "ui/screen.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

enum { KEY_TIMEOUT_MS = 100 };

typedef struct {
    EventLoop *loop;
    Screen screen;
    KeyDecoder decoder;
    EventWatcher *key_timer;
    uv_signal_t signals[3];
    uv_tty_t input;
    char bytes[4096];
    bool resize, exiting;
    int status;
} App;

void refresh(Screen *screen, bool resize) {
    if (resize) screen_resize(screen);
    w_clear_screen();
    render_screen(screen);
}

static void redraw(void *data) {
    App *app = data;
    if (app->exiting) return;
    refresh(&app->screen, app->resize);
    app->resize = false;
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

static void dispatch(App *app, Key key) {
    if (app->exiting || key == KEY_NONE) return;
    InputAction action = handle_key(key, &app->screen);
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
