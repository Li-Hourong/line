#ifndef LINE_VIEWPORT_H
#define LINE_VIEWPORT_H
#include "payload.h"


typedef struct viewport {
    RPOS position; // 相对基准工作区左上角的位置，比例从 0 开始；通过布局接口修改
    Size size;     // 相对基准工作区的宽高比例，包含边框
    Rect rect;     // 当前整数绘制区域；样式保存在 rect.style 中
    size_t base_width;  // 工作区列数，原点为终端 (1, 1)
    size_t base_height; // 工作区行数，不包含最后一行命令行
    Payload payload; // 唯一所有者，空视口为 {0}
    bool resize_failed;
    bool layout_dirty; // 位置、边框或内容绑定变化后重建堆叠画面
} Viewport;

PayloadArea viewport_get_area(const Viewport *v);
// 成功转移所有权并清空 *payload；失败保留调用方所有权，已有内容返回 EBUSY。
int viewport_bind_payload(Viewport *v, Payload *payload);
void viewport_destroy_payload(Viewport *v);
PayloadResult viewport_handle_key(Viewport *v, const KeyEvent *event);
void viewport_get_cursor(const Viewport *v, Cursor *cursor);

// 前置条件：v 非空；基准尺寸不超过 INT_MAX，零尺寸合法（暂停绘制）。
// 初始化为居中、宽高各占工作区一半的单线边框窗口，颜色取自 config。
void viewport_init(Viewport *v, size_t base_width, size_t base_height);
// 修改布局的统一入口：位置和大小均须有限且在 [0, 1] 内，各方向之和不超过 1。
// 容忍 float 在 1 附近的表示误差。成功返回 0，失败返回 -1 / EINVAL，不修改 *v。
// v 已初始化，禁止绕过此接口（或下方包装接口）直接修改 position/size。
int viewport_set_layout(Viewport *v, RPOS position, Size size);
// 设置新的宽高/位置比例（不是增量），按保存的基准尺寸立即更新 rect。
int viewport_resize(Viewport *v, Size size);
int viewport_relocate(Viewport *v, RPOS position);
// 工作区尺寸变化后调用；保存新的基准尺寸，保留原始比例和 rect.style。
// 分别换算两侧边界再相减；零宽/零高合法，不强制扩大窗口。
// 前置条件：v 已初始化且布局合法，基准尺寸不超过 INT_MAX；不再重复验证布局。
// 正文适配失败返回 -1，保留新工作区几何，暂停正文直至下次同步成功。
int viewport_update_rect(Viewport *v, size_t base_width, size_t base_height);
// 依次绘制当前 rect 和正文，只追加命令，不直接写终端，也不重新计算布局。
// v 非空且已初始化；输入 n < 0 时不访问 v。
// 成功返回新的 n；失败返回 -1、设置 errno，buf 可能已部分修改。
// 传入 n < 0 时原样返回，保持 errno。
int render_viewport(Viewport *v, char *buf, int n, size_t cap);

#endif
