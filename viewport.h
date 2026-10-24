#ifndef LINE_VIEWPORT_H
#define LINE_VIEWPORT_H

enum { VIEWPORT_MAX_WINDOWS = 32, VIEWPORT_MIN_WIDTH = 10, VIEWPORT_MIN_HEIGHT = 4 };

typedef struct {
    int x, y, width, height; // 从 0 开始，右边界和下边界不包含在区域内
} ViewportRect;

typedef enum {
    VIEWPORT_LEFT, VIEWPORT_RIGHT, VIEWPORT_TOP, VIEWPORT_BOTTOM
} ViewportEdge;

typedef struct {
    ViewportRect rect;
    double left, right, top, bottom; // 相对整个可用区域的边界比例，范围 [0, 1]
    int id;
} Viewport;

typedef struct {
    Viewport windows[VIEWPORT_MAX_WINDOWS]; // 创建顺序，即 Tab 轮换顺序
    int z_order[VIEWPORT_MAX_WINDOWS];       // 从底层到顶层的 windows 下标
    int count, focus;                       // 空布局的 focus 为 -1
    int width, height;
} ViewportLayout;

// 返回 1 表示尺寸足够，0 表示过小；初始化后没有窗口。
int viewport_init(ViewportLayout *layout, int width, int height);
// 保留相对边界，尺寸过小时暂不重排，之后放大可恢复。
int viewport_resize(ViewportLayout *layout, int width, int height);
// 创建居中窗口，自动聚焦并置顶。成功返回 1，无法创建返回 0。
int viewport_create(ViewportLayout *layout);
// 移动焦点窗口的一条边；delta 为行/列增量。受屏幕和最小尺寸限制。
int viewport_adjust(ViewportLayout *layout, ViewportEdge edge, int delta);
// 按创建顺序循环聚焦并置顶，reverse 非零表示反向。空布局返回 0。
int viewport_focus_next(ViewportLayout *layout, int reverse);

#endif
