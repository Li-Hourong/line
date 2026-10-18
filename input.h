#ifndef __INPUT__
#define __INPUT__
#include "buffer.h"

typedef enum Key {
    KEY_NONE,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END
} Key;

// 在非规范终端模式下读取方向键；无输入、未知键或中断时返回 KEY_NONE。
Key get_key(void);
void handle_key(Key k, Buffer *buffer);

#endif
