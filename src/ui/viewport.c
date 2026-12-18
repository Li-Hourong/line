#include "config.h"
#include "viewport.h"
#include <errno.h>
#include <float.h>
#include <math.h>
#include <limits.h>
#include <assert.h>

static int valid_ratio(float value) {
    return isfinite(value) && value >= 0.0f && value <= 1.0f;
}

static size_t relative_boundary(double ratio, size_t extent) {
    double scaled = ratio * extent;
    // 避免 0.7f 等比例乘整数后略小于整数，导致边界少一格。
    size_t nearest = (size_t)(scaled + 0.5);
    double difference = scaled - (double)nearest;
    double tolerance = 4.0 * FLT_EPSILON * extent;
    if (difference >= -tolerance && difference <= tolerance) return nearest;
    return (size_t)scaled;
}

void viewport_update_rect(Viewport *v, size_t base_width, size_t base_height) {
    assert(v != NULL);
    assert(base_width <= INT_MAX && base_height <= INT_MAX);
    double right_ratio = (double)v->position.col + v->size.width;
    double bottom_ratio = (double)v->position.row + v->size.height;
    // set_layout 已验证边界；这里只消除允许的 float 表示误差。
    if (right_ratio > 1.0) right_ratio = 1.0;
    if (bottom_ratio > 1.0) bottom_ratio = 1.0;

    size_t left = relative_boundary(v->position.col, base_width);
    size_t right = relative_boundary(right_ratio, base_width);
    size_t top = relative_boundary(v->position.row, base_height);
    size_t bottom = relative_boundary(bottom_ratio, base_height);
    v->base_width = base_width;
    v->base_height = base_height;
    v->rect.position = (POS){(unsigned int)top + 1, (unsigned int)left + 1};
    v->rect.width = right - left;
    v->rect.height = bottom - top;
}

void viewport_init(Viewport *v, size_t base_width, size_t base_height) {
    assert(v != NULL);
    Viewport initial = {
        .position = {.row = 0.25f, .col = 0.25f},
        .size = {.height = 0.5f, .width = 0.5f},
        .rect.style = {
            .borders = BORDER_ALL,
            .border_glyphs = &BORDER_SINGLE,
            .background_color = config.global_bg,
            .border_color = config.global_fg,
            .fill_background = true,
        },
    };
    viewport_update_rect(&initial, base_width, base_height);
    *v = initial;
}

int viewport_set_layout(Viewport *v, RPOS position, Size size) {
    assert(v != NULL);
    if (!valid_ratio(position.row) || !valid_ratio(position.col) ||
        !valid_ratio(size.height) || !valid_ratio(size.width) ||
        (double)position.row + size.height > 1.0 + 4.0 * FLT_EPSILON ||
        (double)position.col + size.width > 1.0 + 4.0 * FLT_EPSILON) {
        errno = EINVAL;
        return -1;
    }
    v->position = position;
    v->size = size;
    viewport_update_rect(v, v->base_width, v->base_height);
    return 0;
}

int viewport_resize(Viewport *v, Size size) {
    assert(v != NULL);
    return viewport_set_layout(v, v->position, size);
}

int viewport_relocate(Viewport *v, RPOS position) {
    assert(v != NULL);
    return viewport_set_layout(v, position, v->size);
}

int render_viewport(Viewport *v, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    assert(v != NULL);
    return render_rect(&v->rect, buf, n, cap);
}
