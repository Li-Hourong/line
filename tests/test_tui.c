#include "tui/tui.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <string.h>
#include <sys/types.h>

ssize_t __wrap_write(int fd, const void *bytes, size_t length) {
    (void)fd; (void)bytes; (void)length;
    assert(!"buffer interfaces must not write to the terminal");
    return -1;
}

static int command(int which, char *buf, int n, size_t cap) {
    POS start = {2, 3};
    Color color = {1, 2, 255};
    Glyph glyph = {"中", 3, 2};
    switch (which) {
        case 0: return mov_cur(start, buf, n, cap);
        case 1: return set_cur_color(color, buf, n, cap);
        case 2: return set_cur_pattern(7, buf, n, cap);
        case 3: return set_fg(color, buf, n, cap);
        case 4: return set_bg(color, buf, n, cap);
        case 5: return reset_color(buf, n, cap);
        case 6: return render_bar(start, (POS){2, 6}, buf, n, cap);
        case 7: return render_bar(start, (POS){4, 3}, buf, n, cap);
        case 8: return render_line(start, (POS){2, 6}, buf, n, cap);
        case 9: return render_line(start, (POS){4, 3}, buf, n, cap);
        case 10: return render_horizontal(start, glyph, 5, buf, n, cap);
        case 11: return render_vertical(start, glyph, 2, buf, n, cap);
        case 12: return render_text(start, "A中B", 5, buf, n, cap);
        default: return render_text_clipped(start, "A中B", 3, NULL, buf, n, cap);
    }
}

int main(void) {
    assert(setlocale(LC_CTYPE, "C.UTF-8"));
    const char *expected[] = {
        "\033[2;3H", "\033]12;#0102FF\007", "\033[7 q",
        "\033[38;2;1;2;255m", "\033[48;2;1;2;255m", "\033[0m",
        "\033[2;3H   ", "\033[2;3H \033[3;3H ",
        "\033[2;3H───", "\033[2;3H│\033[3;3H│",
        "\033[2;3H中中", "\033[2;3H中\033[3;3H中", "\033[2;3HA中B", "\033[2;3HA中"
    };
    char buf[256];
    for (size_t which = 0; which < sizeof(expected) / sizeof(*expected); which++) {
        size_t length = strlen(expected[which]);
        // 从零容量到恰好写满，追加已有前缀，检查边界外字节及 NUL 均未写入。
        for (int prefix = 0; prefix <= 3; prefix += 3) {
            for (size_t cap = (size_t)prefix; cap <= length + (size_t)prefix + 1; cap++) {
                memset(buf, 'X', sizeof(buf));
                int n = command((int)which, buf, prefix, cap);
                if (cap < length + (size_t)prefix) assert(n == -1 && errno == ENOSPC);
                else {
                    assert(n == (int)length + prefix);
                    assert(memcmp(buf + prefix, expected[which], length) == 0);
                }
                for (int i = 0; i < prefix; i++) assert(buf[i] == 'X');
                for (size_t i = cap; i < sizeof(buf); i++) assert(buf[i] == 'X');
                if (n >= 0) assert(buf[n] == 'X');
            }
        }
        errno = EIO;
        assert(command((int)which, NULL, -7, 0) == -7 && errno == EIO);
        assert(command((int)which, NULL, 0, sizeof(buf)) == -1 && errno == EINVAL);
        assert(command((int)which, buf, 2, 1) == -1 && errno == EINVAL);
        assert(command((int)which, buf, 0, (size_t)INT_MAX + 1) == -1 && errno == EOVERFLOW);
    }

    assert(mov_cur((POS){0, 1}, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(mov_cur((POS){1, 0}, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    int n = mov_cur((POS){UINT_MAX, UINT_MAX}, buf, 0, sizeof(buf));
    assert(n > 0);
    assert(set_cur_pattern(-1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(set_cur_pattern(8, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(set_cur_pattern(0, buf, 0, sizeof(buf)) == 5);

    POS start = {2, 3};
    POS invalid[] = {{0, 3}, {2, 0}, {3, 4}, {2, 2}, {1, 3}};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        assert(render_bar(start, invalid[i], buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
        assert(render_line(start, invalid[i], buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    }
    assert(render_bar(start, start, buf, 4, 4) == 4);
    assert(render_line(start, start, buf, 0, 0) == 0);
    assert(render_bar((POS){1, 1}, (POS){1, UINT_MAX}, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);
    assert(render_line((POS){1, 1}, (POS){UINT_MAX, 1}, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);

    // 错误链传播；后续绘制不得覆盖最初的错误原因。
    n = set_fg((Color){1, 2, 3}, buf, 0, 1);
    assert(n == -1 && errno == ENOSPC);
    n = mov_cur((POS){0, 0}, NULL, n, 0);
    n = render_line(start, (POS){0, 0}, NULL, n, 0);
    assert(n == -1 && errno == ENOSPC);
    return 0;
}
