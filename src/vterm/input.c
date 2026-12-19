#include "internal.h"
#include <errno.h>

PayloadResult terminal_key(void *data, const KeyEvent *event) {
    Terminal *t = data;
    if (!t->vt || !t->io.watch || !t->io.session.pid) return PAYLOAD_NONE;
    Key key = event->key;
    // LF 和 BS 在 UI 中与 CR 和 DEL 共用键名，子终端仍需收到原始字节。
    // CR 交给 libvterm，尊重内层的换行模式。
    if (key == KEY_UNKNOWN || (key > KEY_NONE && key <= 255) ||
        key == KEY_BACKSPACE ||
        (key == KEY_ENTER && event->length == 1 && event->bytes[0] == '\n')) {
        return terminal_io_send(&t->io, (const char *)event->bytes, event->length) < 0
            ? PAYLOAD_ERROR : PAYLOAD_NONE;
    }
    static const VTermKey keys[] = {
        [KEY_UP - KEY_UP] = VTERM_KEY_UP, [KEY_DOWN - KEY_UP] = VTERM_KEY_DOWN,
        [KEY_LEFT - KEY_UP] = VTERM_KEY_LEFT, [KEY_RIGHT - KEY_UP] = VTERM_KEY_RIGHT,
        [KEY_HOME - KEY_UP] = VTERM_KEY_HOME, [KEY_END - KEY_UP] = VTERM_KEY_END,
        [KEY_ENTER - KEY_UP] = VTERM_KEY_ENTER,
        [KEY_DELETE - KEY_UP] = VTERM_KEY_DEL, [KEY_TAB - KEY_UP] = VTERM_KEY_TAB,
        [KEY_ESC - KEY_UP] = VTERM_KEY_ESCAPE, [KEY_F2 - KEY_UP] = VTERM_KEY_FUNCTION(2),
    };
    VTermModifier mod = VTERM_MOD_NONE;
    if (key >= KEY_SHIFT_UP && key <= KEY_SHIFT_RIGHT) {
        mod = VTERM_MOD_SHIFT;
        key = KEY_UP + (key - KEY_SHIFT_UP);
    } else if (key >= KEY_CTRL_UP && key <= KEY_CTRL_RIGHT) {
        mod = VTERM_MOD_CTRL;
        key = KEY_UP + (key - KEY_CTRL_UP);
    } else if (key == KEY_SHIFT_TAB) {
        mod = VTERM_MOD_SHIFT;
        key = KEY_TAB;
    }
    if (key < KEY_UP || key > KEY_F2 || !keys[key - KEY_UP]) return PAYLOAD_NONE;
    t->send_error = 0;
    vterm_keyboard_key(t->vt, keys[key - KEY_UP], mod);
    if (!t->send_error) return PAYLOAD_NONE;
    errno = t->send_error;
    return PAYLOAD_ERROR;
}
