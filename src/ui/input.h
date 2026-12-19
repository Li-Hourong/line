#ifndef LINE_INPUT_H
#define LINE_INPUT_H
#include <stddef.h>

typedef enum Key {
    KEY_NONE,
    KEY_UP = 256, // 1..255 留给普通输入字节
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_ENTER,
    KEY_BACKSPACE,
    KEY_DELETE,
    KEY_TAB,
    KEY_ESC,
    KEY_SHIFT_UP,
    KEY_SHIFT_DOWN,
    KEY_SHIFT_LEFT,
    KEY_SHIFT_RIGHT,
    KEY_CTRL_UP, KEY_CTRL_DOWN, KEY_CTRL_LEFT, KEY_CTRL_RIGHT,
    KEY_SHIFT_TAB,
    KEY_F2,
    KEY_UNKNOWN,
} Key;

// 同步借用。bytes 可包含 NUL，有效期至同一解码器下次 feed 或 timeout。
// KEY_NONE 表示无事件。KEY_UNKNOWN 保留无法识别的输入或超长序列分片。
typedef struct KeyEvent {
    Key key;
    const unsigned char *bytes;
    size_t length;
} KeyEvent;

#define KEY_CTRL(letter) ((Key)((letter) & 31))

typedef enum Context {
    CTX_LAYOUT = 1, CTX_CONTENT = 2, CTX_CLI = 4,
    CTX_VIEW = CTX_LAYOUT | CTX_CONTENT, CTX_GLOBAL = CTX_VIEW | CTX_CLI
} Context;

typedef enum Direction { DIR_UP, DIR_LEFT, DIR_DOWN, DIR_RIGHT } Direction;

typedef enum Action {
    ACT_NEW, ACT_CLOSE, ACT_CLEAR, ACT_QUIT, ACT_LAYOUT, ACT_CONTENT, ACT_CYCLE, ACT_RECENT,
    ACT_TOP, ACT_BOTTOM, ACT_LEFT, ACT_RIGHT,
    ACT_EXTEND, ACT_MOVE, ACT_FULLSCREEN,
    ACT_COMMAND, ACT_CANCEL, ACT_SUBMIT, ACT_BACKSPACE, ACT_DELETE,
    ACT_PREV, ACT_NEXT, ACT_HOME, ACT_END
} Action;

typedef struct Binding {
    Context context;
    Key key;
    Action action;
    int arg;
    const char *hint;
} Binding;

typedef enum InputAction {
    INPUT_ERROR = -1,
    INPUT_NONE,
    INPUT_REDRAW,
    INPUT_QUIT,
} InputAction;

struct Screen;

// 零初始化。一次最多返回一个事件，返回事件后仍可能有待解析的输入。
typedef struct KeyDecoder {
    enum { KEY_INITIAL, KEY_ESCAPE, KEY_CSI, KEY_SS3, KEY_FRAGMENT } state;
    unsigned char sequence[24];
    size_t length;
} KeyDecoder;

KeyEvent key_decoder_feed(KeyDecoder *decoder, unsigned char byte);
KeyEvent key_decoder_timeout(KeyDecoder *decoder);
const Binding *lookup_binding(Context context, Key key);
InputAction run_action(struct Screen *screen, Action action, int arg);
InputAction handle_key(const KeyEvent *event, struct Screen *screen);

#endif
