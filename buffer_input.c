#include "buffer_input.h"
#include "buffer.h"
#include "sk_tui.h"
#include "config.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>

// 根据逻辑字节偏移更新光标；编辑后不保留旧的目标列。
static void cursor_at_offset(Buffer *b, size_t position) {
    size_t row = 0;
    while (row + 1 < b->line_count && b->line_offsets[row + 1] <= position) row++;
    size_t col = b->line_count ? position - b->line_offsets[row] : 0;
    b->cur_pos.row = row > INT_MAX ? INT_MAX : (int)row;
    b->cur_pos.col = col > INT_MAX ? INT_MAX : (int)col;
    b->actual_cur_pos = b->cur_pos;
}

// 返回 1 表示文本已修改，0 表示边界处无操作，-1 表示失败。
static int edit_text(Key key, Buffer *b) {
    size_t position = b->line_count
        ? b->line_offsets[b->actual_cur_pos.row] + b->actual_cur_pos.col : 0;
    size_t count = 0;
    int inserting = key != KEY_BACKSPACE && key != KEY_DELETE;
    char bytes[4];
    if (inserting) {
        if (key == KEY_TAB) {
            if (config.tab_space <= 0) return 0;
            count = (size_t)config.tab_space;
            if (count > (size_t)(INT_MAX - b->actual_cur_pos.col)) return -1;
            char *spaces = malloc(count);
            if (spaces == NULL) return -1;
            memset(spaces, ' ', count);
            int result = gap_buffer_insert(&b->data, position, spaces, count);
            free(spaces);
            if (result != 0) return -1;
        } else {
            bytes[0] = key == KEY_ENTER ? '\n' : (char)key;
            count = 1;
            if (gap_buffer_insert(&b->data, position, bytes, count) != 0) return -1;
        }
    } else {
        if (key == KEY_BACKSPACE) {
            if (position == 0) return 0;
            count = 1;
            // 行首退格时完整删除上一行的 LF 或 CRLF。
            if (b->actual_cur_pos.col == 0 && b->actual_cur_pos.row > 0) {
                size_t row = (size_t)b->actual_cur_pos.row - 1;
                size_t end = b->line_offsets[row] + get_line_length(b, row);
                count = position - end;
            } else count = position - buffer_prev_char(b, position);
            position -= count;
        } else {
            if (position == b->length) return 0;
            count = buffer_next_char(b, position) - position;
            if (gap_buffer_get(&b->data, position) == '\r' &&
                position + 1 < b->length && gap_buffer_get(&b->data, position + 1) == '\n')
                count = 2;
        }
        if (count > sizeof(bytes)) return -1;
        gap_buffer_read(&b->data, position, bytes, count);
        if (gap_buffer_erase(&b->data, position, count) != 0) return -1;
    }

    if (buffer_reindex(b) != 0) {
        // 索引分配失败时回滚文本；删除留下的 gap 足以容纳原字节，无需扩容。
        if (inserting) gap_buffer_erase(&b->data, position, count);
        else gap_buffer_insert(&b->data, position, bytes, count);
        return -1;
    }
    cursor_at_offset(b, position + (inserting ? count : 0));
    return 1;
}

void handle_buffer_key(Key k, Buffer* buffer) {
    if (buffer == NULL || k == KEY_NONE) return;

    int old_row = buffer->actual_cur_pos.row;
    int edited = 0;
    switch (k) {
        case KEY_SAVE:
            if (buffer_save(buffer) != 0) write(STDOUT_FILENO, "\a", 1);
            return;
        case KEY_UP:
            buffer->cur_pos.row--;
        break;
        case KEY_DOWN:
            if (buffer->cur_pos.row < INT_MAX) buffer->cur_pos.row++;
        break;
        case KEY_LEFT:
            buffer->cur_pos.col = buffer->actual_cur_pos.col - 1;
        break;
        case KEY_RIGHT:
            buffer->cur_pos.col = buffer->actual_cur_pos.col;
            if (buffer->cur_pos.col < INT_MAX) buffer->cur_pos.col++;
        break;
        case KEY_HOME:
            buffer->cur_pos.col = 0;
            break;
        case KEY_END: {
            size_t length = get_line_length(buffer, buffer->actual_cur_pos.row);
            buffer->cur_pos.col = length < INT_MAX ? (int)length : INT_MAX;
            break;
        }
        case KEY_ENTER:
        case KEY_BACKSPACE:
        case KEY_DELETE:
        case KEY_TAB:
            edited = edit_text(k, buffer);
            if (edited == 0) return;
            break;
        default:
            if ((int)k < 32 || (int)k > 255 || (int)k == 127) return;
            edited = edit_text(k, buffer);
            break;
    }
    if (edited < 0) {
        write(STDOUT_FILENO, "\a", 1);
        return;
    }
    if (edited > 0) buffer->modified = 1;

    check_cur(buffer);

    int old_top = buffer->top;
    int old_left = buffer->left_col;
    ensure_cursor_visible(buffer);
    if (edited || old_row != buffer->actual_cur_pos.row ||
        old_top != buffer->top || old_left != buffer->left_col)
        render_buffer(buffer);

    POS position = buffer_cursor_position(buffer);
    char output[64];
    int n = mov_cur(position, output, 0, sizeof(output));
    if (n > 0 && (size_t)n < sizeof(output))
        write(STDOUT_FILENO, output, n);
}

static int line_end(const Buffer *b, int row) {
    size_t length = get_line_length(b, (size_t)row);
    return length > INT_MAX ? INT_MAX : (int)length;
}

void check_cur(Buffer* b) {
    if (b == NULL) return;
    if (b->line_count == 0) {
        b->cur_pos = (Offset){0, 0};
        b->actual_cur_pos = b->cur_pos;
        return;
    }

    // actual_cur_pos 仍是移动前的位置，用它判断本次是否改变了行。
    int row_changed = b->cur_pos.row != b->actual_cur_pos.row;
    size_t last = b->line_count - 1;
    int last_row = last > INT_MAX ? INT_MAX : (int)last;
    if (b->cur_pos.row < 0) b->cur_pos.row = 0;
    if (b->cur_pos.row > last_row) b->cur_pos.row = last_row;

    int end = line_end(b, b->cur_pos.row);
    if (!row_changed) {
        // 水平移动越过行首/行尾时跨行；文件首尾则停住。
        if (b->cur_pos.col < 0) {
            if (b->cur_pos.row > 0) {
                b->cur_pos.row--;
                b->cur_pos.col = line_end(b, b->cur_pos.row);
            } else {
                b->cur_pos.col = 0;
            }
        } else if (b->cur_pos.col > end) {
            if (b->cur_pos.row < last_row) {
                b->cur_pos.row++;
                b->cur_pos.col = 0;
            } else {
                b->cur_pos.col = end;
            }
        }
    } else if (b->cur_pos.col < 0) {
        b->cur_pos.col = 0;
    }

    // 垂直移动只限制实际位置，保留 cur_pos.col 供回到长行时恢复。
    if (!row_changed) {
        int forward = b->cur_pos.row == b->actual_cur_pos.row &&
                      b->cur_pos.col > b->actual_cur_pos.col;
        b->cur_pos.col = buffer_align_col(b, b->cur_pos.row, b->cur_pos.col, forward);
    }
    b->actual_cur_pos = b->cur_pos;
    end = line_end(b, b->cur_pos.row);
    if (b->actual_cur_pos.col > end) b->actual_cur_pos.col = end;
    b->actual_cur_pos.col = buffer_align_col(b, b->actual_cur_pos.row, b->actual_cur_pos.col, 0);
}
