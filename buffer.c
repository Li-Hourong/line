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
    buffer->data = NULL;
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
    free(buffer->data);
    free(buffer->line_offsets);
    buffer_init(buffer);
}

int buffer_open(Buffer* buffer, const char* filename) {
    FILE *fp = fopen(filename, "rb");
    if (fp == NULL) {
        return -1;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }

    long file_size = ftell(fp);
    if (file_size < 0) {
        fclose(fp);
        return -1;
    }

    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }

    char *data = malloc((size_t)file_size + 1);
    if (data == NULL) {
        fclose(fp);
        return -1;
    }

    size_t bytes_read = fread(data, 1, (size_t)file_size, fp);
    if (bytes_read != (size_t)file_size) {
        free(data);
        fclose(fp);
        return -1;
    }

    data[bytes_read] = '\0';
    fclose(fp);

    char* filename_copy = copy_string(filename);
    if (filename_copy == NULL) {
        free(data);
        return -1;
    }

    // 先统计换行数，再分配起始偏移和末尾哨兵需要的空间。
    size_t newline_count = 0;
    for (size_t i = 0; i < bytes_read; i++) {
        if (data[i] == '\n') newline_count++;
    }
    if (newline_count >= SIZE_MAX / sizeof(size_t)) {
        free(filename_copy);
        free(data);
        return -1;
    }
    size_t *line_offsets = malloc((newline_count + 1) * sizeof(*line_offsets));
    if (line_offsets == NULL) {
        free(filename_copy);
        free(data);
        return -1;
    }
    line_offsets[0] = 0;
    size_t line = 1;
    for (size_t i = 0; i < bytes_read; i++) {
        if (data[i] == '\n') {
            line_offsets[line++] = i + 1;
        }
    }

    free(buffer->filename);
    free(buffer->data);
    free(buffer->line_offsets);
    buffer->filename = filename_copy;
    buffer->data = data;
    buffer->length = bytes_read;
    buffer->line_offsets = line_offsets;
    buffer->line_count = newline_count;

    // 最后一行没有 '\n' 结尾时，也要算一行
    if (bytes_read > 0 && data[bytes_read - 1] != '\n') {
        buffer->line_count++;
    }

    // 重置视口和光标
    buffer->top = 0;
    buffer->left_col = 0;
    buffer->cur_pos.row = 0;
    buffer->cur_pos.col = 0;
    buffer->actual_cur_pos.row = 0;
    buffer->actual_cur_pos.col = 0;
    return 0;
}

// 行长度不包括 LF 或 CRLF，光标可以停在最后一个字符之后。
size_t get_line_length(const Buffer* b, size_t row) {
    if (row >= b->line_count) return 0;
    size_t start = b->line_offsets[row];
    size_t end = row + 1 < b->line_count ? b->line_offsets[row + 1] : b->length;
    if (end > start && b->data[end - 1] == '\n') {
        end--;
        if (end > start && b->data[end - 1] == '\r') end--;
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
            write(STDOUT_FILENO, b->data + b->line_offsets[row] + column_offset, visible);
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
