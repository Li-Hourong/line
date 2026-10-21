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
// cur_pos 是移动后的目标，actual_cur_pos 是移动前的位置。
// 只校正光标位置，不修改视口或输出终端内容；每次移动后调用一次。
void check_cur(Buffer* b);


#endif
