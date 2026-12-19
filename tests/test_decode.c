#define _POSIX_C_SOURCE 200809L
#include "ui/input.h"
#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    const char bytes[] = "\016\021\003\032\034\t\033[Z\033OQ\033[12~"
        "\033[A\033[B\033[C\033[D\033[1;2A\033[1;2B\033[1;2C\033[1;2D"
        "\033OD\r\177\033[3~\033[1~\033[4~\033[1;5A\033[1;5B\033[1;5C\033[1;5D\033[1;6A\023qR\020\033";
    const Key expected[] = {KEY_CTRL('N'), KEY_CTRL('Q'), KEY_CTRL('C'),
        KEY_CTRL('Z'), KEY_CTRL('\\'), KEY_TAB, KEY_SHIFT_TAB,
        KEY_F2, KEY_F2, KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT,
        KEY_SHIFT_UP, KEY_SHIFT_DOWN, KEY_SHIFT_RIGHT, KEY_SHIFT_LEFT,
        KEY_LEFT, KEY_ENTER, KEY_BACKSPACE, KEY_DELETE, KEY_HOME, KEY_END,
        KEY_CTRL_UP, KEY_CTRL_DOWN, KEY_CTRL_RIGHT, KEY_CTRL_LEFT, KEY_NONE,
        KEY_CTRL('S'), (Key)'q', (Key)'R', KEY_CTRL('P'), KEY_ESC};
    KeyDecoder decoder = {0};
    size_t count = 0;
    for (size_t i = 0; i < sizeof(bytes) - 1; i++) {
        Key key = key_decoder_feed(&decoder, (unsigned char)bytes[i]);
        if (decoder.state != KEY_INITIAL) continue;
        assert(count < sizeof(expected) / sizeof(*expected));
        assert(key == expected[count++]);
    }
    if (decoder.state != KEY_INITIAL) {
        assert(count < sizeof(expected) / sizeof(*expected));
        assert(key_decoder_timeout(&decoder) == expected[count++]);
    }
    assert(count == sizeof(expected) / sizeof(*expected));
    assert(key_decoder_timeout(&decoder) == KEY_NONE);
}

