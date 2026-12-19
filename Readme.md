# 项目结构与构建

```text
src/
  main.c                 程序入口
  core/                  终端生命周期、libuv 事件循环和重绘调度
  config.h               编译期配置
  common.h               公共定义预留
  tui/                   底层终端绘制，不依赖 ui 或 editor
  ui/                    Screen、Viewport、双向链表、键盘输入；鼠标输入后续加入
  editor/                Buffer、GapBuffer、文档编辑输入
  vterm/                 虚拟终端 Payload、PTY 会话和 libvterm 渲染
tests/                   测试源码
build/                   各模式的对象文件、模块静态库、可执行文件和测试日志
.vscode/                 调试、构建和头文件搜索配置
```

跨模块包含使用以 `src/` 为根的路径，例如 `"tui/tui.h"`、`"ui/screen.h"`；
同模块内部可使用 `"viewport.h"` 等短路径。Makefile 统一设置 `-Isrc`。
UI 层不包含 editor 的头文件。editor 和 vterm 作为平行的内容模块，
通过统一的 viewport payload 接口接入。主程序已注册 vterm 工厂。

首次构建需准备 CMake，并运行 `git submodule update --init --recursive`。
顶层 Makefile 引入 `make/libuv.mk`，通过 CMake 构建并静态链接 libuv。
`make/libvterm.mk` 直接编译 libvterm v0.3.3，使用仓库中预生成的编码表，普通构建无需 Perl 或 libtool。
升级 libvterm 后，维护者需安装 Perl 并运行 `make regen-libvterm`，
检查 `generated/libvterm/encoding/` 下的变更，随子模块版本一起提交。
主程序自动构建并链接 libvterm。两个库的产物都放在 `build/<模式>/third_party/` 下。

模块通过 `core/event.h` 监听 fd、启停定时器并请求重绘，回调在主线程执行。
取消监听后才可关闭 fd。定时器停止后可以重启，取消监听后句柄失效。
输入由 core 批量读取，UI 逐字节解码。只有未完成的转义序列才启动 100 ms 定时器。
`KeyEvent` 同时携带语义按键和带长度的原始字节。单独 Esc 超时后成为 `KEY_ESC`，
NUL、未知序列和超时的残缺序列以 `KEY_UNKNOWN` 交付，超长序列分片交付。
原始字节由解码器持有，异步使用前须在本次同步分发中复制。

```sh
make                    # release，生成 build/release/line
make libuv              # 单独构建 libuv.a
make libvterm           # 单独构建 libvterm.a，可指定 MODE=debug 或 MODE=sanitize
make debug              # debug，生成 build/debug/line
make test               # 默认测试 release 模块
make test-pty           # Linux 伪终端集成测试，需要 Python 3.11+
make MODE=debug test    # 测试 debug 模块
make sanitize           # ASan/UBSan 构建及测试
make MODE=debug demo    # 生成 build/debug/viewport-demo
make clean              # 清理上述三种构建模式的产物
```

支持 `make -j4` 并行构建；头文件依赖由编译器的 `-MMD -MP` 自动跟踪。
三个模式的对象文件和静态库相互隔离，测试自身始终启用断言。
`tui`、`ui`、`editor` 分别生成 `libline_tui.a`、`libline_ui.a`、`libline_editor.a`。
`vterm` 生成 `libline_vterm.a`，与第三方库 `libvterm.a` 分开。测试日志位于 `build/<模式>/tests/*.log`，失败时会显示日志。
sanitizer 默认设置 `ASAN_OPTIONS=detect_leaks=0`，便于受限调试环境运行；
支持的平台可用 `ASAN_OPTIONS=detect_leaks=1 make sanitize` 开启泄漏检测。

原来的 `build.sh`、`build_viewport.sh` 仅转发到 make，不再各自维护编译命令。
VSCode 的构建任务调用 `make debug`，GDB 启动 `build/debug/line`。
Microsoft C/C++ 扩展通过 `.vscode/c_cpp_properties.json` 配置 GCC 和 `src` 搜索路径；
clangd 通过项目根目录的 `compile_flags.txt` 获取 C11、`-Isrc` 等公共参数。
两者配置相互独立；修改后可执行 `clangd: Restart language server` 刷新 clangd 诊断。

## Payload 接口

`src/ui/payload.h` 定义 viewport 内容的公共契约。`Payload` 只包含 `void *data`
和 `const PayloadOps *ops`；editor、vterm 或插件各自构造实例及操作表，UI 不判断具体类型。
每个 Viewport 按值持有一个 Payload。先设置边框，再在工厂创建实例后绑定到目标窗口。

```c
// p 为工厂成功创建的 Payload，target 为目标 Viewport*。
if (viewport_bind_payload(target, &p) < 0) {
    p.ops->destroy(p.data);
    return OPEN_FAILED;
}
return OPEN_CONTENT;
```

绑定成功清空源句柄，已有内容时返回 EBUSY。显式调用 `viewport_destroy_payload()`
可清空窗口，关闭视口和释放链表时自动销毁内容。将已绑定的视口通过
`viewport_list_push_front()` 插入链表时，成功后源视口也会清空内容，失败则保留。
渲染顺序为每个视口先画背景和边框，再画正文，然后才绘制更上层的视口。

`PayloadArea` 是调用时传入的临时正文区域，已扣除边框，包含终端绝对起点和实际行列数，
不在 payload 中重复保存。`render` 追加缓冲命令，`resize` 通知尺寸，`handle_key`
返回无变化/重绘/失败，`get_cursor` 通过现有 `Cursor` 返回光标，`destroy` 释放实例。
光标查询同样接收正文区域，将内容局部偏移换算为 `Cursor.position` 的终端实际坐标；
无需另建光标类型或让内容持有 viewport 指针。

`render`、`destroy` 必需；其余回调可为 NULL。绘制遵循 TUI 返回规则，只读实例、
限制在正文范围内，不直接写终端，允许输出容量不足后重试；零尺寸区域不输出。
`resize` 成功返回 0，失败返回 -1 并设置 errno；UI 需要处理失败后才能使用新的内容尺寸。
绑定成功后由 viewport 拥有实例，失败仍由调用方负责；临时结构副本仅借用指针，
不能因此多次销毁同一实例。正文区域、光标输出参数在调用后不得被回调保存。

# TUI

接口及实现位于 `src/tui/tui.h`、`src/tui/tui.c`。

`Cursor` 描述终端光标状态：`position` 为从 (1, 1) 开始的实际终端坐标，
`visible` 表示是否显示，`cursor_color` 和 `pattern` 表示外观。
`pattern` 沿用 `set_cur_pattern()` 的样式编号；`line_color` 保留为编辑器当前行的高亮颜色。
UI 在绘制最后一行后定位真实光标。CLI 优先，其次是内容模式下的焦点视口。布局模式、空窗口、越界或无可用正文时隐藏光标。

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

所有缓冲型 TUI 接口（`mov_cur`、`set_*`、`reset_color`、`render_*`）使用同一返回约定：
成功返回新的总字节数 `n`，不添加 NUL，恰好写满 `cap` 也成功。
容量不足返回 `-1` / `ENOSPC`，参数错误为 `EINVAL`，长度或坐标溢出为 `EOVERFLOW`。
传入负 `n` 时原样返回并保留 `errno`，便于串联调用；最终仅在 `n >= 0` 时输出。
失败后缓冲区可能已部分修改，应放弃本次输出。输出参数须满足非空 `buf`、
`0 <= n <= cap <= INT_MAX`，`n == cap` 时仅不产生输出的操作可以成功。
`render_bar` 和 `render_line` 的终点不包含在内，只接受向右或向下的轴向区间；
起终点相同不输出，反向区间、斜线返回 `EINVAL`，容量不足不再被当作成功裁剪。

## 响应式视口布局

`Viewport.position`（`RPOS`）和 `Viewport.size`（`Size`）保存相对基准工作区的
浮点比例，`Viewport.rect` 保存实际整数绘制区域及样式。`base_width/base_height`
保存调用方传入的工作区列数和行数，工作区从终端 (1, 1) 开始。
比例换算由 viewport.c 负责，tui.c 只绘制 `Rect`；viewport 不查询终端尺寸。
工作区变化时重新换算，不从整数结果反推比例。

```c
#include "ui/viewport.h"

Viewport v;
// 假设 s 为已初始化的 Screen *，工作区已扣除底部一行。
viewport_init(&v, s->workspace_width, s->workspace_height);
// 初始居中，宽高各占一半，带单线边框，颜色取自 config。
v.rect.style.border_color = (Color){120, 200, 255};
// 设置目标比例，不是增加量；成功后 rect 立即更新。
if (viewport_set_layout(&v, (RPOS){.row = 0.2f, .col = 0.2f},
                         (Size){.height = 0.6f, .width = 0.6f}) < 0) {
    perror("viewport layout");
    return;
}
// 终端尺寸变化后，screen_resize(s) 更新工作区及其管理的全部视口。
// 如 v 是独立的视口，则用更新后的工作区尺寸单独更新它。
// 比例和样式保持不变，新的基准尺寸会保存到 v 中。
viewport_update_rect(&v, s->workspace_width, s->workspace_height);
char command[8192];
int n = render_viewport(&v, command, 0, sizeof(command));
if (n >= 0) write(STDOUT_FILENO, command, (size_t)n);
```

位置比例从 0 开始，位置和尺寸的范围为 `[0, 1]`，每个方向的位置与尺寸之和
不能超过 1；实际终端坐标从 1 开始。分别对两侧边界向下取整，再相减得到宽高；
例如 99 列的左右两个半屏得到 49 列和 50 列。内部会容忍常见浮点表示误差。
`viewport_set_layout()` 是比例验证的统一入口，位置和大小一起验证；
`viewport_resize()`、`viewport_relocate()` 委托给它。成功返回 0，非法比例返回
-1 并设置 `errno = EINVAL`，失败时保持比例、实际矩形、基准尺寸和样式不变。
所有对象指针须有效；视口初始化后，不应直接修改 `position/size`，应使用上述接口。
`viewport_init()` 初始化空视口。绑定时和正文行列数变化时调用可选的 `resize`。
手动改变布局时若回调失败则回滚。终端整体缩放时 `viewport_update_rect()` 返回 -1
仍保留新几何，暂停失败实例的绘制、输入和光标，下次同步时重试，其他窗口继续更新。
基准尺寸须不超过 INT_MAX，
换算接口依赖已合法的布局，不重复检查比例。前置条件用断言辅助检查，定义 NDEBUG
后断言移除；必要的验证和实际更新不会依赖断言执行。
零宽/零高合法，不强制扩大窗口；绘制有边框的实际区域仍须至少 2×2。
基准宽高为 0 时保留比例并暂停相应区域的绘制，工作区恢复后可重新换算。
screen 只为命令行预留最后一行，
并通过 `screen_resize(s)` 将新尺寸同步给所有已登记的视口。
初始化和 SIGWINCH 触发尺寸同步。布局或堆叠变化时重建完整画面。
平时 vterm 通过 libvterm 的 damage 回调记录变化行区间，Screen 只提交变化区和
必要的上层遮挡窗口，底栏内容未变时跳过。每帧合并写出，成功后调用可选的
`presented` 确认更新。没有 `render_damage` 的 Payload 仍按完整视口绘制。
空闲后的刷新立即执行，连续请求按 16 ms 间隔合并。

详见[渲染性能记录与后续优化路线](PERFORMANCE.md)，其中包含实测数据和复测脚本。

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
`new_viewport()` 仍成功返回 0、失败返回 -1（比例错误、分配失败或创建序号溢出）。
`screen_resize()` 返回 void，只遍历一次完成尺寸换算；聚焦、删除及对应的链表接口
也返回 void，调用方须保证节点存活且属于当前链表，开发时由断言检查。
链表初始化及插入要求非空有效参数；`screen_free(NULL)`、`viewport_list_clear(NULL)`
允许作为空操作。空屏幕、零工作区、窗口达到边界都作为正常状态处理。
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
make
./build/release/line
```

也可运行 `bash build_viewport.sh && ./build/debug/viewport-demo`，使用相同的主程序入口。
启动时处于内容模式，没有视口。按 **Ctrl+P** 进入布局模式，按 **Enter** 返回内容模式。按 **Ctrl+N** 在可用区域中央创建一个占约一半宽高的窗口，
自动聚焦、置顶并进入布局模式。窗口可以重叠，顶层窗口完整遮住底层内容。
亮色边框表示焦点。视口可扩展到倒数第二行，最后一行左侧显示快捷键和英文操作说明，例如 `Ctrl+N  new viewport`。
右侧显示 `CONTENT MODE` 或 `LAYOUT MODE`。输入命令时仍显示 `LAYOUT MODE`，终端过窄时隐藏模式名。

| 布局模式按键 | 操作 |
| --- | --- |
| ↑ / ↓ | 上边界向上扩展 / 向下收缩 |
| Shift+↑ / Shift+↓ | 下边界向上收缩 / 向下扩展 |
| ← / → | 左边界向左扩展 / 向右收缩 |
| Shift+← / Shift+→ | 右边界向左收缩 / 向右扩展 |
| Ctrl+W / A / S / D | 将上 / 左 / 下 / 右边缘拉到工作区边界，其他三边不动 |
| Ctrl+方向键 | 整体移动一行或一列，保持宽高，到边界停止 |
| Ctrl+F | 当前视口铺满工作区，保留最后一行 CLI |
| Tab | 按创建顺序切换到下一个视口并置顶 |
| Enter | 进入内容模式（当前仅占位，不加载文件或运行终端） |
| `:` | 开始输入命令 |
| R / r | 清空所有视口，回到初始空布局 |

**Shift+Tab** 在所有模式下都可用。单按切回上一个使用的视口，连续按时按最近使用顺序循环。
终端通常不报告 Shift 松开事件，因此相邻两次按键间隔达到 750 毫秒或按下其他键就结束本轮切换。
可在 `src/config.h` 中调整 `ACT_RECENT` 的毫秒参数。切换保留当前模式、命令文本和光标，
提交命令时以切换后的焦点为准。

布局和内容模式下，**Ctrl+Q** 关闭焦点视口并聚焦下一层。关闭最后一个视口后回到空布局，再按无操作。
q、Q 和 F2 在布局模式下无操作，内容模式下交给焦点视口。
要退出 line，按 Ctrl+P 进入布局模式，输入 `:exit` 或 `:quit` 并回车。
每次边界调整移动 1 行或 1 列，手动收缩限制为 10 列、4 行，没有固定窗口数量上限。
工作区不足 10×4 时暂停新建和边界调整；初始窗口会在工作区内满足该最小尺寸。

每个视口保存相对工作区的位置和大小，链表记录图层顺序，节点创建序号决定 Tab 轮换顺序。
终端缩放时按比例重新计算整数边界，不更新比例，避免反复缩放产生累计误差。
缩放时不强制扩大窗口；有边框的实际区域不足 2×2 时暂停绘制，恢复尺寸后重新显示。

### 底部命令行

布局模式下按 `:` 开始输入命令。左右方向键移动光标，Home / End 跳到首尾，
Backspace / Delete 删除前后字符。按 Enter 提交，按 `:` 或 Esc 放弃输入。
取消或提交普通命令后仍在布局模式，可立即用方向键调整视口，再按 Enter 返回内容模式。
例如按 Ctrl+P，输入 `:help`，按 Enter 查看帮助。冒号用于取消，不能作为参数输入。
输入命令期间 Ctrl+N、Ctrl+P、Ctrl+Q 和 F2 均无操作，q 和 Q 作为普通文本输入。
运行期间外层终端关闭 ISIG，Ctrl+C、Ctrl+Z 和 Ctrl+\ 作为控制字节进入按键路由。
外部发送的 SIGINT 和 SIGTERM 仍会触发正常退出并恢复原有终端设置。

命令区分大小写，支持最多 511 个可打印 ASCII 字符。长行随光标横向滚动，
缩放不清空输入。超长或输入非 ASCII 时提示符变为 `!`，本次提交会报错，
请取消后重新输入。命令不会交给 shell。

| 命令 | 行为 |
| --- | --- |
| `help` | 显示命令用法 |
| `new` | 同 Ctrl+N，创建并聚焦新视口，进入布局模式 |
| `close` | 关闭当前视口，聚焦下一层；关闭最后一个后回到空布局 |
| `quit` / `exit` | 退出 line，无需焦点，不接受参数 |
| `open <type> [args]` | 请求在当前视口打开内容，需要已有焦点 |

按 Ctrl+N 创建视口，输入 `:open vterm` 并回车即可启动交互式 Shell。
可用 `:open vterm /bin/sh` 指定可执行文件路径，参数整体作为路径处理。
已有内容的视口拒绝覆盖。Shell 中的 `exit` 结束该会话并保留最后一屏，
Ctrl+Q 关闭视口。按 Ctrl+P 回到布局模式后，`:exit` 退出 line。

装配层设置 `screen.cli.open` 和借用的 `open_context`。回调接收上下文、目标视口、
类型和剩余参数，返回 `OPEN_CONTENT` 进入内容模式，`OPEN_OK` 保持模式。

### 修改快捷键

编辑 `src/config.h` 的 `bindings[]` 后运行 `make`。每项依次配置作用范围、按键、
动作、整数参数和英文提示。例如把 `ACT_NEW` 的 `KEY_CTRL('N')` 改为
`KEY_CTRL('B')`，底部按键名会自动变为 `Ctrl+B`。逐格调整边界的参数为 ±1，`ACT_MOVE` 和 `ACT_EXTEND` 使用 `DIR_UP/LEFT/DOWN/RIGHT`，
轮换参数为 1（向前）或 -1（向后）。Tab、Enter、Backspace 与部分 Ctrl
组合共用终端字节，应使用对应的特殊键常量。

CLI 中显式绑定的字符优先，其余可打印字符作为文本输入。其余按键先查当前范围（`CTX_LAYOUT`、`CTX_CONTENT` 或
`CTX_CLI`），布局和内容模式再查 `CTX_VIEW`，最后查 `CTX_GLOBAL`。
相同范围内重复绑定取第一条。宿主已匹配的动作即使无效果也不会转发。
内容模式未匹配的按键交给焦点视口的 Payload，包括输入 `exit` 和回车。
将某项绑定从 `CTX_VIEW` 改为 `CTX_LAYOUT` 可在内容模式下让出该按键。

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

`key_decoder_feed()` 使用 `1..255` 表示输入字节，方向键、Enter、Backspace、Delete 等
特殊键从 `256` 开始编号。`handle_buffer_key()` 在实际光标位置调用 gap buffer 编辑接口，
重建行索引后更新光标、视口并重绘。`check_cur()` 继续只负责光标校正。
存储与光标内部位置使用字节偏移，左右移动和删除按 UTF-8 码点处理；
汉字、全角标点等显示宽度通过 `wcwidth()` 计算，需使用 UTF-8 locale。
上下移动的实际位置会对齐字符边界，目标字节列保留。
复杂 emoji、组合字符等字素簇的整体移动和删除尚未实现。

# GapBuffer 使用说明

接口声明位于 `src/editor/gap_buffer.h`，实现位于 `src/editor/gap_buffer.c`。`Buffer.data` 使用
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
#include "editor/gap_buffer.h"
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
gcc -Isrc example.c src/editor/gap_buffer.c -o example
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
