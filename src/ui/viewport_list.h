#ifndef LINE_VIEWPORT_LIST_H
#define LINE_VIEWPORT_LIST_H

#include "viewport.h"

typedef struct ViewportList ViewportList;

typedef struct ViewportNode {
    Viewport viewport;
    bool painted; // 当前帧是否写入此视口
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
// list 非空、已初始化，viewport 非空且布局合法。
// 插入顶层，成功时转移 payload 并清空源视口的内容；分配失败或序号溢出返回 NULL、设置 errno。
ViewportNode *viewport_list_push_front(ViewportList *list, Viewport *viewport);
// list 非空；node 必须是仍存活且属于 list 的节点，内部用断言检查。
void viewport_list_move_front(ViewportList *list, ViewportNode *node);
// 将顶层节点放回 prev 之后；prev 属于 list 且不是顶层。
void viewport_list_restore_front(ViewportList *list, ViewportNode *prev);
// 删除并释放节点，调用方负责更新指向它的焦点等引用。
void viewport_list_remove(ViewportList *list, ViewportNode *node);
// 允许 list 为 NULL。
void viewport_list_clear(ViewportList *list);

#endif
