#include "tui/tui.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <string.h>
#include <sys/types.h>

ssize_t __wrap_write(int fd, const void *bytes, size_t length) {
    (void)fd; (void)bytes; (void)length;
    assert(!"buffer rendering must not call write");
    return -1;
}

static int render_case(int which, char *buf, int n, size_t cap, int *used) {
    POS start = {2, 3};
    switch (which) {
    case 0: return render_horizontal(start, (Glyph){"中", 3, 2}, 5, buf, n, cap);
    case 1: return render_vertical(start, (Glyph){"中", 3, 2}, 3, buf, n, cap);
    case 2: return render_text(start, "A中B", 5, buf, n, cap);
    default: return render_text_clipped(start, "A中B文", 4, used, buf, n, cap);
    }
}

int main(void) {
    assert(setlocale(LC_CTYPE, "C.UTF-8") != NULL);
    const char *expected[] = {"\033[2;3H中中", "\033[2;3H中\033[3;3H中\033[4;3H中",
                              "\033[2;3HA中B", "\033[2;3HA中B"};
    char buf[256];
    for (int which = 0; which < 4; which++) {
        int length = (int)strlen(expected[which]);
        // 每种输出都逐一检查不足、恰好写满、有剩余空间三种容量情形。
        for (size_t cap = 3; cap <= (size_t)length + 4; cap++) {
            memset(buf, 'X', sizeof(buf)); memcpy(buf, "abc", 3);
            int used = 42;
            int n = render_case(which, buf, 3, cap, &used);
            if (cap < (size_t)length + 3) {
                assert(n == -1 && errno == ENOSPC);
                assert(used == 42);
            } else {
                assert(n == length + 3 && memcmp(buf + 3, expected[which], (size_t)length) == 0);
                if (which == 3) assert(used == 4);
            }
            assert(memcmp(buf, "abc", 3) == 0);
            for (size_t i = cap; i < sizeof(buf); i++) assert(buf[i] == 'X');
        }
        errno = EIO;
        assert(render_case(which, NULL, -1, 0, NULL) == -1 && errno == EIO);
        assert(render_case(which, NULL, 0, sizeof(buf), NULL) == -1 && errno == EINVAL);
        assert(render_case(which, buf, 2, 1, NULL) == -1 && errno == EINVAL);
        assert(render_case(which, buf, 0, (size_t)INT_MAX + 1, NULL) == -1 && errno == EOVERFLOW);
        assert(render_case(which, buf, 0, 0, NULL) == -1 && errno == ENOSPC);
    }

    POS start = {1, 1};
    const char *texts[] = {"", "A", "A", "A中", "A中B", "A中B", "A中B文"};
    const int widths[] = {0, 1, 1, 3, 4, 4, 6};
    for (int columns = 0; columns <= 6; columns++) {
        int used = -1;
        int n = render_text_clipped(start, "A中B文", columns, &used, buf, 0, sizeof(buf));
        assert(used == widths[columns]);
        if (!columns) assert(n == 0);
        else {
            assert(n == 6 + (int)strlen(texts[columns]));
            assert(memcmp(buf, "\033[1;1H", 6) == 0);
            assert(memcmp(buf + 6, texts[columns], strlen(texts[columns])) == 0);
        }
    }
    int used = -1;
    const char *invalid = "A\xff中\tB\xe4";
    int n = render_text_clipped(start, invalid, 100, &used, buf, 0, sizeof(buf));
    const char replacement[] = "\033[1;1HA?中?B?";
    assert(n == (int)sizeof(replacement) - 1 && used == 7);
    assert(memcmp(buf, replacement, sizeof(replacement) - 1) == 0);
    assert(render_text_clipped(start, "中", 1, &used, buf, 0, sizeof(buf)) == 6 && used == 0);
    assert(render_text_clipped(start, "", 10, &used, buf, 0, 0) == 0 && used == 0);
    assert(render_text_clipped(start, "abc", 0, &used, buf, 0, 0) == 0 && used == 0);
    assert(render_text_clipped(start, "abc", 2, NULL, buf, 0, sizeof(buf)) == 8);
    assert(render_text_clipped(start, NULL, 2, NULL, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_text_clipped(start, "abc", -1, NULL, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_text_clipped((POS){1, UINT_MAX}, "ab", 2, NULL, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);

    const char raw[] = {'A', '\0', 'B'};
    assert(render_text(start, raw, 3, buf, 0, 9) == 9);
    assert(memcmp(buf + 6, raw, 3) == 0);
    assert(render_text(start, NULL, 0, buf, 0, 0) == 0);
    assert(render_text(start, NULL, 1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_text(start, "abc", -1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_text((POS){0, 1}, "a", 1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);

    Glyph wide = {"中", 3, 2};
    assert(render_horizontal(start, wide, 1, buf, 0, 0) == 0);
    assert(render_horizontal(start, wide, 0, buf, 0, 0) == 0);
    assert(render_vertical(start, wide, 0, buf, 0, 0) == 0);
    assert(render_horizontal(start, wide, -1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_vertical(start, wide, -1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_horizontal(start, (Glyph){NULL, 1, 1}, 1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_vertical(start, (Glyph){"x", 1, 0}, 1, buf, 0, sizeof(buf)) == -1 && errno == EINVAL);
    assert(render_horizontal((POS){1, UINT_MAX}, wide, 2, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);
    assert(render_vertical((POS){UINT_MAX, 1}, wide, 2, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);
    assert(render_vertical((POS){1, UINT_MAX}, wide, 1, buf, 0, sizeof(buf)) == -1 && errno == EOVERFLOW);
    return 0;
}
