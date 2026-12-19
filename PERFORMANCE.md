# Line 渲染性能记录

## 从整屏刷新改为按变化行刷新

此前在 vterm 中输入一个字符，即使只有一行发生变化，Line 也会先发送清屏指令 `ESC[2J`，再分次写出视口背景、边框、全部内容和底栏。宿主终端可能在两次写入之间显示空白画面，连续输入时就容易闪屏。

现在，布局稳定时，vterm 只重画发生变化的行。Screen 处理窗口遮挡、底栏和光标，把本帧的 ANSI 指令合并写出。启动、改变布局等操作仍会触发完整重绘。

### 实测结果

在 Linux 上运行 release 版本，宿主伪终端（PTY）为 160 列 × 45 行，子 shell 为无提示符的 `/bin/sh`。每次输入一个 ASCII 字符，等回显结束后再输入下一个。

| 单字符回显场景 | 优化前输出 | 优化后输出 | 输出量降幅 | 清屏次数 |
| --- | ---: | ---: | ---: | ---: |
| 默认居中视口 | 4,805 B | 143 B | 97.0% | 1 → 0 |
| 全屏视口 | 16,334 B | 219 B | 98.7% | 1 → 0 |

全屏视口占 160 列 × 44 行，最后一行留给 CLI，扣除边框后内容区为 158 列 × 42 行。单字符回显仍会绘制一整行，因此宽窗口的输出量更大。

同一次测试中，启动、打开默认 vterm、切换全屏分别输出 57 B、4,805 B、16,334 B，各清屏一次。这些操作可用来核对完整重绘路径。

以上统计的是 Line 发给宿主 PTY 的字节数，包含 ANSI 控制序列。降幅仅代表这两个场景的输出量变化。CPU 占用、帧率和端到端输入延迟需要单独测量。

## 已实现的机制

| 模块 | 改动与职责 |
| --- | --- |
| [应用事件循环](src/core/app.c) | 去掉每次刷新前的无条件清屏。空闲后首次请求立即执行，连续请求在 16 ms 的帧间隔内合并，由定时器提交待处理的刷新。实际帧率取决于负载。 |
| [Viewport](src/ui/viewport.c) · [定义](src/ui/viewport.h) | 重新计算布局、绑定或移除内容时设置 `layout_dirty`，让 Screen 知道旧画面需要重建。 |
| [Screen](src/ui/screen.c) · [定义](src/ui/screen.h) · [链表节点](src/ui/viewport_list.h) | 用 `rebuild` 控制完整重绘，用 `painted` 记录本帧哪些窗口产生了输出。复用帧缓冲区，缓存底栏和光标状态。 |
| [Payload 接口](src/ui/payload.h) | 保留完整绘制接口 `render`，新增可选的 `render_damage` 和 `presented`。未提供增量绘制的 Payload 仍可按完整视口绘制。 |
| [vterm 状态](src/vterm/internal.h) · [回调](src/vterm/terminal.c) · [绘制](src/vterm/render.c) | 通过 libvterm 的 `VTERM_DAMAGE_ROW` 和 `damage` 回调收集变化行。完整绘制和增量绘制共用 `render_rows`。 |

### 一次回显如何到达屏幕

1. vterm 解析子进程的 PTY 输出，调用 `vterm_screen_flush_damage`。回调把变化行合并为左闭右开区间 `[dirty_start, dirty_end)`，`dirty_end == 0` 表示没有待绘制的行。
2. Screen 检查是否需要重建画面。首次绘制、终端尺寸变化、窗口增删、堆叠顺序变化或布局失效时，清屏并从底层到顶层完整绘制。
3. 增量刷新时，完全被某一个不透明上层窗口覆盖的窗口可以跳过绘制，其 PTY 数据仍继续解析。如果下层窗口本帧产生了输出，且它的视口矩形与上层相交，就完整重画该上层窗口，避免下层内容穿透。
4. 底栏内容未变时跳过文字输出，变化时清掉末行旧内容再绘制。最后恢复光标，CLI 获得焦点时优先使用 CLI 光标。
5. Screen 写出本帧指令，处理短写和 `EINTR`。整帧写出成功后，才对实际绘制且尺寸同步成功的 Payload 调用 `presented`，由 vterm 清除已提交的变化行。绘制或写出失败时，下一帧重建画面。

**扩展 Payload 时要保留提交时机。** `render_damage` 没有变化时返回原偏移量 `n`。缓冲区不足时 Screen 会扩容并重试，因此绘制函数必须允许重复调用，不能提前清掉变化标记。当前帧缓冲区保存 ANSI 指令，写出可能需要多次系统调用。

## 如何复测

在仓库根目录运行 `make`，再用 Python 3.11 或更新版本执行以下脚本。它依次启动 Line、按 Ctrl+N 新建视口、执行 `:open vterm`、输入两个字符、按 Ctrl+P 和 Ctrl+F 后回车进入全屏内容区，再输入两个字符并退出。

```python
import os
import pty
import select
import subprocess
import termios

master, slave = pty.openpty()
termios.tcsetwinsize(slave, (45, 160))
proc = subprocess.Popen(
    ["build/release/line"], stdin=slave, stdout=slave, stderr=slave,
    env=dict(os.environ, SHELL="/bin/sh", PS1="", ENV=""),
)

def measure(keys):
    if keys:
        os.write(master, keys)
    data = bytearray()
    while select.select([master], [], [], 0.05 if data else 1.0)[0]:
        data.extend(os.read(master, 65536))
    print(repr(keys), len(data), data.count(b"\x1b[2J"))

try:
    print("输入  输出字节数  清屏次数")
    for keys in (b"", b"\x0e:open vterm\r", b"a", b"b",
                 b"\x10\x06\r", b"c", b"d", b"\x10:exit\r"):
        measure(keys)
    proc.wait(timeout=2)
finally:
    if proc.poll() is None:
        proc.kill()
        proc.wait()
    os.close(master)
    os.close(slave)
```

脚本以 50 ms 无新输出作为一次采样结束的近似条件。机器负载较高时可延长等待时间。当前版本可复测优化后数据，优化前数字为当时的测量记录。比较后续版本时应保持终端尺寸、配置、shell 和输入序列一致。

回归检查使用 `make test`、`make sanitize`、`make test-pty`、`make MODE=sanitize test-pty` 和 `make -C src/vterm test`。重点关注以下用例。

- [vterm 集成测试](tests/test_vterm_pty.py) 检查普通回显不清屏、不重复输出底栏，并在 100 × 25 的测试环境下要求 `typing` 回显小于 1,500 B。还检查遮挡和重新露出后的画面。
- [窗口堆叠测试](tests/test_screen_stack.c) 检查绘制顺序，以及空窗口画面不变时重复刷新没有新增输出。
- [尺寸变化测试](tests/test_screen_resize.c) 检查终端尺寸变化后的视口同步。

## 后续优化路线（尚未实现）

先补充测量，再根据主要开销选择改动。每一步都应保留完整重绘作为恢复路径。

| 优先顺序 | 适用场景与现有限制 | 可选方案与验证重点 |
| --- | --- | --- |
| 1. 建立可比较的基线 | 单字符样本无法反映持续滚屏、快速粘贴或多个窗口同时输出 | 固定输入和窗口布局，分别记录每秒帧数、每帧输出字节数、CPU 时间和输入到首次回显的 P95 延迟。分开统计完整重绘与增量刷新。 |
| 2. 分离不连续的变化行 | 同一帧只改第 2 行和第 30 行，当前会画 29 行 | 用位图或多个区间保存变化行，合并相邻行。该样例应只绘制 2 行，同时比较整屏滚动时的额外开销。 |
| 3. 缩小行内绘制范围 | 宽窗口中只改一列也会重画整行 | 保留每行变化列范围，必要时调整 libvterm 的 damage 合并粒度。覆盖新旧宽字符占用的所有列，验证汉字替换为半角字符、删除行尾和颜色变化无残留。 |
| 4. 精细处理遮挡和布局 | 当前按整个视口判断相交，多窗口最坏需要两两比较。移动或关闭窗口会重建整屏 | 先用实际变化区与上层窗口求交，再考虑只重绘移动前后或关闭后暴露的区域。用多层重叠、切换焦点、连续缩放验证结果与完整重绘一致。 |
| 5. 接入编辑器 | 编辑器接入 Payload 后也会有局部变化 | 复用 `render_damage` 和 `presented`。光标跨行时更新新旧高亮行，插入换行或滚动时扩大更新范围。 |
| 6. 评估前后帧差分 | 若以上措施后，重复输出相同内容仍占主要开销 | 再考虑维护两份终端单元格网格，比较字符、宽度和样式，只输出差异。先衡量内存与逐格比较成本，写出失败或尺寸变化后使缓存失效并重新同步。 |
