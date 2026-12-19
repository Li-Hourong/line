#include "cli.h"
#include "screen.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

InputAction cli_insert(CLI *c, Key key) {
    assert(c->active && c->cursor <= c->length);
    if (key > 126 || c->length == sizeof(c->text) - 1) {
        // 不执行被截断的命令。
        c->input_error = key > 126 ? "ASCII only" : "Command too long";
        return INPUT_ERROR;
    }
    memmove(c->text + c->cursor + 1, c->text + c->cursor, c->length - c->cursor + 1);
    c->text[c->cursor++] = (char)key;
    c->length++;
    return INPUT_REDRAW;
}

static InputAction message(CLI *c, const char *text) {
    snprintf(c->message, sizeof(c->message), "%s", text);
    return INPUT_REDRAW;
}

static char *word(char **rest) {
    char *start = *rest;
    char *end = start + strcspn(start, " ");
    if (*end) *end++ = '\0';
    *rest = end + strspn(end, " ");
    return start;
}

static InputAction submit(Screen *s) {
    CLI *c = &s->cli;
    c->active = false;
    if (c->input_error) return message(c, c->input_error);
    char *args = c->text + strspn(c->text, " ");
    char *cmd = word(&args);
    if (!*cmd) return message(c, "Empty command");
    if (!strcmp(cmd, "open")) {
        char *type = word(&args);
        if (!*type) return message(c, "Usage: open <type> [args]");
        if (!s->focus) return message(c, "No focused viewport");
        OpenResult result = c->open ? c->open(c->open_context, &s->focus->viewport, type, args) : OPEN_UNAVAILABLE;
        if (result == OPEN_UNAVAILABLE) return message(c, "Payload type unavailable");
        if (result == OPEN_FAILED) return message(c, "Open failed");
        if (result == OPEN_CONTENT) s->mode = SCREEN_CONTENT;
        return message(c, "Opened payload");
    }
    if (*args) return message(c, "Unexpected arguments");
    if (!strcmp(cmd, "help")) return message(c, "help | new | close | quit | exit | open <type> [args]");
    if (!strcmp(cmd, "quit") || !strcmp(cmd, "exit")) return run_action(s, ACT_QUIT, 0);
    Action action;
    if (!strcmp(cmd, "new")) action = ACT_NEW;
    else if (!strcmp(cmd, "close")) action = ACT_CLOSE;
    else return message(c, "Unknown command");
    InputAction result = run_action(s, action, 0);
    if (result == INPUT_ERROR) {
        message(c, "Viewport operation failed");
        return result;
    }
    if (result == INPUT_NONE)
        return message(c, action == ACT_NEW ? "Workspace too small" : "No focused viewport");
    return message(c, action == ACT_NEW ? "New viewport" : "Closed viewport");
}

InputAction cli_action(Screen *s, Action action) {
    CLI *c = &s->cli;
    switch (action) {
        case ACT_COMMAND:
            c->active = true;
            c->cursor = c->length = 0;
            c->text[0] = '\0';
            c->input_error = NULL;
            break;
        case ACT_CANCEL: c->active = false; break;
        case ACT_SUBMIT: return submit(s);
        case ACT_HOME: c->cursor = 0; break;
        case ACT_END: c->cursor = c->length; break;
        case ACT_PREV: if (c->cursor) c->cursor--; break;
        case ACT_NEXT: if (c->cursor < c->length) c->cursor++; break;
        case ACT_BACKSPACE: case ACT_DELETE:
            if (action == ACT_BACKSPACE) {
                if (!c->cursor) return INPUT_NONE;
                c->cursor--;
            }
            if (c->cursor == c->length) return INPUT_NONE;
            memmove(c->text + c->cursor, c->text + c->cursor + 1, c->length - c->cursor);
            c->length--;
            break;
        default: return INPUT_NONE;
    }
    return INPUT_REDRAW;
}
