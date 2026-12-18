#include "ui/screen.h"
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

static int fail_alloc;
void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size) {
    if (fail_alloc) { errno = ENOMEM; return NULL; }
    return __real_malloc(size);
}
int __wrap_get_terminal_width(void) { return 100; }
int __wrap_get_terminal_height(void) { return 42; }

int main(void) {
    Screen s;
    screen_init(&s);
    assert(new_viewport(&s, (RPOS){0, 0}, (Size){1, 1}) == 0);
    ViewportNode *node = s.focus;
    size_t id = s.view_list.next_id;
    fail_alloc = 1;
    assert(new_viewport(&s, (RPOS){0.25f, 0.25f}, (Size){0.5f, 0.5f}) == -1 && errno == ENOMEM);
    assert(s.focus == node && s.view_list.head == node && s.view_list.tail == node);
    assert(s.view_list.count == 1 && s.view_list.next_id == id);
    assert(node->prev == NULL && node->next == NULL);
    // 非法布局应在分配之前拒绝。
    assert(new_viewport(&s, (RPOS){0.9f, 0.9f}, (Size){0.5f, 0.5f}) == -1 && errno == EINVAL);
    fail_alloc = 0;
    s.view_list.next_id = SIZE_MAX;
    assert(new_viewport(&s, (RPOS){0, 0}, (Size){1, 1}) == -1 && errno == EOVERFLOW);
    assert(s.focus == node && s.view_list.count == 1 && node->prev == NULL && node->next == NULL);
    s.view_list.next_id = id;
    assert(new_viewport(&s, (RPOS){0.25f, 0.25f}, (Size){0.5f, 0.5f}) == 0);
    assert(s.view_list.count == 2 && s.focus != node);
    screen_free(&s);
    return 0;
}
