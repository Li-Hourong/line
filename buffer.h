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
    size_t* line_offsets;

    int top;
    int cursor_row;
    int cursor_col;
    POS position;
    Size size;

} Buffer;

void buffer_init(Buffer* buffer);
void buffer_free(Buffer* buffer);
int buffer_open(Buffer* buffer, const char *filename);
void buffer_resize(Buffer* buffer, Size s);
void render_buffer(Buffer *b);

#endif
