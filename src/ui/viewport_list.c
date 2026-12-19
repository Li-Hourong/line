#include "viewport_list.h"
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>

void viewport_list_init(ViewportList *list) {
    assert(list != NULL);
    *list = (ViewportList){0};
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

ViewportNode *viewport_list_push_front(ViewportList *list, Viewport *viewport) {
    assert(list != NULL && viewport != NULL);
    if (list->count == SIZE_MAX || list->next_id == SIZE_MAX) { errno = EOVERFLOW; return NULL; }
    ViewportNode *node = malloc(sizeof(*node));
    if (!node) return NULL;
    node->viewport = *viewport;
    viewport->payload = (Payload){0};
    viewport->resize_failed = false;
    node->id = list->next_id++;
    node->owner = list;
    prepend_node(list, node);
    list->count++;
    return node;
}

void viewport_list_move_front(ViewportList *list, ViewportNode *node) {
    assert(list != NULL && node != NULL && node->owner == list);
    if (node == list->head) return;
    unlink_node(list, node);
    prepend_node(list, node);
}

void viewport_list_restore_front(ViewportList *list, ViewportNode *prev) {
    assert(list && prev && prev->owner == list && prev != list->head);
    ViewportNode *node = list->head;
    unlink_node(list, node);
    node->prev = prev;
    node->next = prev->next;
    if (node->next) node->next->prev = node;
    else list->tail = node;
    prev->next = node;
}

void viewport_list_remove(ViewportList *list, ViewportNode *node) {
    assert(list != NULL && node != NULL && node->owner == list);
    unlink_node(list, node);
    list->count--;
    viewport_destroy_payload(&node->viewport);
    free(node);
}

void viewport_list_clear(ViewportList *list) {
    if (!list) return;
    while (list->head) viewport_list_remove(list, list->head);
    viewport_list_init(list);
}
