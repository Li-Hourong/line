#ifndef __INPUT__
#define __INPUT__
#include "buffer.h"

typedef enum Key {
    KEY_NONE,
    KEY_UP = 256, // 1..255 留给普通输入字节，避免与特殊键冲突
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_ENTER,
    KEY_BACKSPACE,
    KEY_DELETE,
    KEY_TAB,
    KEY_SAVE
} Key;

// 普通输入返回字节值；特殊键返回对应枚举。无输入或中断返回 KEY_NONE。
Key get_key(void);
void handle_key(Key k, Buffer *buffer);
// cur_pos 是移动后的目标，actual_cur_pos 是移动前的位置。
// 只校正光标位置，不修改视口或输出终端内容；每次移动后调用一次。
void check_cur(Buffer* b);


#endif
