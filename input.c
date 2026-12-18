#include "input.h"
#include "screen.h"
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>

enum { KEY_TIMEOUT_MS = 100, VIEWPORT_MIN_WIDTH = 10, VIEWPORT_MIN_HEIGHT = 4 };

static Key decode_csi(const char *sequence) {
    static const struct { const char *bytes; Key key; } keys[] = {
        {"A", KEY_UP}, {"B", KEY_DOWN}, {"C", KEY_RIGHT}, {"D", KEY_LEFT},
        {"1;2A", KEY_SHIFT_UP}, {"1;2B", KEY_SHIFT_DOWN},
        {"1;2C", KEY_SHIFT_RIGHT}, {"1;2D", KEY_SHIFT_LEFT},
        {"Z", KEY_SHIFT_TAB}, {"12~", KEY_TOGGLE_MODE},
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
        if (poll(&input, 1, KEY_TIMEOUT_MS) <= 0 || !(input.revents & POLLIN)) {
            state = INITIAL;
            return KEY_NONE;
        }
        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) != 1) { state = INITIAL; return KEY_NONE; }
        if (ch == '\033') { state = ESCAPE; continue; }
        if (state == INITIAL) {
            switch (ch) {
                case 0x0e: return KEY_NEW_VIEWPORT; // Ctrl+N
                case 0x03: case 0x11: return KEY_QUIT; // Ctrl+C / Ctrl+Q
                case 0x13: return KEY_SAVE;
                case '\t': return KEY_TAB;
                case '\r': case '\n': return KEY_ENTER;
                case 127: case '\b': return KEY_BACKSPACE;
                default: return ch >= 32 ? (Key)ch : KEY_NONE;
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
            if (ch == 'Q') return KEY_TOGGLE_MODE; // xterm F2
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
    if (screen_focus_viewport(s, next ? next : wrap) < 0) return INPUT_ERROR;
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

    Viewport updated = *v;
    float position = vertical ? v->position.row : v->position.col;
    float size = vertical ? v->size.height : v->size.width;
    if (far_edge) size = (float)((double)end / extent - position);
    else {
        double fixed_end = (double)position + size;
        position = (float)((double)start / extent);
        size = (float)(fixed_end - position);
    }
    if (vertical) { updated.position.row = position; updated.size.height = size; }
    else { updated.position.col = position; updated.size.width = size; }
    if (viewport_update_rect(&updated, v->base_width, v->base_height) < 0) return INPUT_ERROR;
    *v = updated;
    return INPUT_REDRAW;
}

InputAction handle_key(Key key, Screen *s) {
    if (!s) { errno = EINVAL; return INPUT_ERROR; }
    if (key == KEY_QUIT) return INPUT_QUIT;
    if (key == KEY_NEW_VIEWPORT) return create_viewport(s);
    if (key == KEY_TOGGLE_MODE) {
        if (!s->focus) return INPUT_NONE;
        s->mode = s->mode == SCREEN_LAYOUT ? SCREEN_CONTENT : SCREEN_LAYOUT;
        return INPUT_REDRAW;
    }
    if (s->mode == SCREEN_CONTENT) return INPUT_NONE;

    switch ((int)key) {
        case 'q': case 'Q': return INPUT_QUIT;
        case 'r': case 'R':
            screen_free(s);
            return INPUT_REDRAW;
        case KEY_TAB: return cycle_focus(s, 0);
        case KEY_SHIFT_TAB: return cycle_focus(s, 1);
        case KEY_ENTER:
            if (!s->focus) return INPUT_NONE;
            s->mode = SCREEN_CONTENT;
            return INPUT_REDRAW;
        default: break;
    }
    if (!s->focus) return INPUT_NONE;
    Viewport *v = &s->focus->viewport;
    switch (key) {
        case KEY_UP: return adjust_edge(v, 1, 0, -1);
        case KEY_DOWN: return adjust_edge(v, 1, 0, 1);
        case KEY_SHIFT_UP: return adjust_edge(v, 1, 1, -1);
        case KEY_SHIFT_DOWN: return adjust_edge(v, 1, 1, 1);
        case KEY_LEFT: return adjust_edge(v, 0, 0, -1);
        case KEY_RIGHT: return adjust_edge(v, 0, 0, 1);
        case KEY_SHIFT_LEFT: return adjust_edge(v, 0, 1, -1);
        case KEY_SHIFT_RIGHT: return adjust_edge(v, 0, 1, 1);
        default: return INPUT_NONE;
    }
}
