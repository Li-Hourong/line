#ifndef LINE_INPUT_H
#define LINE_INPUT_H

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
    KEY_SAVE,
    KEY_SHIFT_UP,
    KEY_SHIFT_DOWN,
    KEY_SHIFT_LEFT,
    KEY_SHIFT_RIGHT,
    KEY_SHIFT_TAB,
    KEY_NEW_VIEWPORT,
    KEY_TOGGLE_MODE,
    KEY_QUIT,
} Key;

typedef enum InputAction {
    INPUT_ERROR = -1,
    INPUT_NONE,
    INPUT_REDRAW,
    INPUT_QUIT,
} InputAction;

struct Screen;

// 无输入、超时或信号中断时返回 KEY_NONE，让主循环处理退出和尺寸变化。
Key get_key(void);
// 只处理布局和模式，不直接绘制；内容模式暂不向 payload 转发输入。
InputAction handle_key(Key key, struct Screen *screen);

#endif
