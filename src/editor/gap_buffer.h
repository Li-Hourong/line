#ifndef LINE_GAP_BUFFER_H
#define LINE_GAP_BUFFER_H

#include <stddef.h>

typedef struct {
    char *data;
    size_t capacity;
    size_t gap_start;
    size_t gap_end; // 空闲区间为 [gap_start, gap_end)
} GapBuffer;

void gap_buffer_init(GapBuffer *buffer);
void gap_buffer_free(GapBuffer *buffer);
size_t gap_buffer_length(const GapBuffer *buffer);

// 以下位置均为从 0 开始的逻辑字节偏移，不包含 gap。
int gap_buffer_move(GapBuffer *buffer, size_t position);
// text 不可指向 buffer 自己的存储；失败返回 -1，逻辑文本保持不变。
int gap_buffer_insert(GapBuffer *buffer, size_t position, const char *text, size_t length);
int gap_buffer_erase(GapBuffer *buffer, size_t position, size_t length);
// 越界时返回 0；有效范围为 [0, gap_buffer_length(buffer))。
unsigned char gap_buffer_get(const GapBuffer *buffer, size_t position);
// 最多读取 length 字节，返回实际复制数量；不添加字符串结束符。
size_t gap_buffer_read(const GapBuffer *buffer, size_t position, char *output, size_t length);

#endif
