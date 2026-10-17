#include "buffer.h"
#include "sk_tui.h"
#include <unistd.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static char* copy_string(const char *s) {
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, s, len + 1);
    return copy;
}

void buffer_init(Buffer *buffer) {
    buffer->filename = NULL;
    buffer->data = NULL;
    buffer->line_offsets = NULL;
    buffer->length = 0;
    buffer->cursor_col = 0;
    buffer->cursor_row = 0;
    buffer->line_count = 0;
    buffer->top = 0;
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

int buffer_open(Buffer *buffer, const char *filename) {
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
    buffer->cursor_row = 0;
    buffer->cursor_col = 0;
    return 0;
}

// 从 data 里取出第 line 行的起始指针和长度
// 返回该行长度；若行号越界返回 -1
static int get_line(const Buffer *b, int line, const char **start) {
    if (line < 0 || (size_t)line >= b->line_count) return -1;
    *start = b->data + b->line_offsets[line];
    size_t end = (line + 1 < (int)b->line_count)
               ? b->line_offsets[line + 1] - 1   // 减掉 '\n'
               : b->length;
    return (int)(end - b->line_offsets[line]);
}

void buffer_resize(Buffer* buf, Size s) {
    buf->size = s;
}


void render_buffer(Buffer* b) {
    int t_height = get_terminal_height()-1;
    int t_width = get_terminal_width();

    int edit_rows = t_height*(b->size.height)-1;   // 最后两行留给状态栏/命令行
    int edit_cols = t_width*(b->size.width);   // 最后两行留给状态栏/命令行


    char buf[8192];
    int n = 0;

    for (int i = 0; i < edit_rows; i++) {
        int file_line = b->top + i;
        const char *p;
        int len = get_line(b, file_line, &p);

        // 定位到屏幕第 i+1 行第 1 列
        n += snprintf(buf + n, sizeof(buf) - n, "\033[%d;1H", i + 1);

        if (len < 0) {
            // 文件没有这一行：清空整行
            n += snprintf(buf + n, sizeof(buf) - n, "\033[K");
        } else {
            // 输出该行内容
            if (len > (int)sizeof(buf) - n - 16) len = (int)sizeof(buf) - n - 16;
            memcpy(buf + n, p, len);
            n += len;
            n += snprintf(buf + n, sizeof(buf) - n, "\033[K");  // 擦掉行尾
        }
    }
    POS start = {edit_rows, 0};
    POS end = {edit_rows, edit_cols};
    Color bg = {0xBC, 0xFF, 0x55};
    Color fg = {0, 0, 0};

    n = set_bg(buf, n, 8192, bg);
    n = set_fg(buf, n, 8192, fg);
    n = fill_bar(start, end, buf, n, 8192);
    //n = fill_text(start, char *text, int text_len, char *buf, n, 8192);
    n = reset_color(buf, n, 8192);

    write(STDOUT_FILENO, buf, n);
}

