#ifndef _SCREEN_
#define _SCREEN_
#include "viewport_list.h"
#include "cli.h"
#include <stdint.h>


typedef enum ScreenMode { SCREEN_LAYOUT, SCREEN_CONTENT } ScreenMode;

typedef struct Screen{
    ViewportList view_list;
    ViewportNode *focus; // 不使用数组下标，置顶时仍指向同一视口
    ScreenMode mode;
    ViewportNode *switch_prev; // 连续切换时，当前视口在原堆叠顺序中的前驱
    int64_t switch_until_ms;
    size_t workspace_width;
    size_t workspace_height;
    int terminal_height;
    CLI cli;
    bool rebuild;
    char *frame; // 各帧复用的终端命令缓冲区
    size_t frame_cap;
    char footer[sizeof(((CLI *)0)->text) + sizeof(((CLI *)0)->message) + 128];
    size_t footer_len;
    Cursor last_cursor;
} Screen;

void screen_init(Screen* s);
// 按当前终端尺寸更新工作区和所有视口，保留视口比例、样式及焦点。
// s 非空、已初始化，内部视口布局均合法；尺寸换算不返回错误。
void screen_resize(Screen *s);
void screen_free(Screen* s);
void render_screen(Screen* s);
// s 非空、已初始化。创建并置顶、聚焦新视口；成功返回 0，失败返回 -1、设置 errno。
// position 和 size 均为相对工作区的比例；失败时不改变链表和焦点。
int new_viewport(Screen* s, RPOS position, Size size);
// s 非空；node 是仍存活且属于 s 的节点，内部用断言检查，不返回运行时错误。
void screen_focus_viewport(Screen *s, ViewportNode *node);
void screen_remove_viewport(Screen *s, ViewportNode *node);
void render_state(Screen* s);
void render_cli(Screen* s);

#endif
