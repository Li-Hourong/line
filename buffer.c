#include "buffer.h"
#include "config.h"
#include "sk_tui.h"
#include <unistd.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static char* copy_string(const char* s) {
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, s, len + 1);
    return copy;
}

void buffer_init(Buffer* buffer) {
    buffer->filename = NULL;
    gap_buffer_init(&buffer->data);
    buffer->line_offsets = NULL;
    buffer->length = 0;
    buffer->cur_pos.row = 0;
    buffer->cur_pos.col = 0;
    buffer->actual_cur_pos.row = 0;
    buffer->actual_cur_pos.col = 0;
    buffer->line_count = 0;
    buffer->top = 0;
    buffer->left_col = 0;
    buffer->size.height = 1.0;
    buffer->size.width = 1.0;
    buffer->position.row = 1;
    buffer->position.col = 1;
}

void buffer_free(Buffer *buffer) {
    free(buffer->filename);
    gap_buffer_free(&buffer->data);
    free(buffer->line_offsets);
    buffer_init(buffer);
}

int buffer_reindex(Buffer *buffer) {
    size_t length = gap_buffer_length(&buffer->data);
    size_t newline_count = 0;
    for (size_t i = 0; i < length; i++) {
        if (gap_buffer_get(&buffer->data, i) == '\n') newline_count++;
    }
    if (newline_count >= SIZE_MAX / sizeof(size_t)) return -1;
    size_t *offsets = malloc((newline_count + 1) * sizeof(*offsets));
    if (offsets == NULL) return -1;
    offsets[0] = 0;
    size_t line = 1;
    for (size_t i = 0; i < length; i++) {
        if (gap_buffer_get(&buffer->data, i) == '\n') offsets[line++] = i + 1;
    }
    // 末尾换行后仍有一个可编辑的空行；空文档继续由光标逻辑视作 (0, 0)。
    size_t count = length ? newline_count + 1 : 0;
    free(buffer->line_offsets);
    buffer->line_offsets = offsets;
    buffer->line_count = count;
    buffer->length = length;
    return 0;
}

int buffer_open(Buffer* buffer, const char* filename) {
    FILE *fp = fopen(filename, "rb");
    if (fp == NULL) return -1;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long file_size = ftell(fp);
    if (file_size < 0 || (uintmax_t)file_size > SIZE_MAX - 1 ||
        fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    char *data = malloc((size_t)file_size + 1);
    if (data == NULL) {
        fclose(fp);
        return -1;
    }
    size_t bytes_read = fread(data, 1, (size_t)file_size, fp);
    int read_error = ferror(fp);
    fclose(fp);
    if (read_error || bytes_read != (size_t)file_size) {
        free(data);
        return -1;
    }

    // 新文件完整准备好后再替换，打开失败时保留原来的缓冲区。
    Buffer loaded;
    buffer_init(&loaded);
    int result = gap_buffer_insert(&loaded.data, 0, data, bytes_read);
    free(data);
    loaded.filename = copy_string(filename);
    if (result != 0 || loaded.filename == NULL || buffer_reindex(&loaded) != 0) {
        buffer_free(&loaded);
        return -1;
    }
    free(buffer->filename);
    gap_buffer_free(&buffer->data);
    free(buffer->line_offsets);
    buffer->filename = loaded.filename;
    buffer->data = loaded.data;
    buffer->length = loaded.length;
    buffer->line_offsets = loaded.line_offsets;
    buffer->line_count = loaded.line_count;
    buffer->top = 0;
    buffer->left_col = 0;
    buffer->cur_pos = (Offset){0, 0};
    buffer->actual_cur_pos = (Offset){0, 0};
    return 0;
}

// 行长度不包括 LF 或 CRLF，光标可以停在最后一个字符之后。
size_t get_line_length(const Buffer* b, size_t row) {
    if (row >= b->line_count) return 0;
    size_t start = b->line_offsets[row];
    size_t end = row + 1 < b->line_count ? b->line_offsets[row + 1] : b->length;
    if (end > start && gap_buffer_get(&b->data, end - 1) == '\n') {
        end--;
        if (end > start && gap_buffer_get(&b->data, end - 1) == '\r') end--;
    }
    return end - start;
}

void buffer_resize(Buffer* buf, Size s) {
    buf->size = s;
}

static void viewport_size(const Buffer* b, int* rows, int* cols) {
    int available_rows = get_terminal_height() - (int)b->position.row;
    int available_cols = get_terminal_width() - (int)b->position.col + 1;
    *rows = (int)(available_rows * b->size.height) - 1;
    *cols = (int)(available_cols * b->size.width);
    if (*rows > available_rows - 1) *rows = available_rows - 1;
    if (*cols > available_cols) *cols = available_cols;
    if (*rows < 1) *rows = 1;
    if (*cols < 1) *cols = 1;
}

void ensure_cursor_visible(Buffer* b) {
    int rows, cols;
    viewport_size(b, &rows, &cols);
    if (b->actual_cur_pos.row < b->top) b->top = b->actual_cur_pos.row;
    if (b->actual_cur_pos.row - b->top >= rows) b->top = b->actual_cur_pos.row - rows + 1;
    if (b->actual_cur_pos.col < b->left_col) b->left_col = b->actual_cur_pos.col;
    if (b->actual_cur_pos.col - b->left_col >= cols) b->left_col = b->actual_cur_pos.col - cols + 1;
}

void render_buffer(Buffer* b) {
    int rows, cols;
    viewport_size(b, &rows, &cols);
    ensure_cursor_visible(b);

    // 逐行输出，避免长文件填满原来的固定大小整屏缓冲区。
    for (int i = 0; i < rows; i++) {
        POS position = {b->position.row + i, b->position.col};
        char command[64];
        int n = mov_cur(position, command, 0, sizeof(command));
        write(STDOUT_FILENO, command, n);
        write(STDOUT_FILENO, "\033[K", 3);

        size_t row = (size_t)b->top + i;
        size_t length = get_line_length(b, row);
        size_t column_offset = (size_t)b->left_col;
        if (length > column_offset) {
            size_t visible = length - column_offset;
            if (visible > (size_t)cols) visible = (size_t)cols;
            size_t offset = b->line_offsets[row] + column_offset;
            char text[256];
            while (visible) {
                size_t count = visible > sizeof(text) ? sizeof(text) : visible;
                count = gap_buffer_read(&b->data, offset, text, count);
                if (count == 0) break;
                write(STDOUT_FILENO, text, count);
                offset += count;
                visible -= count;
            }
        }
    }

    POS start = {b->position.row + rows, b->position.col};
    if (start.row <= (unsigned int)get_terminal_height()) {
        char command[128];
        int n = mov_cur(start, command, 0, sizeof(command));
        n = set_bg(command, n, sizeof(command), config.state_bar_bg);
        n = set_fg(command, n, sizeof(command), config.state_bar_txt);
        write(STDOUT_FILENO, command, n);
        char spaces[256];
        memset(spaces, ' ', sizeof(spaces));
        for (int remaining = cols; remaining > 0;) {
            int count = remaining > (int)sizeof(spaces) ? (int)sizeof(spaces) : remaining;
            write(STDOUT_FILENO, spaces, count);
            remaining -= count;
        }
        write(STDOUT_FILENO, "\033[0m", 4);
    }
}
