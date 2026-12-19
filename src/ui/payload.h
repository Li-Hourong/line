#ifndef LINE_UI_PAYLOAD_H
#define LINE_UI_PAYLOAD_H

#include "tui/tui.h"
#include "input.h"

// viewport 临时计算的正文区域，已扣除启用的边框；不是 payload 保存的布局。
// origin 为从 (1, 1) 开始的终端坐标，rows/cols 为实际行列数，允许为零。
typedef struct {
    POS origin;
    size_t rows, cols;
} PayloadArea;

// 内容处理结果，由 UI 决定是否重绘或报告错误，不包含编辑器退出等全局操作。
typedef enum PayloadResult {
    PAYLOAD_ERROR  = -1, // 运行时失败，并设置 errno
    PAYLOAD_NONE   = 0, // 无需重绘
    PAYLOAD_REDRAW = 1, // 内容、光标或状态栏信息发生变化，需要重绘
} PayloadResult;

typedef struct PayloadOps {
    // 必需。只追加正文命令，不调用 write，不绘制 viewport 边框。
    // 返回值遵循 TUI 约定：成功为新 n，失败为 -1 / errno，负 n 原样传播。
    // 失败可部分修改 buf；不得写出 area 范围，任一尺寸为零时不输出。
    // 不改变实例状态，允许容量不足后用更大缓冲区重复调用。
    int (*render)(const void *data, const PayloadArea *area,
                  char *buf, int n, size_t cap);

    // 可选。初次绑定及正文尺寸变化时调用；rows/cols 允许为零。
    // 成功返回 0；失败返回 -1、设置 errno，保留实例原有状态。
    // 调用方须处理失败，不能假定内容已适配新尺寸。
    int (*resize)(void *data, size_t rows, size_t cols);

    // 可选。仅处理内容输入、更新状态；输出及错误提示由 UI 统一处理。
    // event 和 bytes 仅供同步借用，异步处理须按 length 复制（可包含 NUL）。
    PayloadResult (*handle_key)(void *data, const KeyEvent *event);

    // 可选。只查询状态，不调用终端输出函数，不改变实例。
    // 需要显示时填入 Cursor，position 为 area 内的终端绝对坐标。
    // 隐藏、无可用正文区域或光标不在显示范围时设置 visible = false。
    // line_color 可供内容自身使用，真实光标定位仅使用 position/visible/外观。
    void (*get_cursor)(const void *data, const PayloadArea *area, Cursor *cursor);

    // 必需。释放实例拥有的资源；由拥有者恰好调用一次，不操作 viewport/screen。
    void (*destroy)(void *data);
    // 可选。只追加变化区域（含擦除），无变化返回 n。与 render 一样允许重试。
    int (*render_damage)(const void *data, const PayloadArea *area,
                         char *buf, int n, size_t cap);
    // 完整帧写出后才确认变化，避免容量不足或短写丢失更新。
    void (*presented)(void *data);
} PayloadOps;

// ops == NULL 表示空内容，此时 data 也应为 NULL。
// 非空内容由各模块的创建函数配套构造 data/ops，不使用固定内容类型枚举。
// ops 在实例存活期间须始终有效，通常指向模块内的 static const 操作表。
// data 的实际类型及能否为 NULL 由该实现约定，UI 不解释它。
// 按值复制本结构只复制指针，不复制实例或产生新的所有者。
typedef struct payload {
    void *data;
    const PayloadOps *ops;
} Payload;

// 接口契约：
// - render/destroy 必需；其余为 NULL 时分别跳过尺寸通知、忽略按键、隐藏光标。
// - area/cursor 是非空的借用参数，回调不得保存这些指针。
// - 所有缓冲区及参数有效性遵循 TUI 约定；内部调用由调用方保证前置条件。
// - 绑定成功后所有权交给 viewport；绑定失败仍由调用方负责释放。
// - 替换/关闭内容时由拥有者 destroy，之后清空 data/ops，禁止重复释放。
// 绑定、路由和尺寸同步见 viewport.h。

#endif
