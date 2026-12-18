#include "ui/viewport_list.h"
#include <assert.h>
#include <errno.h>

static void order(ViewportList *list, ViewportNode **nodes, size_t count) {
    assert(list->count == count);
    ViewportNode *node = list->head, *previous = NULL;
    for (size_t i = 0; i < count; i++) {
        assert(node == nodes[i] && node->prev == previous && node->owner == list);
        previous = node; node = node->next;
    }
    assert(!node && previous == list->tail);
    node = list->tail; previous = NULL;
    for (size_t i = count; i > 0; i--) {
        assert(node == nodes[i - 1] && node->next == previous);
        previous = node; node = node->prev;
    }
    assert(!node && previous == list->head);
}

int main(void) {
    ViewportList list, other;
    viewport_list_init(&list); viewport_list_init(&other);
    order(&list, NULL, 0);
    Viewport v = {.base_width = 100, .base_height = 40};
    ViewportNode *a = viewport_list_push_front(&list, &v);
    ViewportNode *b = viewport_list_push_front(&list, &v);
    ViewportNode *c = viewport_list_push_front(&list, &v);
    assert(a && b && c);
    order(&list, (ViewportNode *[]){c, b, a}, 3);
    Viewport *address = &b->viewport;
    viewport_list_move_front(&list, b);
    order(&list, (ViewportNode *[]){b, c, a}, 3);
    assert(&b->viewport == address && address->base_width == 100);
    viewport_list_move_front(&list, b);
    order(&list, (ViewportNode *[]){b, c, a}, 3);
    viewport_list_move_front(&list, a);
    order(&list, (ViewportNode *[]){a, b, c}, 3);
    order(&list, (ViewportNode *[]){a, b, c}, 3);
    order(&other, NULL, 0);
    viewport_list_remove(&list, b);
    order(&list, (ViewportNode *[]){a, c}, 2);
    viewport_list_remove(&list, c);
    order(&list, (ViewportNode *[]){a}, 1);
    viewport_list_remove(&list, a);
    order(&list, NULL, 0);

    ViewportNode *nodes[128], *expected[128];
    for (size_t i = 0; i < 128; i++) {
        nodes[i] = viewport_list_push_front(&list, &v);
        assert(nodes[i]);
        expected[127 - i] = nodes[i];
    }
    order(&list, expected, 128);
    for (size_t i = 0; i < 128; i++) viewport_list_move_front(&list, nodes[i]);
    order(&list, expected, 128);
    viewport_list_clear(&list);
    order(&list, NULL, 0);
    viewport_list_clear(&list);
    viewport_list_clear(NULL);
    return 0;
}
