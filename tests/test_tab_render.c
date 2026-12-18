#include "editor/buffer_input.h"
#include "config.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    Buffer b;
    buffer_init(&b);
    const char text[] = "\tab\tc\r\nx";
    assert(gap_buffer_insert(&b.data, 0, text, sizeof(text) - 1) == 0);
    assert(buffer_reindex(&b) == 0);
    assert(get_line_length(&b, 0) == 5);
    assert(get_display_col(&b, 0, 0) == 0);
    assert(get_display_col(&b, 0, 1) == config.tab_space);
    handle_buffer_key(KEY_END, &b);
    int stop = config.tab_space > 0 ? config.tab_space : 1;
    int expected = stop + 2;
    expected += stop - expected % stop;
    expected++;
    assert(b.actual_cur_pos.col == 5 && get_display_col(&b, 0, 5) == expected);
    assert(buffer_cursor_position(&b).col == (unsigned int)expected + 1);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.cur_pos.col == 5 && b.actual_cur_pos.col == 1);
    handle_buffer_key(KEY_UP, &b);
    assert(b.actual_cur_pos.col == 5);
    handle_buffer_key(KEY_HOME, &b);
    handle_buffer_key(KEY_RIGHT, &b); // 越过一个 Tab，编辑位置仍是一个字节偏移。
    assert(b.actual_cur_pos.col == 1);
    handle_buffer_key((Key)'X', &b);
    assert(gap_buffer_get(&b.data, 0) == '\t' && gap_buffer_get(&b.data, 1) == 'X');
    buffer_free(&b);

    if (argc < 2) return 0;
    buffer_init(&b);
    assert(buffer_open(&b, argv[1]) == 0);
    for (size_t row = 0; row < b.line_count; row++) {
        assert(row <= INT_MAX);
        b.cur_pos = (Offset){(int)row, 0};
        b.actual_cur_pos = b.cur_pos;
        handle_buffer_key(KEY_END, &b);
        size_t length = get_line_length(&b, row);
        int display = 0;
        for (size_t i = 0; i < length; i++) {
            unsigned char ch = gap_buffer_get(&b.data, b.line_offsets[row] + i);
            display += ch == '\t' ? stop - display % stop : 1;
        }
        assert(b.actual_cur_pos.row == (int)row && (size_t)b.actual_cur_pos.col == length);
        assert(get_display_col(&b, row, length) == display);
        POS position = buffer_cursor_position(&b);
        assert(position.col == (unsigned int)(display - b.left_col + 1));
        assert(position.col >= 1 && position.col <= 80);
        assert(position.row >= 1 && position.row <= 22);
    }
    buffer_free(&b);
    return 0;
}
