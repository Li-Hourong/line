#define _POSIX_C_SOURCE 200809L
#include "internal.h"
#include "config.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int property(VTermProp prop, VTermValue *value, void *data) {
    Terminal *t = data;
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE: t->visible = value->boolean; break;
    case VTERM_PROP_CURSORBLINK: t->blink = value->boolean; break;
    case VTERM_PROP_CURSORSHAPE: t->shape = value->number; break;
    default: break;
    }
    return 1;
}

static int damage(VTermRect rect, void *data) {
    Terminal *t = data;
    if (!t->dirty_end || rect.start_row < t->dirty_start) t->dirty_start = rect.start_row;
    if (rect.end_row > t->dirty_end) t->dirty_end = rect.end_row;
    return 1;
}

static void presented(void *data) {
    Terminal *t = data;
    t->dirty_start = t->dirty_end = 0;
}

static const VTermScreenCallbacks callbacks = {.settermprop = property, .damage = damage};

// libvterm 的查询应答与特殊键编码共用同一个 PTY 写队列。
static void reply(const char *bytes, size_t len, void *data) {
    Terminal *t = data;
    if (terminal_io_send(&t->io, bytes, len) < 0) {
        t->send_error = errno;
        t->io.error = errno;
    }
}

static void receive(void *data, const char *bytes, size_t len) {
    Terminal *t = data;
    vterm_input_write(t->vt, bytes, len);
    vterm_screen_flush_damage(t->screen);
}

static int resize_terminal(void *data, size_t rows, size_t cols) {
    Terminal *t = data;
    if (!rows || !cols) {
        t->paused = true;
        return 0;
    }
    if (rows > USHRT_MAX || cols > USHRT_MAX || rows > INT_MAX / cols) {
        errno = EINVAL;
        return -1;
    }
    // libvterm 0.3.3 写入双宽字符时需要续格。单列 PTY 仍上报真实宽度，
    // 解析器保留一列额外空间，渲染和光标查询按正文裁剪。
    int grid_cols = cols == 1 ? 2 : (int)cols;
    if (!t->vt) {
        if (terminal_io_start(&t->io, t->loop, t->shell, rows, cols, receive, t) < 0)
            return -1;
        t->vt = vterm_new((int)rows, grid_cols);
        if (!t->vt) {
            terminal_io_close(&t->io);
            errno = ENOMEM;
            return -1;
        }
        vterm_set_utf8(t->vt, 1);
        t->state = vterm_obtain_state(t->vt);
        t->screen = vterm_obtain_screen(t->vt);
        vterm_screen_set_callbacks(t->screen, &callbacks, t);
        vterm_screen_set_damage_merge(t->screen, VTERM_DAMAGE_ROW);
        vterm_screen_enable_altscreen(t->screen, 1);
        vterm_screen_reset(t->screen, 1);
        vterm_output_set_callback(t->vt, reply, t);
    } else {
        // PTY 调整失败时保留原网格。退出后仍可调整最后一屏。
        if (t->io.session.master >= 0 && session_resize(&t->io.session, rows, cols) < 0)
            return -1;
        int old_rows, old_cols;
        vterm_get_size(t->vt, &old_rows, &old_cols);
        if (old_rows != (int)rows || old_cols != grid_cols)
            vterm_set_size(t->vt, (int)rows, grid_cols);
    }
    t->paused = false;
    return 0;
}

static void cursor(const void *data, const PayloadArea *area, Cursor *out) {
    const Terminal *t = data;
    *out = config.cursor_config;
    out->visible = false;
    if (!t->vt || t->paused || !t->visible || !t->io.watch || !t->io.session.pid) return;
    VTermPos pos;
    vterm_state_get_cursorpos(t->state, &pos);
    if ((size_t)pos.row >= area->rows || (size_t)pos.col >= area->cols) return;
    out->position = (POS){area->origin.row + pos.row, area->origin.col + pos.col};
    out->visible = true;
    out->pattern = (t->shape == VTERM_PROP_CURSORSHAPE_BAR_LEFT ? 6 :
                    t->shape == VTERM_PROP_CURSORSHAPE_UNDERLINE ? 4 : 2) - t->blink;
}

static void destroy(void *data) {
    Terminal *t = data;
    terminal_io_close(&t->io);
    if (t->vt) vterm_free(t->vt);
    free(t->shell);
    free(t);
}

static const PayloadOps ops = {
    .render_damage = terminal_render_damage, .presented = presented,
    .resize = resize_terminal, .handle_key = terminal_key, .render = terminal_render,
    .get_cursor = cursor, .destroy = destroy,
};

int terminal_payload_create(Payload *out, EventLoop *loop, const char *shell_path) {
    if (!out || !loop) {
        errno = EINVAL;
        return -1;
    }
    Terminal *t = calloc(1, sizeof(*t));
    if (!t) return -1;
    t->loop = loop;
    t->io.session.master = -1;
    t->visible = true;
    if (shell_path && !(t->shell = strdup(shell_path))) {
        free(t);
        return -1;
    }
    *out = (Payload){.ops = &ops, .data = t};
    return 0;
}
