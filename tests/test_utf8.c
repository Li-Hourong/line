#include "editor/buffer_input.h"
#include <assert.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>

static void load(Buffer *b, const char *text) {
    buffer_init(b);
    assert(gap_buffer_insert(&b->data, 0, text, strlen(text)) == 0);
    assert(buffer_reindex(b) == 0);
}

static void expect_text(Buffer *b, const char *expected) {
    char text[1024];
    size_t count = gap_buffer_read(&b->data, 0, text, sizeof(text));
    assert(count == strlen(expected) && memcmp(text, expected, count) == 0);
}

int main(void) {
    assert(setlocale(LC_CTYPE, "C.UTF-8"));
    Buffer b;
    load(&b, "A中文，B");
    const int offsets[] = {0, 1, 4, 7, 10, 11};
    const int columns[] = {0, 1, 3, 5, 7, 8};
    for (int i = 1; i < 6; i++) {
        handle_buffer_key(KEY_RIGHT, &b);
        assert(b.actual_cur_pos.col == offsets[i]);
        assert(get_display_col(&b, 0, offsets[i]) == columns[i]);
    }
    for (int i = 4; i >= 0; i--) {
        handle_buffer_key(KEY_LEFT, &b);
        assert(b.actual_cur_pos.col == offsets[i]);
        assert(buffer_cursor_position(&b).col == (unsigned int)columns[i] + 1);
    }
    handle_buffer_key(KEY_END, &b);
    assert(b.actual_cur_pos.col == 11 && buffer_cursor_position(&b).col == 9);
    // 字符跨 gap 时解码和边界计算仍然相同。
    for (size_t pos = 0; pos <= b.length; pos++) {
        assert(gap_buffer_move(&b.data, pos) == 0);
        assert(get_display_col(&b, 0, 11) == 8);
        assert(buffer_next_char(&b, 1) == 4);
        assert(buffer_prev_char(&b, 4) == 1);
    }
    handle_buffer_key(KEY_HOME, &b);
    handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_DELETE, &b);
    expect_text(&b, "A文，B");
    handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_BACKSPACE, &b);
    expect_text(&b, "A，B");
    assert(b.actual_cur_pos.col == 1);
    buffer_free(&b);

    load(&b, "abcd\n中文\nabcdef");
    for (int i = 0; i < 2; i++) handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.cur_pos.col == 2 && b.actual_cur_pos.col == 0);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.actual_cur_pos.col == 2);
    buffer_free(&b);

    load(&b, "中\r\n文");
    handle_buffer_key(KEY_DOWN, &b);
    handle_buffer_key(KEY_BACKSPACE, &b);
    expect_text(&b, "中文");
    assert(b.actual_cur_pos.col == 3);
    buffer_free(&b);

    load(&b, "");
    const char *input = "中文，😀é";
    for (const unsigned char *p = (const unsigned char *)input; *p; p++)
        handle_buffer_key((Key)*p, &b);
    expect_text(&b, input);
    handle_buffer_key(KEY_BACKSPACE, &b); expect_text(&b, "中文，😀");
    handle_buffer_key(KEY_BACKSPACE, &b); expect_text(&b, "中文，");
    buffer_free(&b);

    load(&b, "\xff\x80X");
    for (int i = 1; i <= 3; i++) {
        handle_buffer_key(KEY_RIGHT, &b);
        assert(b.actual_cur_pos.col == i);
    }
    buffer_free(&b);

    load(&b, "");
    for (int i = 0; i < 100; i++)
        assert(gap_buffer_insert(&b.data, gap_buffer_length(&b.data), "中", 3) == 0);
    assert(buffer_reindex(&b) == 0);
    handle_buffer_key(KEY_END, &b);
    assert(b.actual_cur_pos.col == 300 && get_display_col(&b, 0, 300) == 200);
    assert(b.left_col == 121 && buffer_cursor_position(&b).col == 80);
    render_buffer(&b);
    handle_buffer_key(KEY_HOME, &b);
    assert(b.left_col == 0 && buffer_cursor_position(&b).col == 1);
    buffer_free(&b);
    return 0;
}
