# TUI
sk_tui.c
sk_tui.h

# MAIN
Open file(optional)
Register SIGINT handler(when receiving SIGINT, jump to cleanup_exit)
Register SIGWINCH handler(when terminal size changes, turn the flag need_resize to 1)

enter_alt_screen

Loop
    check if need resize

cleanup_exit:
    exit_alt_screen
    release resource

# SCREEN FRAME BUFFER

# 文本输入与编辑

在终端运行程序后，可直接输入普通字符。Enter 插入 LF 换行，Backspace 删除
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
光标行
