#include "viewport_list.h"
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

void viewport_list_init(ViewportList *list) {
    if (list) *list = (ViewportList){0};
}

static void unlink_node(ViewportList *list, ViewportNode *node) {
    if (node->prev) node->prev->next = node->next;
    else list->head = node->next;
    if (node->next) node->next->prev = node->prev;
    else list->tail = node->prev;
    node->prev = NULL;
    node->next = NULL;
}

static void prepend_node(ViewportList *list, ViewportNode *node) {
    node->prev = NULL;
    node->next = list->head;
    if (list->head) list->head->prev = node;
    else list->tail = node;
    list->head = node;
}

ViewportNode *viewport_list_push_front(ViewportList *list, const Viewport *viewport) {
    if (!list || !viewport) { errno = EINVAL; return NULL; }
    if (list->count == SIZE_MAX || list->next_id == SIZE_MAX) { errno = EOVERFLOW; return NULL; }
    ViewportNode *node = malloc(sizeof(*node));
    if (!node) return NULL;
    node->viewport = *viewport;
    node->id = list->next_id++;
    node->owner = list;
    prepend_node(list, node);
    list->count++;
    return node;
}

int viewport_list_move_front(ViewportList *list, ViewportNode *node) {
    if (!list || !node || node->owner != list) { errno = EINVAL; return -1; }
    if (node == list->head) return 0;
    unlink_node(list, node);
    prepend_node(list, node);
    return 0;
}

int viewport_list_remove(ViewportList *list, ViewportNode *node) {
    if (!list || !node || node->owner != list) { errno = EINVAL; return -1; }
    unlink_node(list, node);
    list->count--;
    free(node);
    return 0;
}

void viewport_list_clear(ViewportList *list) {
    if (!list) return;
    ViewportNode *node = list->head;
    while (node) {
        ViewportNode *next = node->next;
        free(node);
        node = next;
    }
    viewport_list_init(list);
}
