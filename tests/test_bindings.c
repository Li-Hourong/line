#include "config.h"
#include <assert.h>
#include <string.h>

int main(void) {
    const Binding *b = lookup_binding(CTX_LAYOUT, KEY_CTRL('N'));
    assert(b && b->action == ACT_NEW && !strcmp(b->hint, "new viewport"));
    assert(lookup_binding(CTX_CONTENT, KEY_CTRL('N')) == b);
    assert(!lookup_binding(CTX_CLI, KEY_CTRL('N')));
    assert(!lookup_binding(CTX_CONTENT, 'q'));
    assert(lookup_binding(CTX_LAYOUT, KEY_LEFT)->action == ACT_LEFT);
    assert(lookup_binding(CTX_CLI, KEY_LEFT)->action == ACT_PREV);
    b = lookup_binding(CTX_LAYOUT, KEY_CTRL('Q'));
    assert(b && b->action == ACT_CLOSE && !strcmp(b->hint, "close viewport"));
    assert(lookup_binding(CTX_CONTENT, KEY_CTRL('Q')) == b);
    assert(!lookup_binding(CTX_CLI, KEY_CTRL('Q')));
    assert(!lookup_binding(CTX_LAYOUT, 'q') && !lookup_binding(CTX_LAYOUT, 'Q'));
    assert(!lookup_binding(CTX_CONTENT, 'Q') && !lookup_binding(CTX_CONTENT, KEY_F2));
    assert(lookup_binding(CTX_CONTENT, KEY_CTRL('P'))->action == ACT_LAYOUT);
    assert(!lookup_binding(CTX_CONTENT, ':'));
    assert(lookup_binding(CTX_LAYOUT, ':')->action == ACT_COMMAND);
    assert(lookup_binding(CTX_CLI, ':')->action == ACT_CANCEL);
    assert(!lookup_binding(CTX_CLI, KEY_CTRL('P')));
    assert(!lookup_binding(CTX_LAYOUT, KEY_F2));
    assert(!lookup_binding(CTX_CLI, KEY_F2));
    assert(!lookup_binding(CTX_CONTENT, KEY_TAB));
    assert(lookup_binding(CTX_LAYOUT, KEY_SHIFT_TAB)->action == ACT_RECENT);
    assert(lookup_binding(CTX_CONTENT, KEY_SHIFT_TAB)->action == ACT_RECENT);
    assert(lookup_binding(CTX_CLI, KEY_SHIFT_TAB)->action == ACT_RECENT);
    const Key layout_keys[] = {KEY_CTRL('W'), KEY_CTRL('A'), KEY_CTRL('S'), KEY_CTRL('D'),
                               KEY_CTRL_UP, KEY_CTRL_LEFT, KEY_CTRL_DOWN, KEY_CTRL_RIGHT, KEY_CTRL('F')};
    for (size_t i = 0; i < sizeof(layout_keys) / sizeof(*layout_keys); i++) {
        assert(lookup_binding(CTX_LAYOUT, layout_keys[i]));
        assert(!lookup_binding(CTX_CONTENT, layout_keys[i]));
        assert(!lookup_binding(CTX_CLI, layout_keys[i]));
    }
    return 0;
}
