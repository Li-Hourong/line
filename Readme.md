# TUI
sk_tui.c
sk_tui.h

## 字素、横竖线和矩形

`Glyph` 是不拥有内存的 UTF-8 视图：`bytes` 指向完整字素，
`byte_length` 是字节数，`width` 是按当前显示策略计算的列数。
数据不必以 NUL 结束，调用方须保证生命周期、字素边界及列宽正确。
`BORDER_SINGLE` 提供 `┌─┐│└─┘` 单线边框。

```c
Rect r = {
    .position = {3, 5}, // 终端坐标，从 1 开始
    .width = 30, .height = 8, // 总尺寸包含边框
    .style = {
        .borders = BORDER_ALL,
        .border_glyphs = &BORDER_SINGLE, // NULL 也使用单线预设
        .background_color = {20, 24, 30},
        .border_color = {120, 200, 255},
        .fill_background = true,
    },
};
char command[4096];
int n = render_rect(&r, command, 0, sizeof(command));
if (n < 0) {
    perror("render_rect");
} else {
    write(STDOUT_FILENO, command, (size_t)n);
}
```

- `.borders = BORDER_NONE` 关闭边框；`BORDER_TOP | BORDER_BOTTOM` 只绘制上下边。
  边框由 `style.borders` 唯一控制；原来的 `Rect.border` 已移除。
- 仅在相邻两条边都启用时画对应拐角。有边框时总尺寸至少为 2×2，
  边框字素须占 1 列；无边框时支持 1×1。零宽或零高不输出。
- `fill_background = true` 会铺满整个矩形，再覆盖边框；为 false 时不覆盖内部。
  绘制完成后恢复默认颜色，不恢复调用前的光标位置。
- `render_horizontal(start, glyph, columns, buf, n, cap)` 按列数重复字素，
  末尾空间不足以容纳完整字素时留空；`render_vertical(start, glyph, rows, buf, n, cap)`
  每行在同一列输出一次。它们不自动修改颜色。
- 这三个函数只向 `buf` 追加命令，不直接写终端，也不添加 NUL。
  成功返回新的总字节数；参数错误或容量不足时返回 `-1`、设置 `errno`，
  缓冲区可能已被部分修改，失败时应放弃本次输出。
- `render_text(start, text, byte_length, buf, n, cap)` 按字节数原样追加文本。
  `render_text_clipped(start, text, columns, &used, buf, n, cap)` 则按当前 locale
  计算显示列宽并裁剪，不截断单个码点；`used` 返回实际列数，也可以传 NULL。
  无效编码和非打印字符替换为 `?`；容量不足仍返回错误，不当作正常裁剪。
- 这些接口都只追加命令；只有 `w_` 开头的输出接口直接写终端。

## 响应式视口布局

`Viewport.position`（`RPOS`）和 `Viewport.size`（`Size`）保存相对基准工作区的
浮点比例，`Viewport.rect` 保存实际整数绘制区域及样式。`base_width/base_height`
保存调用方传入的工作区列数和行数，工作区从终端 (1, 1) 开始。
比例换算由 viewport.c 负责，sk_tui.c 只绘制 `Rect`；viewport 不查询终端尺寸。
工作区变化时重新换算，不从整数结果反推比例。

```c
#include "viewport.h"

Viewport v;
// 假设 s 为已初始化的 Screen *，工作区已扣除底部两行。
if (viewport_init(&v, s->workspace_width, s->workspace_height) < 0) {
    perror("viewport_init");
    return;
}
// 初始居中，宽高各占一半，带单线边框，颜色取自 config。
v.rect.style.border_color = (Color){120, 200, 255};
// 设置目标比例，不是增加量；成功后 rect 立即更新。
if (viewport_resize(&v, (Size){.height = 0.6f, .width = 0.6f}) < 0 ||
    viewport_relocate(&v, (RPOS){.row = 0.2f, .col = 0.2f}) < 0) {
    perror("viewport layout");
    return;
}
// 终端尺寸变化后，screen_resize(s) 更新工作区及其管理的全部视口。
// 如 v 是独立的视口，则用更新后的工作区尺寸单独更新它。
// 比例和样式保持不变，新的基准尺寸会保存到 v 中。
if (viewport_update_rect(&v, s->workspace_width, s->workspace_height) < 0) {
    perror("viewport_update_rect");
    return;
}
char command[8192];
int n = render_viewport(&v, command, 0, sizeof(command));
if (n >= 0) write(STDOUT_FILENO, command, (size_t)n);
```

位置比例从 0 开始，位置和尺寸的范围为 `[0, 1]`，每个方向的位置与尺寸之和
不能超过 1；实际终端坐标从 1 开始。分别对两侧边界向下取整，再相减得到宽高；
例如 99 列的左右两个半屏得到 49 列和 50 列。内部会容忍常见浮点表示误差。
四个 viewport 接口均成功返回 0，失败返回 -1 并设置 `errno`，不修改视口。
零宽/零高合法，不强制扩大窗口；绘制有边框的实际区域仍须至少 2×2。
基准宽高为 0 时保留比例并暂停相应区域的绘制，工作区恢复后可重新换算。
基准宽高超过 INT_MAX 时返回 EOVERFLOW。screen 负责扣除状态栏、命令行，
并通过 `screen_resize(s)` 将新尺寸同步给所有已登记的视口。
`screen_init()` 和 `refresh()` 都调用它；SIGWINCH 只设置标志，由主循环调用
`refresh()` 完成尺寸同步、清屏和重绘。当前主程序运行视口布局交互，状态栏暂时隔离。

## 视口堆叠链表

`Screen.view_list` 使用 `ViewportList` 双向链表，`head` 为顶层，`tail` 为底层，
`count` 记录视口数量。节点内保存 `Viewport`，调整顺序只修改链接，视口地址不变。
从 `head` 沿 `next` 可由顶到底遍历；绘制从 `tail` 沿 `prev` 由底到顶遍历。
链表包含节点的所有权信息，初始化后不能按值复制或移动链表。

- `new_viewport(s, position, size)` 按指定比例创建、置顶并聚焦窗口，
  使用 screen 当前的工作区尺寸；`position` 为 `RPOS`，`size` 为 `Size`。
  两者同时验证，失败不改变现有链表和焦点。
- `screen_focus_viewport(s, node)` 将指定节点置顶并设为焦点。
- `screen_remove_viewport(s, node)` 删除窗口；删除焦点时将焦点交给新的表头。
- `screen_resize(s)` 遍历全部节点同步布局，保留链表顺序及焦点。
- `screen_free(s)` 释放全部节点并将焦点置空，可以重复调用。

`Screen.focus` 为节点指针，使用 `s->focus->viewport` 访问当前窗口；空屏幕时为 NULL。
上述创建、聚焦和删除接口成功返回 0，失败返回 -1 并设置 errno。
`viewport_list.h` 还提供独立的插入、置顶、删除和清空接口；操作属于 screen 的节点时，
应使用 screen 接口，以便同步维护焦点。链表没有原来 16 个窗口的固定上限。

# MAIN

Open file(optional)
Register SIGINT handler(when receiving SIGINT, jump to cleanup_exit)
Register SIGWINCH handler(when terminal size changes, turn the flag need_resize to 1)

w_enter_alt_screen

Loop
    check if need resize

cleanup_exit:
    w_exit_alt_screen
    release resource

# SCREEN FRAME BUFFER

# 浮动视口交互

```sh
bash build.sh
./line
```

也可运行 `bash build_viewport.sh && ./build/viewport-demo`，使用相同的主程序入口。
启动后没有视口。按 **Ctrl+N** 在可用区域中央创建一个占约一半宽高的窗口，
自动聚焦、置顶并进入布局模式。窗口可以重叠，顶层窗口完整遮住底层内容。
亮色边框表示焦点。状态栏、命令行和窗口正文暂未接入。

| 布局模式按键 | 操作 |
| --- | --- |
| ↑ / ↓ | 上边界向上扩展 / 向下收缩 |
| Shift+↑ / Shift+↓ | 下边界向上收缩 / 向下扩展 |
| ← / → | 左边界向左扩展 / 向右收缩 |
| Shift+← / Shift+→ | 右边界向左收缩 / 向右扩展 |
| Tab / Shift+Tab | 按创建顺序向前 / 向后切换焦点，并将选中窗口置顶 |
| Enter | 进入内容模式（当前仅占位，不加载文件或运行终端） |
| F2 | 切换布局 / 内容模式；无视口时保持布局模式 |
| R | 清空所有视口，回到初始空布局 |
| Q | 在布局模式退出 |

**Ctrl+N**、**F2**、**Ctrl+Q / Ctrl+C** 在两种模式下均有效。
内容模式下的方向键和 Tab 不再调整窗口或切换焦点，后续可交给文件或终端内容。
每次边界调整移动 1 行或 1 列，手动收缩限制为 10 列、4 行，没有固定窗口数量上限。
工作区不足 10×4 时暂停新建和边界调整；初始窗口会在工作区内满足该最小尺寸。

每个视口保存相对工作区的位置和大小，链表记录图层顺序，节点创建序号决定 Tab 轮换顺序。
终端缩放时按比例重新计算整数边界，不更新比例，避免反复缩放产生累计误差。
缩放时不强制扩大窗口；有边框的实际区域不足 2×2 时暂停绘制，恢复尺寸后重新显示。

`input.c/.h` 负责统一按键解码及 screen 布局操作，`handle_key()` 返回是否需要重绘或退出，
由 main 处理输出和生命周期。`buffer_input.c/.h` 保留文档编辑，入口为 `handle_buffer_key()`。
内容模式目前只切换状态，不打开文件或终端，也不会接收正文编辑。

# 文本输入与编辑

以下是 buffer_input 模块保留的编辑行为，等待通过 viewport 的 payload 接入。
当前主程序不加载命令行文件参数。编辑入口接入后，可输入普通字符。Enter 插入 LF 换行，Backspace 删除
光标前的 UTF-8 字符，Delete 删除光标后的字符；行首退格或行尾删除可合并两行，
已有的 CRLF 换行会作为整体删除。文本以换行结尾时，最后一个空行也可编辑。
按 **Ctrl+S** 调用 `buffer_save(buffer)` 保存到 `buffer->filename`。
保存失败时发送终端响铃提示；没有文件名时暂不支持另存为。
成功返回 `0` 并清零 `modified`，失败返回 `-1`，保留原来的修改标志。
未设置文件名时保存失败。保存先独占创建同目录下的 `~文件名`，例如
`/path/notes.txt` 对应 `/path/~notes.txt`，完整写入、同步并关闭后再原子替换原文件，
最后同步父目录。已有普通文件的读写执行权限会保留。
临时文件已存在时拒绝保存，不覆盖它；正常失败会清理本次创建的临时文件。
程序崩溃可能留下临时文件，应先检查内容，再决定如何处理。
替换前失败会保留原文件；替换后若目录同步失败，文件内容已更新，
但函数仍返回失败并保留 `modified`，因为尚未确认断电持久性。
当前拒绝保存到符号链接；原子替换会更换文件 inode，其他硬链接仍指向旧内容，
所有权、ACL 等额外元数据暂不保证保留。

Tab 固定插入 `config.h` 中 `config.tab_space` 指定数量的空格（默认为 4），
光标随之右移，不写入字面制表符；配置小于等于 0 时不插入。
打开文件中已有的 Tab 会按 `tab_space` 的制表位展开显示（非正值时按 1 列处理），
渲染、横向滚动和光标定位共用显示列计算，不会改写原文件的 Tab。
光标内部仍保存字节偏移，状态栏列号显示展开后的列位置。

`get_key()` 使用 `1..255` 表示输入字节，方向键、Enter、Backspace、Delete 等
特殊键从 `256` 开始编号。`handle_key()` 在实际光标位置调用 gap buffer 编辑接口，
重建行索引后更新光标、视口并重绘。`check_cur()` 继续只负责光标校正。
存储与光标内部位置使用字节偏移，左右移动和删除按 UTF-8 码点处理；
汉字、全角标点等显示宽度通过 `wcwidth()` 计算，需使用 UTF-8 locale。
上下移动的实际位置会对齐字符边界，目标字节列保留。
复杂 emoji、组合字符等字素簇的整体移动和删除尚未实现。

# GapBuffer 使用说明

接口声明位于 `gap_buffer.h`，实现位于 `gap_buffer.c`。`Buffer.data` 使用
`GapBuffer` 存储文本，文件名、行索引、光标和视口仍由 `Buffer` 管理。

## 存储和坐标约定

```text
物理存储：hello [空闲区域 gap] world
逻辑文本：hello world
```

- gap 的物理区间为 `[gap_start, gap_end)`，不属于文本内容。
- 所有接口的 `position`、`length` 都以字节为单位，逻辑偏移从 `0` 开始。
- 文本长度为 `capacity - (gap_end - gap_start)`，通过 `gap_buffer_length()` 获取。
- `GapBuffer` 不保证文本以 `\0` 结束，也不保证逻辑文本在物理内存中连续。
  不要直接对 `data.data` 使用 `%s`、`strlen()`，也不要用物理下标访问逻辑文本。
- 接口处理字节，不自动识别 UTF-8 字符边界或终端显示宽度。

## 接口速查

以下 `g` 为 `GapBuffer *`，`N` 为当前逻辑文本长度。

| 调用 | 作用和返回值 |
| --- | --- |
| `gap_buffer_init(g)` | 初始化为空文本，不分配内存；首次使用前调用。 |
| `gap_buffer_free(g)` | 释放内存并重置，可再次使用；释放已初始化的空对象也是安全的。 |
| `gap_buffer_length(g)` | 返回逻辑文本的字节数。 |
| `gap_buffer_move(g, pos)` | 将 gap 移到逻辑位置 `pos`，文本内容不变。`0 <= pos <= N`；成功返回 `0`，越界返回 `-1`。 |
| `gap_buffer_insert(g, pos, text, len)` | 在 `pos` 前插入 `len` 字节，`pos == N` 表示追加。自动移动 gap、必要时扩容；成功返回 `0`，越界、分配失败等情况返回 `-1`。 |
| `gap_buffer_erase(g, pos, len)` | 删除逻辑区间 `[pos, pos + len)`。要求 `pos <= N` 且 `len <= N - pos`；成功返回 `0`，越界返回 `-1`。 |
| `gap_buffer_get(g, pos)` | 读取一个逻辑字节，返回 `unsigned char`；`pos >= N` 返回 `0`。文本本身可以包含零字节，因此应先检查范围。 |
| `gap_buffer_read(g, pos, out, len)` | 从 `pos` 最多复制 `len` 字节，支持跨 gap，返回实际复制数量；不会添加 `\0`。输出空间由调用方保证。 |

插入和删除会自动移动 gap，通常不需要手动调用 `gap_buffer_move()`。
光标移动也不必同步移动 gap。

调用时传入有效、已初始化的对象；插入来源 `text` 和读取目标 `out` 不应与
gap buffer 自己的存储重叠。插入、删除失败时逻辑文本不变。
不要用 `gap_buffer_init()` 重置仍持有内存的对象，应使用 `gap_buffer_free()`。

## 基本示例

```c
#include "gap_buffer.h"
#include <stdio.h>

int main(void) {
    GapBuffer g;
    gap_buffer_init(&g);

    if (gap_buffer_insert(&g, 0, "hello world", 11) != 0 ||
        gap_buffer_insert(&g, 5, "!", 1) != 0) {
        gap_buffer_free(&g);
        return 1;
    }
    // 逻辑文本：hello! world

    if (gap_buffer_erase(&g, 5, 1) != 0) {
        gap_buffer_free(&g);
        return 1;
    }
    // 逻辑文本：hello world

    unsigned char first = gap_buffer_get(&g, 0); // 'h'
    (void)first;

    char text[64];
    size_t n = gap_buffer_read(&g, 0, text, sizeof(text) - 1);
    text[n] = '\0'; // 如果需要当作 C 字符串使用，调用方补结束符
    puts(text);

    gap_buffer_free(&g);
    return 0;
}
```

将示例保存为 `example.c`，在项目根目录编译：

```sh
gcc -I. example.c gap_buffer.c -o example
./example
```

## 与 Buffer 配合

`buffer_init()`、`buffer_free()` 已包含 gap buffer 的初始化和释放，
`buffer_open()` 会加载文本并建立行索引。无需重复管理 `Buffer.data` 的生命周期。

`line_offsets[row]` 保存该行在**逻辑文本**中的起始字节偏移，`row` 从 `0` 开始。
根据当前实际光标计算编辑位置：

```c
size_t pos = 0;
if (buffer->line_count > 0) {
    pos = buffer->line_offsets[buffer->actual_cur_pos.row]
        + buffer->actual_cur_pos.col;
}
```

这里使用 `actual_cur_pos`，因为 `cur_pos.col` 在短行上可能保留超出行尾的目标列。

- 插入普通字符：`gap_buffer_insert(&buffer->data, pos, "a", 1)`。
- 插入换行：`gap_buffer_insert(&buffer->data, pos, "\n", 1)`。
- Delete：当 `pos < gap_buffer_length(&buffer->data)` 时，删除 `[pos, pos + 1)`。
- Backspace：当 `pos > 0` 时，删除 `[pos - 1, pos)`。

上面的删除示例按一个字节处理；UTF-8 文本需要先确定完整字符的字节范围。

**每次成功插入或删除后，必须调用并检查 `buffer_reindex(buffer)`。**
它重新建立动态行索引，并同步 `buffer->length`、`buffer->line_count`。
仅移动 gap 不改变逻辑文本，不需要重建索引。

```c
if (gap_buffer_insert(&buffer->data, pos, "\n", 1) != 0) {
    // 插入失败，文本未改变。
} else if (buffer_reindex(buffer) != 0) {
    // 文本已经改变，但行索引未刷新；需先处理失败，再进行依赖行索引的操作。
} else {
    // 行索引已同步；由编辑逻辑更新光标，再处理视口与重绘。
}
```

存储接口和 `buffer_reindex()` 都不会自动移动编辑光标。
目前行索引采用全文重建，后续可优化为增量更新。

# TODO: 
1. 字素簇（组合字符、复杂 emoji）的整体移动与删除
2. 多窗口
cli
3种意外关闭:
终端被关闭, ssh连接中断, 直接断电机器关机
