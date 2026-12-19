#include "internal.h"
#include <errno.h>

PayloadResult terminal_key(void *data, Key key) {
    Terminal *t = data;
    if (!t->vt || !t->io.watch || !t->io.session.pid) return PAYLOAD_NONE;
    if (key > 0 && key <= 255) {
        // 宿主已按字节解码，UTF-8 序列与控制字节原样发送。
        char byte = (char)key;
        return terminal_io_send(&t->io, &byte, 1) < 0 ? PAYLOAD_ERROR : PAYLOAD_NONE;
    }
    static const VTermKey keys[] = {
        [KEY_UP - KEY_UP] = VTERM_KEY_UP, [KEY_DOWN - KEY_UP] = VTERM_KEY_DOWN,
        [KEY_LEFT - KEY_UP] = VTERM_KEY_LEFT, [KEY_RIGHT - KEY_UP] = VTERM_KEY_RIGHT,
        [KEY_HOME - KEY_UP] = VTERM_KEY_HOME, [KEY_END - KEY_UP] = VTERM_KEY_END,
        [KEY_ENTER - KEY_UP] = VTERM_KEY_ENTER, [KEY_BACKSPACE - KEY_UP] = VTERM_KEY_BACKSPACE,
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
