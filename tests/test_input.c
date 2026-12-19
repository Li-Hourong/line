#define _POSIX_C_SOURCE 200809L
#include "editor/buffer_input.h"
#include "config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

static void expect(Buffer *b, const char *text, int row, int col) {
    char copy[1024];
    size_t length = strlen(text);
    assert(b->length == length && gap_buffer_length(&b->data) == length);
    assert(gap_buffer_read(&b->data, 0, copy, sizeof(copy)) == length);
    assert(memcmp(copy, text, length) == 0);
    assert(b->cur_pos.row == row && b->cur_pos.col == col);
    assert(b->actual_cur_pos.row == row && b->actual_cur_pos.col == col);
}

static void type(Buffer *b, const char *text) {
    for (; *text; text++) handle_buffer_key((Key)(unsigned char)*text, b);
}

static void test_editing(void) {
    Buffer b;
    buffer_init(&b);
    handle_buffer_key(KEY_BACKSPACE, &b);
    handle_buffer_key(KEY_DELETE, &b);
    expect(&b, "", 0, 0);
    type(&b, "ac");
    handle_buffer_key(KEY_LEFT, &b);
    type(&b, "b");
    expect(&b, "abc", 0, 2);
    handle_buffer_key(KEY_ENTER, &b);
    expect(&b, "ab\nc", 1, 0);
    handle_buffer_key(KEY_BACKSPACE, &b);
    expect(&b, "abc", 0, 2);
    handle_buffer_key(KEY_HOME, &b);
    handle_buffer_key(KEY_DELETE, &b);
    expect(&b, "bc", 0, 0);
    handle_buffer_key(KEY_END, &b);
    handle_buffer_key(KEY_ENTER, &b);
    expect(&b, "bc\n", 1, 0);
    assert(b.line_count == 2);
    handle_buffer_key(KEY_ENTER, &b);
    type(&b, "def");
    expect(&b, "bc\n\ndef", 2, 3);
    handle_buffer_key(KEY_UP, &b);
    assert(b.cur_pos.col == 3 && b.actual_cur_pos.col == 0);
    type(&b, "X"); // 在实际位置编辑，不使用短行上保留的目标列。
    expect(&b, "bc\nX\ndef", 1, 1);
    handle_buffer_key(KEY_DELETE, &b);
    expect(&b, "bc\nXdef", 1, 1);
    handle_buffer_key(KEY_HOME, &b);
    handle_buffer_key(KEY_BACKSPACE, &b);
    expect(&b, "bcXdef", 0, 2);
    handle_buffer_key(KEY_HOME, &b);
    for (int i = 0; i < 6; i++) handle_buffer_key(KEY_DELETE, &b);
    expect(&b, "", 0, 0);
    buffer_free(&b);

    buffer_init(&b);
    assert(gap_buffer_insert(&b.data, 0, "\nabcdef", 7) == 0);
    assert(buffer_reindex(&b) == 0);
    handle_buffer_key(KEY_DOWN, &b);
    for (int i = 0; i < 5; i++) handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_UP, &b);
    handle_buffer_key(KEY_BACKSPACE, &b); // 文件开头无操作，不应使目标列触发跨行。
    assert(b.cur_pos.row == 0 && b.cur_pos.col == 5 && b.actual_cur_pos.col == 0);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.actual_cur_pos.col == 5);
    buffer_free(&b);

    buffer_init(&b);
    assert(gap_buffer_insert(&b.data, 0, "ab\r\ncd", 6) == 0);
    assert(buffer_reindex(&b) == 0);
    handle_buffer_key(KEY_DOWN, &b);
    handle_buffer_key(KEY_BACKSPACE, &b);
    expect(&b, "abcd", 0, 2);
    buffer_free(&b);
    buffer_init(&b);
    assert(gap_buffer_insert(&b.data, 0, "ab\r\ncd", 6) == 0);
    assert(buffer_reindex(&b) == 0);
    handle_buffer_key(KEY_END, &b);
    handle_buffer_key(KEY_DELETE, &b);
    expect(&b, "abcd", 0, 2);
    buffer_free(&b);

    buffer_init(&b);
    for (int i = 0; i < 200; i++) type(&b, "x");
    assert(b.length == 200 && b.actual_cur_pos.col == 200 && b.left_col > 0);
    for (int i = 0; i < 200; i++) handle_buffer_key(KEY_BACKSPACE, &b);
    expect(&b, "", 0, 0);
    assert(b.left_col == 0);
    buffer_free(&b);
}

static void test_keys(void) {
    const char input[] = "中a Z\t\r\n\177\b\033[3~\033[A\033OD\033[1~\033[4~\033[1;5A\023";
    const Key expected[] = {
        (Key)0xe4, (Key)0xb8, (Key)0xad, (Key)'a', (Key)' ', (Key)'Z', KEY_TAB, KEY_ENTER, KEY_ENTER,
        KEY_BACKSPACE, KEY_BACKSPACE, KEY_DELETE, KEY_UP, KEY_LEFT,
        KEY_HOME, KEY_END, KEY_CTRL_UP, KEY_CTRL('S')
    };
    KeyDecoder decoder = {0};
    size_t count = 0, offset = 0;
    for (size_t i = 0; i < sizeof(input) - 1; i++) {
        KeyEvent event = key_decoder_feed(&decoder, (unsigned char)input[i]);
        if (event.key == KEY_NONE) continue;
        assert(count < sizeof(expected) / sizeof(*expected));
        assert(event.key == expected[count++]);
        assert(event.length == i + 1 - offset);
        assert(!memcmp(event.bytes, input + offset, event.length));
        offset += event.length;
    }
    assert(count == sizeof(expected) / sizeof(*expected));
    assert(offset == sizeof(input) - 1);
    assert(key_decoder_timeout(&decoder).key == KEY_NONE);
}

static void test_tab(void) {
    Buffer b;
    buffer_init(&b);
    type(&b, "ab");
    handle_buffer_key(KEY_LEFT, &b);
    handle_buffer_key(KEY_TAB, &b);
    assert(b.length == (size_t)config.tab_space + 2);
    assert(b.actual_cur_pos.col == config.tab_space + 1);
    assert(gap_buffer_get(&b.data, 0) == 'a');
    for (int i = 0; i < config.tab_space; i++)
        assert(gap_buffer_get(&b.data, (size_t)i + 1) == ' ');
    assert(gap_buffer_get(&b.data, b.length - 1) == 'b');
    handle_buffer_key(KEY_BACKSPACE, &b);
    assert(b.length == (size_t)config.tab_space + 1);
    buffer_free(&b);

    buffer_init(&b);
    handle_buffer_key(KEY_TAB, &b);
    assert(b.actual_cur_pos.col == config.tab_space);
    assert(b.length == (size_t)config.tab_space && b.line_count == 1);
    buffer_free(&b);
}

static void test_save_key(void) {
    char path[] = "/tmp/line-input-save-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0 && close(fd) == 0);
    Buffer b;
    buffer_init(&b);
    assert(buffer_open(&b, path) == 0);
    type(&b, "abcdef");
    handle_buffer_key(KEY_ENTER, &b);
    assert(b.modified == 1 && b.cur_pos.row == 1);
    handle_buffer_key(KEY_UP, &b);
    for (int i = 0; i < 5; i++) handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.cur_pos.col == 5 && b.actual_cur_pos.col == 0);
    handle_buffer_key(KEY_CTRL('S'), &b);
    assert(b.modified == 0);
    assert(b.cur_pos.row == 1 && b.cur_pos.col == 5 && b.actual_cur_pos.col == 0);
    FILE *file = fopen(path, "rb");
    assert(file);
    char text[16];
    assert(fread(text, 1, sizeof(text), file) == 7);
    assert(memcmp(text, "abcdef\n", 7) == 0);
    assert(fclose(file) == 0);
    assert(unlink(path) == 0);
    buffer_free(&b);

    buffer_init(&b);
    type(&b, "new");
    handle_buffer_key(KEY_CTRL('S'), &b); // 未命名缓冲区保存失败，保留修改和光标。
    assert(b.modified == 1 && b.actual_cur_pos.col == 3);
    buffer_free(&b);
}

int main(void) {
    test_keys();
    test_editing();
    test_tab();
    test_save_key();
    return 0;
}
