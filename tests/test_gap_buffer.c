#define _POSIX_C_SOURCE 200809L
#include "editor/gap_buffer.h"
#include "editor/buffer.h"
#include "editor/buffer_input.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void compare(const GapBuffer *gap, const char *text, size_t length) {
    assert(gap->gap_start <= gap->gap_end && gap->gap_end <= gap->capacity);
    assert(gap_buffer_length(gap) == length);
    char *copy = malloc(length + 1);
    assert(copy);
    assert(gap_buffer_read(gap, 0, copy, length + 1) == length);
    assert(memcmp(copy, text, length) == 0);
    for (size_t i = 0; i < length; i++)
        assert(gap_buffer_get(gap, i) == (unsigned char)text[i]);
    if (length) {
        size_t offset = length / 2;
        assert(gap_buffer_read(gap, offset, copy, length) == length - offset);
        assert(memcmp(copy, text + offset, length - offset) == 0);
    }
    free(copy);
}

static void test_storage(void) {
    GapBuffer gap;
    gap_buffer_init(&gap);
    assert(gap_buffer_move(&gap, 0) == 0);
    assert(gap_buffer_read(&gap, 0, NULL, 0) == 0);
    assert(gap_buffer_insert(&gap, 0, "hello world", 11) == 0);
    assert(gap_buffer_insert(&gap, 5, "!", 1) == 0);
    compare(&gap, "hello! world", 12);
    assert(gap_buffer_erase(&gap, 5, 1) == 0);
    compare(&gap, "hello world", 11);
    for (size_t i = 0; i <= 11; i++) {
        assert(gap_buffer_move(&gap, i) == 0);
        compare(&gap, "hello world", 11);
    }
    assert(gap_buffer_insert(&gap, 12, "x", 1) == -1);
    assert(gap_buffer_insert(&gap, 0, "x", SIZE_MAX) == -1);
    assert(gap_buffer_erase(&gap, 10, 2) == -1);
    compare(&gap, "hello world", 11);
    gap_buffer_free(&gap);

    // 用连续数组作参照，覆盖插入、删除、移动、扩容和任意二进制字节。
    char model[131072];
    size_t length = 0;
    srand(42);
    for (int step = 0; step < 4000; step++) {
        size_t position = (size_t)rand() % (length + 1);
        switch (rand() % 3) {
            case 0: {
                char text[128];
                size_t count = (size_t)rand() % sizeof(text);
                for (size_t i = 0; i < count; i++) text[i] = (char)rand();
                assert(length + count <= sizeof(model));
                memmove(model + position + count, model + position, length - position);
                memcpy(model + position, text, count);
                assert(gap_buffer_insert(&gap, position, text, count) == 0);
                length += count;
                break;
            }
            case 1: {
                size_t count = (size_t)rand() % (length - position + 1);
                assert(gap_buffer_erase(&gap, position, count) == 0);
                memmove(model + position, model + position + count, length - position - count);
                length -= count;
                break;
            }
            default:
                assert(gap_buffer_move(&gap, position) == 0);
                break;
        }
        compare(&gap, model, length);
    }
    assert(gap_buffer_erase(&gap, 0, length) == 0);
    compare(&gap, "", 0);
    gap_buffer_free(&gap);
    gap_buffer_free(&gap);
}

static void test_document(void) {
    char path[] = "/tmp/line-gap-test-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    FILE *file = fdopen(fd, "wb");
    assert(file);
    const char text[] = "abcdefghijklmnopqrst\r\n\nabcdefghijklmnop\n";
    assert(fwrite(text, 1, sizeof(text) - 1, file) == sizeof(text) - 1);
    assert(fclose(file) == 0);

    Buffer b;
    buffer_init(&b);
    assert(buffer_open(&b, path) == 0);
    assert(b.line_count == 4 && b.length == sizeof(text) - 1);
    // gap 放在行内、CRLF 中间、换行旁，逻辑行索引和渲染均保持一致。
    for (size_t i = 0; i <= b.length; i++) {
        assert(gap_buffer_move(&b.data, i) == 0);
        assert(get_line_length(&b, 0) == 20);
        assert(get_line_length(&b, 1) == 0);
        assert(get_line_length(&b, 2) == 16);
        render_buffer(&b);
    }
    for (int i = 0; i < 5; i++) handle_buffer_key(KEY_RIGHT, &b);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.cur_pos.col == 5 && b.actual_cur_pos.col == 0);
    handle_buffer_key(KEY_DOWN, &b);
    assert(b.actual_cur_pos.col == 5);

    assert(gap_buffer_insert(&b.data, 2, "X\n", 2) == 0);
    assert(buffer_reindex(&b) == 0);
    assert(b.line_count == 5 && get_line_length(&b, 0) == 3);
    assert(get_line_length(&b, 1) == 18);
    assert(gap_buffer_erase(&b.data, 2, 2) == 0);
    assert(buffer_reindex(&b) == 0);
    assert(b.line_count == 4 && get_line_length(&b, 0) == 20);
    compare(&b.data, text, sizeof(text) - 1);

    assert(unlink(path) == 0);
    assert(buffer_open(&b, path) == -1);
    compare(&b.data, text, sizeof(text) - 1);
    assert(gap_buffer_erase(&b.data, 0, b.length) == 0);
    assert(buffer_reindex(&b) == 0);
    assert(b.line_count == 0 && b.length == 0);
    render_buffer(&b);
    buffer_free(&b);
}

int main(void) {
    test_storage();
    test_document();
    return 0;
}
