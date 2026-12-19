#ifndef LINE_VTERM_INTERNAL_H
#define LINE_VTERM_INTERNAL_H

#include "terminal.h"
#include "io.h"
#include <vterm.h>

typedef struct {
    EventLoop *loop;
    char *shell;
    TerminalIO io;
    VTerm *vt;
    VTermScreen *screen;
    VTermState *state;
    bool visible, paused, blink;
    int shape, send_error;
    int dirty_start, dirty_end; // 半开行区间，end 为 0 表示没有变化
} Terminal;

int terminal_render_damage(const void *data, const PayloadArea *area, char *buf, int n, size_t cap);
int terminal_render(const void *data, const PayloadArea *area, char *buf, int n, size_t cap);
PayloadResult terminal_key(void *data, const KeyEvent *event);

#endif
