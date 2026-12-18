#ifndef LINE_VIEWPORT_H
#define LINE_VIEWPORT_H
#include "sk_tui.h"


typedef struct viewport {
    RPOS position; // 相对基准工作区左上角的位置，比例从 0 开始
    Size size;     // 相对基准工作区的宽高比例，包含边框
    Rect rect;     // 当前整数绘制区域；样式保存在 rect.style 中
    size_t base_width;  // 工作区列数，原点为终端 (1, 1)
    size_t base_height; // 工作区行数，不包含底部状态栏和命令行
} Viewport;

// 以下四个布局接口成功返回 0；失败返回 -1、设置 errno，且不修改 *v。
// 比例须有限且在 [0, 1] 内，每个方向的位置与大小之和不得超过 1。
// 非法比例时 errno 为 EINVAL；基准尺寸超过 INT_MAX 时为 EOVERFLOW。
// 零基准尺寸合法，此时得到零宽或零高的矩形，暂停绘制。
// 初始化为居中、宽高各占工作区一半的单线边框窗口，颜色取自 config。
int viewport_init(Viewport *v, size_t base_width, size_t base_height);
// 设置新的宽高/位置比例（不是增量），按保存的基准尺寸立即更新 rect。
int viewport_resize(Viewport *v, Size size);
int viewport_relocate(Viewport *v, RPOS position);
// 工作区尺寸变化后调用；保存新的基准尺寸，保留原始比例和 rect.style。
// 分别换算两侧边界再相减；零宽/零高合法，不强制扩大窗口。
int viewport_update_rect(Viewport *v, size_t base_width, size_t base_height);
// 绘制当前 rect，只追加命令，不直接写终端，也不重新计算布局。
// 成功返回新的 n；失败返回 -1、设置 errno，buf 可能已部分修改。
// 传入 n < 0 时原样返回，保持 errno。
int render_viewport(Viewport *v, char *buf, int n, size_t cap);

#endif
