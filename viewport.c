#include "config.h"
#include "viewport.h"
#include <errno.h>
#include <float.h>
#include <math.h>
#include <limits.h>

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

int viewport_update_rect(Viewport *v, size_t base_width, size_t base_height) {
    if (!v || !valid_ratio(v->position.row) || !valid_ratio(v->position.col) ||
        !valid_ratio(v->size.height) || !valid_ratio(v->size.width)) {
        errno = EINVAL;
        return -1;
    }
    if (base_width > INT_MAX || base_height > INT_MAX) { errno = EOVERFLOW; return -1; }
    double right_ratio = (double)v->position.col + v->size.width;
    double bottom_ratio = (double)v->position.row + v->size.height;
    // 允许位置与大小相加时常见的 float 表示误差。
    if (right_ratio > 1.0 + 4.0 * FLT_EPSILON || bottom_ratio > 1.0 + 4.0 * FLT_EPSILON) {
        errno = EINVAL;
        return -1;
    }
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
    return 0;
}

int viewport_init(Viewport *v, size_t base_width, size_t base_height) {
    if (!v) { errno = EINVAL; return -1; }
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
    if (viewport_update_rect(&initial, base_width, base_height) < 0) return -1;
    *v = initial;
    return 0;
}

int viewport_resize(Viewport *v, Size size) {
    if (!v) { errno = EINVAL; return -1; }
    Viewport next = *v;
    next.size = size;
    if (viewport_update_rect(&next, next.base_width, next.base_height) < 0) return -1;
    *v = next;
    return 0;
}

int viewport_relocate(Viewport *v, RPOS position) {
    if (!v) { errno = EINVAL; return -1; }
    Viewport next = *v;
    next.position = position;
    if (viewport_update_rect(&next, next.base_width, next.base_height) < 0) return -1;
    *v = next;
    return 0;
}

int render_viewport(Viewport *v, char *buf, int n, size_t cap) {
    if (n < 0) return n;
    if (!v) { errno = EINVAL; return -1; }
    return render_rect(&v->rect, buf, n, cap);
}
