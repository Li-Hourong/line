#ifndef LINE_BUFFER_INPUT_H
#define LINE_BUFFER_INPUT_H
#include "buffer.h"
#include "ui/input.h"

// 使用 input.h 的统一按键定义和解码，保留文档编辑处理，等待 payload 路由接入。
void handle_buffer_key(Key k, Buffer *buffer);
// cur_pos 是移动后的目标，actual_cur_pos 是移动前的位置。
// 只校正光标位置，不修改视口或输出终端内容；每次移动后调用一次。
void check_cur(Buffer* b);


#endif
