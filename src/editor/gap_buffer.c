#include "gap_buffer.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void gap_buffer_init(GapBuffer *buffer) {
    *buffer = (GapBuffer){0};
}

void gap_buffer_free(GapBuffer *buffer) {
    free(buffer->data);
    gap_buffer_init(buffer);
}

size_t gap_buffer_length(const GapBuffer *buffer) {
    return buffer->capacity - (buffer->gap_end - buffer->gap_start);
}

static int reserve_gap(GapBuffer *buffer, size_t needed) {
    if (buffer->gap_end - buffer->gap_start >= needed) return 0;
    size_t length = gap_buffer_length(buffer);
    if (needed > SIZE_MAX - length) return -1;
    size_t required = length + needed;
    size_t capacity = buffer->capacity ? buffer->capacity : 64;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    char *data = malloc(capacity);
    if (data == NULL) return -1;
    size_t suffix = buffer->capacity - buffer->gap_end;
    size_t gap_end = capacity - suffix;
    if (buffer->gap_start)
        memcpy(data, buffer->data, buffer->gap_start);
    if (suffix)
        memcpy(data + gap_end, buffer->data + buffer->gap_end, suffix);
    free(buffer->data);
    buffer->data = data;
    buffer->capacity = capacity;
    buffer->gap_end = gap_end;
    return 0;
}

int gap_buffer_move(GapBuffer *buffer, size_t position) {
    if (position > gap_buffer_length(buffer)) return -1;
    if (position < buffer->gap_start) {
        size_t count = buffer->gap_start - position;
        memmove(buffer->data + buffer->gap_end - count,
                buffer->data + position, count);
        buffer->gap_start -= count;
        buffer->gap_end -= count;
    } else if (position > buffer->gap_start) {
        size_t count = position - buffer->gap_start;
        memmove(buffer->data + buffer->gap_start,
                buffer->data + buffer->gap_end, count);
        buffer->gap_start += count;
        buffer->gap_end += count;
    }
    return 0;
}

int gap_buffer_insert(GapBuffer *buffer, size_t position, const char *text, size_t length) {
    if (position > gap_buffer_length(buffer) || (length && text == NULL)) return -1;
    if (length == 0) return 0;
    if (reserve_gap(buffer, length) != 0) return -1;
    gap_buffer_move(buffer, position);
    memcpy(buffer->data + buffer->gap_start, text, length);
    buffer->gap_start += length;
    return 0;
}

int gap_buffer_erase(GapBuffer *buffer, size_t position, size_t length) {
    size_t total = gap_buffer_length(buffer);
    if (position > total || length > total - position) return -1;
    if (length == 0) return 0;
    gap_buffer_move(buffer, position);
    buffer->gap_end += length;
    return 0;
}

unsigned char gap_buffer_get(const GapBuffer *buffer, size_t position) {
    if (position >= gap_buffer_length(buffer)) return 0;
    if (position >= buffer->gap_start)
        position += buffer->gap_end - buffer->gap_start;
    return (unsigned char)buffer->data[position];
}

size_t gap_buffer_read(const GapBuffer *buffer, size_t position, char *output, size_t length) {
    size_t total = gap_buffer_length(buffer);
    if (position >= total || length == 0 || output == NULL) return 0;
    if (length > total - position) length = total - position;
    size_t prefix = 0;
    if (position < buffer->gap_start) {
        prefix = buffer->gap_start - position;
        if (prefix > length) prefix = length;
        memcpy(output, buffer->data + position, prefix);
    }
    if (prefix < length) {
        size_t physical = position + prefix + (buffer->gap_end - buffer->gap_start);
        memcpy(output + prefix, buffer->data + physical, length - prefix);
    }
    return length;
}
