#define _POSIX_C_SOURCE 200809L
#include "buffer.h"
#include "config.h"
#include "sk_tui.h"
#include <unistd.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <limits.h>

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
    buffer->modified = 0;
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

int buffer_save(Buffer* buffer) {
    if (buffer == NULL || buffer->filename == NULL || buffer->filename[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    const char *filename = buffer->filename;
    const char *basename = strrchr(filename, '/');
    basename = basename ? basename + 1 : filename;
    if (*basename == '\0') {
        errno = EINVAL;
        return -1;
    }
    size_t length = strlen(filename);
    if (length > SIZE_MAX - 2) {
        errno = ENAMETOOLONG;
        return -1;
    }
    size_t prefix_length = (size_t)(basename - filename);
    char *temporary = malloc(length + 2);
    char *directory = prefix_length ? strndup(filename, prefix_length) : strdup(".");
    if (temporary == NULL || directory == NULL) {
        free(temporary);
        free(directory);
        return -1;
    }
    memcpy(temporary, filename, prefix_length);
    temporary[prefix_length] = '~';
    memcpy(temporary + prefix_length + 1, basename, length - prefix_length + 1);

    int result = -1;
    int owns_temporary = 0;
    FILE *fp = NULL;
    int directory_fd = open(directory, O_RDONLY | O_DIRECTORY);
    if (directory_fd == -1) goto done;

    struct stat original;
    int exists = lstat(filename, &original) == 0;
    if (!exists && errno != ENOENT) goto done;
    // 不隐式替换符号链接或其他非普通文件。
    if (exists && !S_ISREG(original.st_mode)) {
        errno = S_ISLNK(original.st_mode) ? ELOOP : EINVAL;
        goto done;
    }
    int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, exists ? 0600 : 0666);
    if (fd == -1) goto done;
    owns_temporary = 1;
    fp = fdopen(fd, "wb");
    if (fp == NULL) {
        int error = errno;
        close(fd);
        errno = error;
        goto done;
    }

    const GapBuffer *data = &buffer->data;
    size_t prefix = data->gap_start;
    size_t suffix = data->capacity - data->gap_end;
    if (prefix && fwrite(data->data, 1, prefix, fp) != prefix) goto done;
    if (suffix && fwrite(data->data + data->gap_end, 1, suffix, fp) != suffix) goto done;
    if (fflush(fp) != 0) goto done;
    if (exists && fchmod(fd, original.st_mode & 0777) != 0) goto done;
    if (fsync(fd) != 0) goto done;
    FILE *closing = fp;
    fp = NULL;
    if (fclose(closing) != 0) goto done;
    if (rename(temporary, filename) != 0) goto done;
    owns_temporary = 0;
    // 同步目录项，使替换操作也具有断电持久性。
    if (fsync(directory_fd) != 0) goto done;

    buffer->modified = 0;
    result = 0;

done: {
        int error = errno;
        if (fp != NULL) fclose(fp);
        if (owns_temporary) unlink(temporary);
        if (directory_fd != -1) close(directory_fd);
        free(directory);
        free(temporary);
        errno = error;
    }
    return result;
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

static size_t tab_width(size_t column) {
    size_t stop = config.tab_space > 0 ? (size_t)config.tab_space : 1;
    return stop - column % stop;
}

int get_display_col(const Buffer *b, size_t row, size_t byte_col) {
    size_t length = get_line_length(b, row);
    if (byte_col > length) byte_col = length;
    size_t column = 0;
    for (size_t i = 0; i < byte_col; i++) {
        unsigned char ch = gap_buffer_get(&b->data, b->line_offsets[row] + i);
        size_t width = ch == '\t' ? tab_width(column) : 1;
        if (width > INT_MAX - column) return INT_MAX;
        column += width;
    }
    return (int)column;
}

POS buffer_cursor_position(const Buffer *b) {
    POS position = b->position;
    position.row += b->actual_cur_pos.row - b->top;
    position.col += get_display_col(b, b->actual_cur_pos.row, b->actual_cur_pos.col) - b->left_col;
    return position;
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
    int column = get_display_col(b, b->actual_cur_pos.row, b->actual_cur_pos.col);
    if (column < b->left_col) b->left_col = column;
    if (column - b->left_col >= cols) b->left_col = column - cols + 1;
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
        size_t left = (size_t)b->left_col;
        size_t right = left + (size_t)cols;
        size_t column = 0, used = 0;
        char text[256];
        for (size_t j = 0; j < length && column < right; j++) {
            unsigned char ch = gap_buffer_get(&b->data, b->line_offsets[row] + j);
            size_t next = column + (ch == '\t' ? tab_width(column) : 1);
            // 视口可能从一个 Tab 的中间开始，只输出可见的空格。
            size_t begin = column < left ? left : column;
            size_t end = next > right ? right : next;
            for (size_t cell = begin; cell < end; cell++) {
                text[used++] = ch == '\t' ? ' ' : (char)ch;
                if (used == sizeof(text)) {
                    write(STDOUT_FILENO, text, used);
                    used = 0;
                }
            }
            column = next;
        }
        if (used) write(STDOUT_FILENO, text, used);
    }

}
