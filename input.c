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

void handle_key(Key k, Buffer *buffer) {
    if (buffer == NULL || k == KEY_NONE) return;

    switch (k) {
        case KEY_UP:
            if (buffer->cursor_row > 1) buffer->cursor_row--;
            break;
        case KEY_DOWN:
            if (buffer->cursor_row < INT_MAX &&
                (size_t)buffer->cursor_row < buffer->line_count)
                buffer->cursor_row++;
            break;
        case KEY_LEFT:
            if (buffer->cursor_col > 1) {
                if(buffer->cursor_col <= get_line_length(buffer, buffer->cursor_row))
                    buffer->cursor_col--;
                else buffer->cursor_col = get_line_length(buffer, buffer->cursor_row);
            }
            else if (buffer->cursor_col == 1 && buffer->cursor_row>1) {
                buffer->cursor_row--;
                buffer->cursor_col = get_line_length(buffer, buffer->cursor_row);
            }
            break;
        case KEY_RIGHT:
            if (buffer->cursor_col < INT_MAX &&
                (size_t)buffer->cursor_col <= get_line_length(buffer, buffer->cursor_row))
                buffer->cursor_col++;
            else if (buffer->cursor_col < INT_MAX && 
                (size_t)buffer->cursor_col > get_line_length(buffer, buffer->cursor_row) &&
                buffer->cursor_row < buffer->line_count
            ) {
                buffer->cursor_col = 1;
                buffer->cursor_row++;
            }
            break;
        case KEY_HOME:
            buffer->cursor_col = 1;
            break;
        case KEY_END: {
            size_t length = get_line_length(buffer, buffer->cursor_row);
            buffer->cursor_col = length < INT_MAX ? (int)length + 1 : INT_MAX;
            break;
        }
        default:
            return;
    }

    // 上下移动到短行时，停在该行末尾；空文件保持 (1, 1)。
    size_t length = get_line_length(buffer, buffer->cursor_row);
    //if ((size_t)(buffer->cursor_col - 1) > length)
    //    buffer->cursor_col = (int)length + 1;

    int old_top = buffer->top;
    int old_left = buffer->left_col;
    ensure_cursor_visible(buffer);
    if (old_top != buffer->top || old_left != buffer->left_col)
        render_buffer(buffer);

    POS position = buffer->position;
    if ((size_t)(buffer->cursor_col - 1) > length) {
        position.col += (int)length + 1 - buffer->left_col;
    } else {
        position.col += buffer->cursor_col - buffer->left_col;
    }
    position.row += buffer->cursor_row - buffer->top;
    char output[64];
    int n = mov_cur(position, output, 0, sizeof(output));
    if (n > 0 && (size_t)n < sizeof(output))
        write(STDOUT_FILENO, output, n);
}
