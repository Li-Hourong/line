#include "tui/tui.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

ssize_t __wrap_write(int fd, const void *bytes, size_t length) {
    (void)fd; (void)bytes; (void)length;
    assert(!"render_rect must not call write");
    return -1;
}

static const BorderGlyphs ascii = {
    .top = {"-", 1, 1}, .bottom = {"=", 1, 1},
    .left = {"|", 1, 1}, .right = {"!", 1, 1},
    .top_left = {"1", 1, 1}, .top_right = {"2", 1, 1},
    .bottom_left = {"3", 1, 1}, .bottom_right = {"4", 1, 1},
};

static void check_display(const char *bytes, int length, unsigned int sides, int fill) {
    char actual[8][12], expected[8][12];
    memset(actual, '.', sizeof(actual)); memset(expected, '.', sizeof(expected));
    unsigned int row = 0, col = 0;
    int background = 0, foreground = 0;
    for (int i = 0; i < length;) {
        if (bytes[i] == '\033') {
            int n = 0;
            unsigned int a, b, c;
            sscanf(bytes + i, "\033[%u;%uH%n", &a, &b, &n);
            if (n) { row = a - 1; col = b - 1; i += n; continue; }
            sscanf(bytes + i, "\033[48;2;%u;%u;%um%n", &a, &b, &c, &n);
            if (n) { assert(a == 4 && b == 5 && c == 6); background = 1; i += n; continue; }
            sscanf(bytes + i, "\033[38;2;%u;%u;%um%n", &a, &b, &c, &n);
            if (n) { assert(a == 1 && b == 2 && c == 3); foreground = 1; i += n; continue; }
            assert(memcmp(bytes + i, "\033[0m", 4) == 0);
            foreground = background = 0; i += 4; continue;
        }
        assert(row < 8 && col < 12);
        if (bytes[i] == ' ') assert(background);
        else assert(foreground);
        actual[row][col++] = bytes[i++];
    }
    if (fill) for (int y = 1; y < 4; y++) memset(expected[y] + 2, ' ', 5);
    if (sides & BORDER_TOP) for (int x = 2; x < 7; x++) expected[1][x] = '-';
    if (sides & BORDER_BOTTOM) for (int x = 2; x < 7; x++) expected[3][x] = '=';
    if (sides & BORDER_LEFT) for (int y = 1; y < 4; y++) expected[y][2] = '|';
    if (sides & BORDER_RIGHT) for (int y = 1; y < 4; y++) expected[y][6] = '!';
    if ((sides & (BORDER_TOP | BORDER_LEFT)) == (BORDER_TOP | BORDER_LEFT)) expected[1][2] = '1';
    if ((sides & (BORDER_TOP | BORDER_RIGHT)) == (BORDER_TOP | BORDER_RIGHT)) expected[1][6] = '2';
    if ((sides & (BORDER_BOTTOM | BORDER_LEFT)) == (BORDER_BOTTOM | BORDER_LEFT)) expected[3][2] = '3';
    if ((sides & (BORDER_BOTTOM | BORDER_RIGHT)) == (BORDER_BOTTOM | BORDER_RIGHT)) expected[3][6] = '4';
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    assert(!foreground && !background);
}

int main(void) {
    Rect r = {.position = {2, 3}, .width = 5, .height = 3,
        .style = {.border_glyphs = &ascii, .background_color = {4, 5, 6}, .border_color = {1, 2, 3}}};
    char expected[4096], output[4096];
    for (unsigned int sides = 0; sides <= BORDER_ALL; sides++) {
        for (int fill = 0; fill <= 1; fill++) {
            r.style.borders = sides; r.style.fill_background = fill;
            int n = render_rect(&r, expected, 0, sizeof(expected));
            assert(n >= 0 && n < (int)sizeof(expected));
            expected[n] = '\0';
            check_display(expected, n, sides, fill);
            for (size_t cap = 3; cap <= (size_t)n + 3; cap++) {
                memset(output, 'X', sizeof(output));
                memcpy(output, "abc", 3);
                int m = render_rect(&r, output, 3, cap);
                if (cap < (size_t)n + 3) assert(m == -1 && errno == ENOSPC);
                else assert(m == n + 3 && memcmp(output + 3, expected, (size_t)n) == 0);
                assert(memcmp(output, "abc", 3) == 0);
                for (size_t i = cap; i < sizeof(output); i++) assert(output[i] == 'X');
            }
        }
    }
    r.style.border_glyphs = NULL;
    int n = render_rect(&r, output, 0, sizeof(output));
    assert(n > 0);
    const char *glyphs[] = {"─", "│", "┌", "┐", "└", "┘"};
    output[n] = '\0';
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(*glyphs); i++) assert(strstr(output, glyphs[i]));
    r.width = r.height = 2;
    assert(render_rect(&r, output, 0, sizeof(output)) > 0);
    r.width = 1;
    assert(render_rect(&r, output, 0, sizeof(output)) == -1 && errno == EINVAL);
    r.style.borders = BORDER_NONE; r.height = 1;
    assert(render_rect(&r, output, 0, sizeof(output)) > 0);
    r.width = 0;
    assert(render_rect(&r, output, 4, 4) == 4);
    r.width = 2; r.position.col = UINT_MAX;
    assert(render_rect(&r, output, 0, sizeof(output)) == -1 && errno == EOVERFLOW);
    r.position.col = 0;
    assert(render_rect(&r, output, 0, sizeof(output)) == -1 && errno == EINVAL);
    r.position.col = 1; r.style.borders = 1u << 8;
    assert(render_rect(&r, output, 0, sizeof(output)) == -1 && errno == EINVAL);
    r.style.borders = BORDER_TOP; r.height = 2;
    BorderGlyphs invalid = ascii; invalid.top.width = 2; r.style.border_glyphs = &invalid;
    assert(render_rect(&r, output, 0, sizeof(output)) == -1 && errno == EINVAL);
    r.style.borders = BORDER_LEFT;
    assert(render_rect(&r, output, 0, sizeof(output)) > 0);
    assert(render_rect(NULL, output, 0, sizeof(output)) == -1 && errno == EINVAL);
    assert(render_rect(&r, NULL, 0, sizeof(output)) == -1 && errno == EINVAL);
    assert(render_rect(&r, output, 4, 3) == -1 && errno == EINVAL);
    assert(render_rect(&r, output, 0, (size_t)INT_MAX + 1) == -1 && errno == EOVERFLOW);
    errno = EIO;
    assert(render_rect(NULL, NULL, -1, 0) == -1 && errno == EIO);
    return 0;
}
