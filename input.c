#include "input.h"
#include "buffer.h"
#include "sk_tui.h"
#include <poll.h>
#include <unistd.h>
#include <limits.h>

// 调用前需关闭终端的 ICANON 和 ECHO。超时也让主循环有机会处理信号。
#define KEY_TIMEOUT_MS 100

Key get_key(void) {
    enum { INITIAL, ESCAPE, CSI, SS3, IGNORE_CSI };
    static int state = INITIAL;

    // 限制单次消费量，避免持续的无效输入占住主循环。
    for (int i = 0; i < 32; i++) {
        struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
        int ready = poll(&input, 1, KEY_TIMEOUT_MS);
        if (ready <= 0) {
            // 包括 EINTR：返回主循环处理退出/重绘；丢弃未完成序列。
            state = INITIAL;
            return KEY_NONE;
        }
        if (!(input.revents & POLLIN)) {
            state = INITIAL;
            return KEY_NONE;
        }

        unsigned char ch;
        if (read(STDIN_FILENO, &ch, 1) != 1) {
            state = INITIAL;
            return KEY_NONE;
        }

        if (ch == '\033') {
            state = ESCAPE;
            continue;
        }
        if (state == INITIAL) return KEY_NONE;

        if (state == ESCAPE) {
            if (ch == '[') state = CSI;
            else if (ch == 'O') state = SS3;
            else {
                state = INITIAL;
                return KEY_NONE;
            }
            continue;
        }

        // 带参数的 CSI（例如功能键或修饰方向键）暂不支持，消费至结束字节。
        if ((state == CSI || state == IGNORE_CSI) && ch >= 0x20 && ch <= 0x3f) {
            state = IGNORE_CSI;
            continue;
        }
        int previous_state = state;
        state = INITIAL;
        if (previous_state == IGNORE_CSI) return KEY_NONE;

        switch (ch) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            case 'H': return KEY_HOME;
            case 'F': return KEY_END;
            default: return KEY_NONE;
        }
    }
    return KEY_NONE;
}

void handle_key(Key k, Buffer* buffer) {
    if (buffer == NULL || k == KEY_NONE) return;

    switch (k) {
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
        default:
            return;
    }

    check_cur(buffer);

    int old_top = buffer->top;
    int old_left = buffer->left_col;
    ensure_cursor_visible(buffer);
    if (old_top != buffer->top || old_left != buffer->left_col)
        render_buffer(buffer);

    POS position = buffer->position;
    position.col += buffer->actual_cur_pos.col - buffer->left_col;
    position.row += buffer->actual_cur_pos.row - buffer->top;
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
    b->actual_cur_pos = b->cur_pos;
    end = line_end(b, b->cur_pos.row);
    if (b->actual_cur_pos.col > end) b->actual_cur_pos.col = end;
}
