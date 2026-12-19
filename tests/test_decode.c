#include "ui/input.h"
#include <assert.h>
#include <string.h>

static void empty(KeyEvent event) {
    assert(event.key == KEY_NONE && !event.bytes && !event.length);
}

static void check(KeyEvent event, Key key, const void *bytes, size_t length) {
    assert(event.key == key && event.length == length && event.bytes);
    assert(!memcmp(event.bytes, bytes, length));
}

static void sequence(const char *bytes, size_t length, Key key) {
    KeyDecoder d = {0};
    for (size_t i = 0; i + 1 < length; i++) empty(key_decoder_feed(&d, bytes[i]));
    check(key_decoder_feed(&d, bytes[length - 1]), key, bytes, length);
    assert(d.state == KEY_INITIAL);
    empty(key_decoder_timeout(&d));
}

#define SEQUENCE(bytes, key) sequence(bytes, sizeof(bytes) - 1, key)

static void known(void) {
    SEQUENCE("\016", KEY_CTRL('N'));
    SEQUENCE("\021", KEY_CTRL('Q'));
    SEQUENCE("\003", KEY_CTRL('C'));
    SEQUENCE("\032", KEY_CTRL('Z'));
    SEQUENCE("\034", KEY_CTRL('\\'));
    SEQUENCE("\023", KEY_CTRL('S'));
    SEQUENCE("\020", KEY_CTRL('P'));
    SEQUENCE("\t", KEY_TAB);
    SEQUENCE("\r", KEY_ENTER);
    SEQUENCE("\n", KEY_ENTER);
    SEQUENCE("\b", KEY_BACKSPACE);
    SEQUENCE("\177", KEY_BACKSPACE);
    SEQUENCE("\033[Z", KEY_SHIFT_TAB);
    SEQUENCE("\033OQ", KEY_F2);
    SEQUENCE("\033[12~", KEY_F2);
    SEQUENCE("\033[A", KEY_UP);
    SEQUENCE("\033[B", KEY_DOWN);
    SEQUENCE("\033[C", KEY_RIGHT);
    SEQUENCE("\033[D", KEY_LEFT);
    SEQUENCE("\033OD", KEY_LEFT);
    SEQUENCE("\033[1;2A", KEY_SHIFT_UP);
    SEQUENCE("\033[1;2B", KEY_SHIFT_DOWN);
    SEQUENCE("\033[1;2C", KEY_SHIFT_RIGHT);
    SEQUENCE("\033[1;2D", KEY_SHIFT_LEFT);
    SEQUENCE("\033[1;5A", KEY_CTRL_UP);
    SEQUENCE("\033[1;5B", KEY_CTRL_DOWN);
    SEQUENCE("\033[1;5C", KEY_CTRL_RIGHT);
    SEQUENCE("\033[1;5D", KEY_CTRL_LEFT);
    SEQUENCE("\033[3~", KEY_DELETE);
    SEQUENCE("\033[1~", KEY_HOME);
    SEQUENCE("\033[4~", KEY_END);
    SEQUENCE("\033[7~", KEY_HOME);
    SEQUENCE("\033[8~", KEY_END);
    SEQUENCE("\033OH", KEY_HOME);
    SEQUENCE("\033OF", KEY_END);
    SEQUENCE("\0", KEY_UNKNOWN);
    SEQUENCE("\033j", KEY_UNKNOWN);
    SEQUENCE("\033[1;6A", KEY_UNKNOWN);
    SEQUENCE("\033OP", KEY_UNKNOWN);
    SEQUENCE("\033O1;5A", KEY_UNKNOWN);
    SEQUENCE("\033[1\0A", KEY_UNKNOWN);
}

static void interrupted(void) {
    KeyDecoder d = {0}, other = {0};
    empty(key_decoder_feed(&d, 27));
    empty(key_decoder_feed(&d, '['));
    assert(d.state == KEY_CSI);
    KeyEvent up = key_decoder_feed(&d, 'A');
    empty(key_decoder_feed(&other, 27));
    check(key_decoder_timeout(&other), KEY_ESC, "\033", 1);
    check(up, KEY_UP, "\033[A", 3);

    empty(key_decoder_feed(&d, 27));
    check(key_decoder_feed(&d, 27), KEY_ESC, "\033", 1);
    assert(d.state == KEY_ESCAPE);
    empty(key_decoder_feed(&d, '['));
    empty(key_decoder_feed(&d, '1'));
    check(key_decoder_feed(&d, 27), KEY_UNKNOWN, "\033[1", 3);
    assert(d.state == KEY_ESCAPE);
    empty(key_decoder_feed(&d, 'O'));
    check(key_decoder_timeout(&d), KEY_UNKNOWN, "\033O", 2);
    empty(key_decoder_timeout(&d));
    empty(key_decoder_feed(&d, 27));
    empty(key_decoder_feed(&d, '['));
    check(key_decoder_timeout(&d), KEY_UNKNOWN, "\033[", 2);
    empty(key_decoder_timeout(&d));
}

// 在每个事件失效前核对输入的下一段，含分片、嵌入 NUL 和超时尾部。
static void roundtrip(const unsigned char *input, size_t len, int fragments_only) {
    KeyDecoder d = {0};
    size_t consumed = 0;
    for (size_t i = 0; i <= len; i++) {
        KeyEvent e = i == len ? key_decoder_timeout(&d) : key_decoder_feed(&d, input[i]);
        if (e.key == KEY_NONE) {
            empty(e);
            continue;
        }
        if (fragments_only) assert(e.key == KEY_UNKNOWN);
        assert(e.length && e.length <= sizeof(d.sequence) && e.length <= len - consumed);
        assert(!memcmp(e.bytes, input + consumed, e.length));
        consumed += e.length;
    }
    assert(consumed == len && d.state == KEY_INITIAL);
    empty(key_decoder_timeout(&d));
}

int main(void) {
    known();
    interrupted();
    const unsigned char mixed[] = "qR\0中\r\n\b\177\033\033[\033OQ\033j\033[1;5A\033[99";
    roundtrip(mixed, sizeof(mixed) - 1, 0);
    unsigned char long_seq[256];
    memset(long_seq, '1', sizeof(long_seq));
    long_seq[0] = 27;
    for (int ss3 = 0; ss3 <= 1; ss3++) {
        long_seq[1] = ss3 ? 'O' : '[';
        for (size_t n = sizeof(((KeyDecoder *)0)->sequence); n < sizeof(long_seq); n++) {
            roundtrip(long_seq, n, 1);
            long_seq[n] = 'R';
            roundtrip(long_seq, n + 1, 1);
            long_seq[n] = '1';
        }
    }
}
