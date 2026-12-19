# 虚拟终端 Payload

第一阶段由 `session.c` 和内部头文件 `session.h` 提供 Linux PTY 会话。
使用 `openpty`、`login_tty` 和 `close_range(..., CLOSE_RANGE_CLOEXEC)`，链接 `-lutil`。
第二阶段由 `io.c` 和内部头文件 `io.h` 接入 `core/event.h`。
独立测试通过根 Makefile 构建事件循环、TUI、libuv 和 libvterm。
需要 CMake，并在仓库根目录执行 `git submodule update --init --recursive`。
已验证 libuv v1.52.1 和 libvterm v0.3.3。编码表已随仓库提供，无需系统安装 libvterm、Perl 或 libtool。
测试使用 Linux 的 /proc、/bin/sh 和常用命令 stty、timeout、sleep、head、od、yes。

从仓库根目录运行

```sh
make -C src/vterm test
make -C src/vterm MODE=release test
make -C src/vterm sanitize
```

测试使用真实 PTY 和 poll，覆盖初始尺寸、零尺寸恢复、回显、退格、中文、
自然退出后的尾部输出、并行会话隔离、无效路径以及重复关闭和回收。
ASan/UBSan 默认关闭泄漏检测，支持的环境可用
`ASAN_OPTIONS=detect_leaks=1 make -C src/vterm sanitize` 开启。

## 生命周期

- 在首次获得非零正文尺寸时调用 `session_start`。传 NULL 时优先使用可执行的
  绝对路径 $SHELL，否则使用 /bin/sh。子进程以 -i 启动，TERM 为 xterm-256color。
  启动同步等待 exec 结果，失败保留 errno。
- 调用方借用 master 监听读写。单次读写可能返回 EAGAIN 或短计数，调用方保留未写完的字节。
  `session_resize` 接收行数和列数，任一为零时保留上次有效尺寸。
- `session_reap` 仅检查并回收本会话的子进程。结束后继续读取到 EOF。
  取消监听后调用 `session_close`，关闭 master 并强制终止和回收仍存活的 Shell。

## 异步会话

- `terminal_io_start` 启动会话，借用宿主 EventLoop，注册 PTY 和每 50 ms 检查退出状态的定时器。
  实例地址须保持稳定。输出回调同步消费字节，可用 `terminal_io_send` 排队应答。
  禁止保存回调缓冲区或在回调内销毁会话。
- 每次就绪回调最多读取 64 KiB，最多写一次且不超过 64 KiB。仅队列非空时监听可写。
  读到输出、发生挂断或回收子进程后请求宿主重绘。异步错误记录在 `TerminalIO.error`。
- `session.pid == 0` 表示子进程已回收，`session.master == -1` 表示 PTY 已关闭。
  两者独立处理，子进程先退出时仍继续读尾部输出。销毁循环前调用 `terminal_io_close`。
- `test_io` 在同一个循环中运行两个真实 Shell，验证延迟输出、持续输出时的交互、
  关闭后的回调取消，以及 256 KiB 二进制数据的排队和逐字节回读。

## 宿主接入

公开头文件为 `vterm/terminal.h`，仅暴露以下工厂。

```c
int terminal_payload_create(Payload *out, EventLoop *loop, const char *shell_path);
```

- 传入空 Payload 和借用的事件循环。成功后将 Payload 交给
  `viewport_bind_payload`。绑定失败时调用方执行 `payload.ops->destroy(payload.data)`。
  成功绑定后由 Viewport 负责销毁，必须早于事件循环销毁。终端不持有 Viewport 或 PayloadArea。
- 工厂复制显式路径。首次非零 resize 通过 PTY 启动 Shell，此时才报告路径或 exec 错误。
  后续零尺寸暂停显示，继续解析后台输出。子进程退出后隐藏光标并保留最后一屏。
- 编译 `src/vterm/` 下的 `terminal.c`、`input.c`、`render.c`、`io.c` 和 `session.c`，
  使用 `-Isrc -Ithird_party/libvterm/include`。在模块对象之后链接宿主的 `event.o`、
  `libline_tui.a`、`libvterm.a`、`libuv.a` 和 `-pthread -ldl -lrt -lm -lutil`。
- `handle_key` 同步借用 KeyEvent。普通字节、KEY_UNKNOWN 分片、LF、BS 和 DEL
  按实际长度复制进发送队列，保留 NUL。CR、方向键等交给 libvterm 按子终端模式编码。
  输入事件的 bytes 必须包含对应的原始输入，不能只传键名。
- libvterm 维护 UTF-8 主屏和备用屏，
  查询应答写回所属会话。默认颜色沿用 config。单列时 PTY 上报一列，解析器为双宽字符
  至少保留两列，显示和光标限制在实际区域内。复杂字素簇、历史、鼠标和剪贴板暂缓。

## 验证范围

Debug、Release 和 ASan/UBSan 下三组测试均通过，当前环境未验证 LeakSanitizer。
`test_terminal` 通过真实 PTY 检查双会话、后台输出、查询应答、中文输入和 Ctrl+C
中断前台任务，并用可控输入检查颜色、反色、宽字符、清屏、光标和 ENOSPC 重试。
根目录运行 `make test-pty` 验证宿主打开终端、会话切换、Ctrl+C 中断及退出恢复。
