#ifndef LINE_VIEWPORT_LIST_H
#define LINE_VIEWPORT_LIST_H

#include "viewport.h"

typedef struct ViewportList ViewportList;

typedef struct ViewportNode {
    Viewport viewport;
    size_t id; // 创建序号，置顶时不变，用于独立于堆叠顺序的焦点轮换
    struct ViewportNode *prev; // 朝顶层
    struct ViewportNode *next; // 朝底层
    ViewportList *owner;
} ViewportNode;

struct ViewportList {
    ViewportNode *head; // 顶层
    ViewportNode *tail; // 底层
    size_t count;
    size_t next_id;
};

// 链表拥有节点及其中的 Viewport；初始化后不要按值复制或移动链表。
void viewport_list_init(ViewportList *list);
// 复制 viewport 并插入顶层；成功返回地址稳定的节点，失败返回 NULL、设置 errno。
ViewportNode *viewport_list_push_front(ViewportList *list, const Viewport *viewport);
// node 必须是仍存活且属于 list 的节点；成功返回 0，参数错误返回 -1 / EINVAL。
int viewport_list_move_front(ViewportList *list, ViewportNode *node);
// 删除并释放节点，调用方负责更新指向它的焦点等引用。
int viewport_list_remove(ViewportList *list, ViewportNode *node);
void viewport_list_clear(ViewportList *list);

#endif
