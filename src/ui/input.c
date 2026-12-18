#define _POSIX_C_SOURCE 200809L
#include "input.h"
#include <time.h>
#include "screen.h"
#include "config.h"
#include <stdio.h>
#include <assert.h>
#include <poll.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

enum { KEY_TIMEOUT_MS = 100, VIEWPORT_MIN_WIDTH = 10, VIEWPORT_MIN_HEIGHT = 4 };

static Key decode_csi(const char *sequence) {
    static const struct { const char *bytes; Key key; } keys[] = {
        {"A", KEY_UP}, {"B", KEY_DOWN}, {"C", KEY_RIGHT}, {"D", KEY_LEFT},
        {"1;2A", KEY_SHIFT_UP}, {"1;2B", KEY_SHIFT_DOWN},
        {"1;2C", KEY_SHIFT_RIGHT}, {"1;2D", KEY_SHIFT_LEFT},
        {"1;5A", KEY_CTRL_UP}, {"1;5B", KEY_CTRL_DOWN},
        {"1;5C", KEY_CTRL_RIGHT}, {"1;5D", KEY_CTRL_LEFT},
        {"Z", KEY_SHIFT_TAB}, {"12~", KEY_F2},
        {"H", KEY_HOME}, {"1~", KEY_HOME}, {"7~", KEY_HOME},
        {"F", KEY_END}, {"4~", KEY_END}, {"8~", KEY_END}, {"3~", KEY_DELETE},
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++)
        if (strcmp(sequence, keys[i].bytes) == 0) return keys[i].key;
    return KEY_NONE;
}

Key get_key(void) {
    enum { INITIAL, ESCAPE, CSI, SS3, IGNORE_CSI };
    static int state = INITIAL;
    static char sequence[24];
    static size_t length;

    for (int i = 0; i < 32; i++) {
        struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
        int ready = poll(&input, 1, KEY_TIMEOUT_MS);
        if (ready < 0 && errno == EINTR) return KEY_NONE;
        if (ready <= 0 || !(input.revents & POLLIN)) {
            Key key = state == ESCAPE ? KEY_ESC : KEY_NONE;
            state = INITIAL;
            return key;
        }
        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) != 1) { state = INITIAL; return KEY_NONE; }
        if (ch == '\033') { state = ESCAPE; continue; }
        if (state == INITIAL) {
            switch (ch) {
                case '\t': return KEY_TAB;
                case '\r': case '\n': return KEY_ENTER;
                case 127: case '\b': return KEY_BACKSPACE;
                default: return (Key)ch;
            }
        }
        if (state == ESCAPE) {
            length = 0;
            if (ch == '[') state = CSI;
            else if (ch == 'O') state = SS3;
            else { state = INITIAL; return KEY_NONE; }
            continue;
        }
        if (state == SS3) {
            state = INITIAL;
            if (ch == 'Q') return KEY_F2; // xterm F2
            sequence[0] = (char)ch; sequence[1] = '\0';
            return decode_csi(sequence);
        }
        if (ch >= 0x40 && ch <= 0x7e) {
            int previous = state;
            state = INITIAL;
            if (previous == IGNORE_CSI) return KEY_NONE;
            sequence[length++] = (char)ch;
            sequence[length] = '\0';
            return decode_csi(sequence);
        }
        if (ch < 0x20 || ch > 0x3f || length >= sizeof(sequence) - 2) state = IGNORE_CSI;
        if (state == CSI) sequence[length++] = (char)ch;
    }
    return KEY_NONE;
}

static InputAction create_viewport(Screen *s) {
    if (s->workspace_width < VIEWPORT_MIN_WIDTH || s->workspace_height < VIEWPORT_MIN_HEIGHT)
        return INPUT_NONE;
    Size size = {.height = 0.5f, .width = 0.5f};
    if (s->workspace_width / 2 < VIEWPORT_MIN_WIDTH)
        size.width = (float)VIEWPORT_MIN_WIDTH / s->workspace_width;
    if (s->workspace_height / 2 < VIEWPORT_MIN_HEIGHT)
        size.height = (float)VIEWPORT_MIN_HEIGHT / s->workspace_height;
    RPOS position = {.row = (1.0f - size.height) / 2, .col = (1.0f - size.width) / 2};
    if (new_viewport(s, position, size) < 0) return INPUT_ERROR;
    s->mode = SCREEN_LAYOUT;
    return INPUT_REDRAW;
}

static InputAction cycle_focus(Screen *s, int reverse) {
    if (!s->focus || s->view_list.count < 2) return INPUT_NONE;
    ViewportNode *next = NULL, *wrap = NULL;
    size_t current = s->focus->id;
    for (ViewportNode *node = s->view_list.head; node; node = node->next) {
        if (!wrap || (reverse ? node->id > wrap->id : node->id < wrap->id)) wrap = node;
        if (reverse ? node->id < current : node->id > current)
            if (!next || (reverse ? node->id > next->id : node->id < next->id)) next = node;
    }
    screen_focus_viewport(s, next ? next : wrap);
    return INPUT_REDRAW;
}

static InputAction switch_recent(Screen *s, int interval_ms) {
    ViewportList *list = &s->view_list;
    if (list->count < 2) return INPUT_NONE;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) return INPUT_ERROR;
    int64_t now = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    ViewportNode *next = list->head->next;
    if (s->switch_prev && now < s->switch_until_ms) {
        // 还原上一次临时置顶的视口，避免连按时只在前两个视口间往返。
        viewport_list_restore_front(list, s->switch_prev);
        next = s->focus->next ? s->focus->next : list->head;
    }
    ViewportNode *prev = next->prev;
    screen_focus_viewport(s, next);
    s->switch_prev = prev;
    s->switch_until_ms = now + interval_ms;
    return INPUT_REDRAW;
}

static InputAction adjust_edge(Viewport *v, int vertical, int far_edge, int delta) {
    if (v->base_width < VIEWPORT_MIN_WIDTH || v->base_height < VIEWPORT_MIN_HEIGHT)
        return INPUT_NONE;
    size_t extent = vertical ? v->base_height : v->base_width;
    size_t start = (vertical ? v->rect.position.row : v->rect.position.col) - 1;
    size_t end = start + (vertical ? v->rect.height : v->rect.width);
    size_t minimum = vertical ? VIEWPORT_MIN_HEIGHT : VIEWPORT_MIN_WIDTH;
    if (delta < 0) {
        if (far_edge) { if (end - start <= minimum) return INPUT_NONE; end--; }
        else { if (!start) return INPUT_NONE; start--; }
    } else {
        if (far_edge) { if (end >= extent) return INPUT_NONE; end++; }
        else { if (end - start <= minimum) return INPUT_NONE; start++; }
    }

    float position = vertical ? v->position.row : v->position.col;
    float size = vertical ? v->size.height : v->size.width;
    if (far_edge) size = (float)((double)end / extent - position);
    else {
        double fixed_end = (double)position + size;
        position = (float)((double)start / extent);
        size = (float)(fixed_end - position);
    }
    RPOS new_position = v->position;
    Size new_size = v->size;
    if (vertical) { new_position.row = position; new_size.height = size; }
    else { new_position.col = position; new_size.width = size; }
    if (viewport_set_layout(v, new_position, new_size) < 0) return INPUT_ERROR;
    return INPUT_REDRAW;
}

static InputAction transform_viewport(Viewport *v, Action action, Direction direction) {
    if (!v->base_width || !v->base_height) return INPUT_NONE;
    if (action == ACT_FULLSCREEN)
        return viewport_set_layout(v, (RPOS){0, 0}, (Size){1, 1}) < 0 ? INPUT_ERROR : INPUT_REDRAW;

    int vertical = direction == DIR_UP || direction == DIR_DOWN;
    int forward = direction == DIR_DOWN || direction == DIR_RIGHT;
    size_t extent = vertical ? v->base_height : v->base_width;
    size_t start = (vertical ? v->rect.position.row : v->rect.position.col) - 1;
    size_t length = vertical ? v->rect.height : v->rect.width;
    RPOS position = v->position;
    Size size = v->size;
    float *origin = vertical ? &position.row : &position.col;
    float *span = vertical ? &size.height : &size.width;

    if (action == ACT_MOVE) {
        if (forward ? start + length >= extent : start == 0) return INPUT_NONE;
        // 按实际格数平移，避免奇数行列下两个边界取整不同造成伸缩。
        *origin = (float)(forward ? start + 1 : start - 1) / extent;
        *span = (float)length / extent;
    } else if (forward) {
        *span = 1.0f - *origin;
    } else {
        *span += *origin;
        if (*span > 1.0f) *span = 1.0f;
        *origin = 0;
    }
    return viewport_set_layout(v, position, size) < 0 ? INPUT_ERROR : INPUT_REDRAW;
}

const Binding *lookup_binding(Context context, Key key) {
    const Context order[] = {context, CTX_VIEW, CTX_GLOBAL};
    for (size_t i = 0; i < sizeof(order) / sizeof(*order); i++) {
        if (!(order[i] & context)) continue;
        for (size_t j = 0; j < sizeof(bindings) / sizeof(*bindings); j++)
            if (bindings[j].context == order[i] && bindings[j].key == key)
                return &bindings[j];
    }
    return NULL;
}

InputAction run_action(Screen *s, Action action, int arg) {
    switch (action) {
        case ACT_QUIT: return INPUT_QUIT;
        case ACT_NEW: return create_viewport(s);
        case ACT_CLEAR: screen_free(s); return INPUT_REDRAW;
        case ACT_RECENT: return switch_recent(s, arg);
        case ACT_CYCLE: return cycle_focus(s, arg < 0);
        case ACT_CLOSE:
            if (!s->focus) return INPUT_NONE;
            screen_remove_viewport(s, s->focus);
            if (!s->focus) s->mode = SCREEN_LAYOUT;
            return INPUT_REDRAW;
        case ACT_CONTENT: case ACT_LAYOUT:
            s->mode = action == ACT_LAYOUT ? SCREEN_LAYOUT : SCREEN_CONTENT;
            return INPUT_REDRAW;
        case ACT_EXTEND: case ACT_MOVE: case ACT_FULLSCREEN:
            if (!s->focus) return INPUT_NONE;
            return transform_viewport(&s->focus->viewport, action, arg);
        case ACT_TOP: case ACT_BOTTOM: case ACT_LEFT: case ACT_RIGHT:
            if (!s->focus) return INPUT_NONE;
            return adjust_edge(&s->focus->viewport, action == ACT_TOP || action == ACT_BOTTOM,
                               action == ACT_BOTTOM || action == ACT_RIGHT, arg);
        default: return cli_action(s, action);
    }
}

static const char *key_name(Key key, char name[16]) {
    static const char *const names[] = {
        [KEY_UP] = "Up", [KEY_DOWN] = "Down", [KEY_LEFT] = "Left", [KEY_RIGHT] = "Right",
        [KEY_SHIFT_UP] = "Shift+Up", [KEY_SHIFT_DOWN] = "Shift+Down",
        [KEY_SHIFT_LEFT] = "Shift+Left", [KEY_SHIFT_RIGHT] = "Shift+Right",
        [KEY_CTRL_UP] = "Ctrl+Up", [KEY_CTRL_DOWN] = "Ctrl+Down",
        [KEY_CTRL_LEFT] = "Ctrl+Left", [KEY_CTRL_RIGHT] = "Ctrl+Right",
        [KEY_HOME] = "Home", [KEY_END] = "End", [KEY_ENTER] = "Enter",
        [KEY_BACKSPACE] = "Backspace", [KEY_DELETE] = "Delete", [KEY_ESC] = "Esc",
        [KEY_TAB] = "Tab", [KEY_SHIFT_TAB] = "Shift+Tab", [KEY_F2] = "F2"
    };
    if (key < sizeof(names) / sizeof(*names) && names[key]) return names[key];
    if (key >= 1 && key <= 26) snprintf(name, 16, "Ctrl+%c", 'A' + key - 1);
    else if (key == ' ') return "Space";
    else if (key > ' ' && key < 127) snprintf(name, 16, "%c", key);
    else snprintf(name, 16, "Key %u", (unsigned)key);
    return name;
}

InputAction handle_key(Key key, Screen *s) {
    assert(s);
    Context context = s->cli.active ? CTX_CLI :
                      s->mode == SCREEN_LAYOUT ? CTX_LAYOUT : CTX_CONTENT;
    const Binding *binding = lookup_binding(context, key);
    if (!binding || binding->action != ACT_RECENT) s->switch_prev = NULL;
    // 只有 CLI 明确绑定的字符（默认是冒号）才覆盖文本输入。
    if (context == CTX_CLI && key >= 32 && key <= 255 &&
        (!binding || binding->context != CTX_CLI))
        return cli_insert(&s->cli, key);
    if (!binding) return INPUT_NONE; // 内容模式的未绑定输入留给 payload。
    InputAction result = run_action(s, binding->action, binding->arg);
    if (binding->action != ACT_SUBMIT && !s->cli.active && result != INPUT_NONE) {
        char name[16];
        snprintf(s->cli.message, sizeof(s->cli.message), "%s  %s%s",
                 key_name(key, name), binding->hint, result == INPUT_ERROR ? " failed" : "");
    }
    return result;
}
