#include "ui/viewport.h"
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <limits.h>

// viewport 的几何换算不应再依赖终端查询。
int __wrap_get_terminal_width(void) { assert(!"unexpected terminal query"); return 0; }
int __wrap_get_terminal_height(void) { assert(!"unexpected terminal query"); return 0; }

static void geometry(Viewport v, unsigned int row, unsigned int col,
                     size_t width, size_t height) {
    assert(v.rect.position.row == row && v.rect.position.col == col);
    assert(v.rect.width == width && v.rect.height == height);
}

static void unchanged(Viewport a, Viewport b) {
    assert(a.position.row == b.position.row && a.position.col == b.position.col);
    assert(a.size.height == b.size.height && a.size.width == b.size.width);
    assert(a.base_width == b.base_width && a.base_height == b.base_height);
    geometry(a, b.rect.position.row, b.rect.position.col, b.rect.width, b.rect.height);
    assert(a.rect.style.borders == b.rect.style.borders);
    assert(a.rect.style.border_glyphs == b.rect.style.border_glyphs);
    assert(a.rect.style.fill_background == b.rect.style.fill_background);
    assert(a.rect.style.border_color.r == b.rect.style.border_color.r);
    assert(a.rect.style.background_color.b == b.rect.style.background_color.b);
}

int main(void) {
    Viewport v;
    viewport_init(&v, 100, 40);
    geometry(v, 11, 26, 50, 20);
    assert(v.rect.style.borders == BORDER_ALL && v.rect.style.border_glyphs);
    v.rect.style.border_color = (Color){1, 2, 3};
    assert(viewport_resize(&v, (Size){.height = 0.6f, .width = 0.6f}) == 0);
    geometry(v, 11, 26, 60, 24);
    assert(viewport_relocate(&v, (RPOS){.row = 0.2f, .col = 0.2f}) == 0);
    geometry(v, 9, 21, 60, 24);
    assert(v.rect.style.border_color.r == 1 && v.rect.style.border_color.b == 3);
    char commands[8192];
    assert(render_viewport(&v, commands, 0, sizeof(commands)) > 0);

    Viewport left, right;
    viewport_init(&left, 100, 40);
    viewport_init(&right, 100, 40);
    assert(viewport_set_layout(&left, (RPOS){0, 0}, (Size){1, 0.5f}) == 0);
    assert(viewport_set_layout(&right, (RPOS){0, 0.5f}, (Size){1, 0.5f}) == 0);
    for (int repeat = 0; repeat < 10; repeat++) {
        for (size_t width = 1; width <= 300; width++) {
            viewport_update_rect(&left, width, width);
            viewport_update_rect(&right, width, width);
            assert(left.rect.width == width / 2);
            assert(left.rect.width + right.rect.width == width);
            assert(left.rect.position.col + left.rect.width == right.rect.position.col);
            assert(right.position.col == 0.5f && right.size.width == 0.5f);
        }
    }
    viewport_update_rect(&left, 99, 40);
    viewport_update_rect(&right, 99, 40);
    geometry(left, 1, 1, 49, 40); geometry(right, 1, 50, 50, 40);
    assert(viewport_set_layout(&left, (RPOS){0, 0.6f}, (Size){1, 0.1f}) == 0);
    assert(viewport_set_layout(&right, (RPOS){0, 0.7f}, (Size){1, 0.3f}) == 0);
    for (size_t width = 10; width <= 1000; width += 10) {
        viewport_update_rect(&left, width, 40);
        viewport_update_rect(&right, width, 40);
        assert(left.rect.position.col + left.rect.width == right.rect.position.col);
        assert(right.rect.position.col + right.rect.width == width + 1);
    }

    Viewport before = v;
    const float invalid[] = {-0.1f, 1.1f, NAN, INFINITY};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        assert(viewport_resize(&v, (Size){invalid[i], 0.5f}) == -1 && errno == EINVAL);
        unchanged(v, before);
        assert(viewport_relocate(&v, (RPOS){0, invalid[i]}) == -1 && errno == EINVAL);
        unchanged(v, before);
    }
    assert(viewport_resize(&v, (Size){1, 1}) == -1 && errno == EINVAL);
    unchanged(v, before);
    assert(viewport_relocate(&v, (RPOS){0.9f, 0.9f}) == -1 && errno == EINVAL);
    unchanged(v, before);
    // 所有修改入口共用验证；失败不能更新比例、基准尺寸、矩形或样式。
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        assert(viewport_set_layout(&v, (RPOS){invalid[i], 0}, (Size){0.5f, 0.5f}) == -1 && errno == EINVAL);
        unchanged(v, before);
        assert(viewport_set_layout(&v, (RPOS){0, invalid[i]}, (Size){0.5f, 0.5f}) == -1 && errno == EINVAL);
        unchanged(v, before);
        assert(viewport_set_layout(&v, (RPOS){0, 0}, (Size){invalid[i], 0.5f}) == -1 && errno == EINVAL);
        unchanged(v, before);
        assert(viewport_set_layout(&v, (RPOS){0, 0}, (Size){0.5f, invalid[i]}) == -1 && errno == EINVAL);
        unchanged(v, before);
    }
    assert(viewport_set_layout(&v, (RPOS){0.8f, 0}, (Size){0.3f, 0.5f}) == -1 && errno == EINVAL);
    unchanged(v, before);

    viewport_update_rect(&v, 1, 1);
    geometry(v, 1, 1, 0, 0);
    assert(render_viewport(&v, commands, 0, sizeof(commands)) == 0);
    viewport_update_rect(&v, 0, 0);
    geometry(v, 1, 1, 0, 0);
    assert(render_viewport(&v, commands, 0, sizeof(commands)) == 0);
    viewport_update_rect(&v, 100, 40);
    unchanged(v, before);
    assert(viewport_resize(&v, (Size){0, 0}) == 0);
    assert(viewport_relocate(&v, (RPOS){1, 1}) == 0);
    geometry(v, 41, 101, 0, 0);

    // 40 行终端只预留最后一行，满工作区视口可占到第 39 行。
    viewport_init(&v, 100, 39);
    assert(viewport_relocate(&v, (RPOS){0, 0}) == 0);
    assert(viewport_resize(&v, (Size){1, 1}) == 0);
    geometry(v, 1, 1, 100, 39);
    viewport_update_rect(&v, 99, 28);
    geometry(v, 1, 1, 99, 28);
    assert(viewport_resize(&v, (Size){0.5f, 0.5f}) == 0);
    geometry(v, 1, 1, 49, 14);
    assert(viewport_relocate(&v, (RPOS){0.5f, 0.5f}) == 0);
    geometry(v, 15, 50, 50, 14);
    viewport_update_rect(&v, 99, 0);
    assert(render_viewport(&v, commands, 0, sizeof(commands)) == 0);
    viewport_update_rect(&v, 99, 28);
    geometry(v, 15, 50, 50, 14);
    viewport_init(&v, 0, 0);
    geometry(v, 1, 1, 0, 0);
    // 位置和大小一起更新，不受默认半屏宽高或旧位置的临时限制。
    viewport_update_rect(&v, 100, 40);
    assert(viewport_set_layout(&v, (RPOS){0.9f, 0.9f}, (Size){0.1f, 0.1f}) == 0);
    geometry(v, 37, 91, 10, 4);
    assert(viewport_set_layout(&v, (RPOS){0, 0}, (Size){1, 1}) == 0);
    geometry(v, 1, 1, 100, 40);
    return 0;
}
