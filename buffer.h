#ifndef _BUFFER_
#define _BUFFER_

#include <stddef.h>
#include "sk_tui.h"

typedef struct  {
    float height, width;
} Size;

typedef struct Buffer {
    char* filename;
    char* data;
    size_t length;
    size_t line_count;
    size_t* line_offsets; // 数组下标和文件字节偏移仍从 0 开始

    int top;        // 视口首行的文件行号，从 1 开始
    int left_col;   // 视口首列的文件列号，从 1 开始
    int cursor_row; // 文件行号，从 1 开始；空文件为 1
    int cursor_col; // 文件字节列号，从 1 开始；行末插入位置为行长度 + 1
    POS position;  // 缓冲区在终端上的起点，从 (1, 1) 开始
    Size size;

} Buffer;

void buffer_init(Buffer* buffer);
void buffer_free(Buffer* buffer);
int buffer_open(Buffer* buffer, const char *filename);
void buffer_resize(Buffer* buffer, Size s);
void render_buffer(Buffer *b);
// row 从 1 开始；返回不含换行符的字节数，空行或无效行返回 0。
size_t get_line_length(const Buffer *buffer, size_t row);
void ensure_cursor_visible(Buffer *buffer);

#endif
