# 独立任务：实现虚拟终端 Payload

目标是在 Linux 下运行一个交互式 shell。每个实例独立拥有子进程、PTY 和
libvterm 屏幕，可在没有键盘输入时持续接收输出。先交付可独立测试的模块，
主程序接通后，用户可在聚焦的空视口中通过 `open vterm` 打开它。

## 分工与交付

- [ ] 本任务负责 `src/vterm/`、`tests/vterm/` 和模块 README。提供独立构建、
  测试入口，例如从仓库根运行 `make -C src/vterm test`。复用现有 TUI。
- [ ] 阅读 `src/ui/payload.h`、`src/ui/input.h`、`src/tui/tui.h`。
  对外暴露 Payload 工厂和非阻塞 I/O 接口，隐藏 libvterm 类型。
  不依赖 Editor、Buffer、Screen 或 Viewport，不保存 PayloadArea 指针。
- [ ] 先检查 `pkg-config --modversion vterm`。交接时本机未找到 vterm.pc
  或常用路径下的 vterm.h。记录实际验证的依赖版本、安装和链接方法。
  缺依赖时给出明确提示，保持主项目原有构建可用。避免将本地头文件命名为 vterm.h。
- [ ] 共享接口、根 Makefile、主循环、UI 和 CLI 由宿主接入方负责。
  交付时列出公开头文件、源文件、链接参数、测试命令及未验证项。

## 建议的模块接口

以下为建议签名，按实际实现更新 README。首版每个实例只需暴露一个 PTY master。

```c
int terminal_payload_create(Payload *out, const char *shell_path);
int terminal_poll_fd(const void *data);
short terminal_poll_events(const void *data);
PayloadResult terminal_process_io(void *data, short revents);
```

- [ ] `shell_path == NULL` 时使用有效的 `$SHELL`，否则回退到 `/bin/sh`。
  显式路径用于测试和指定 shell。首版无需解析命令字符串。
  创建失败清理已分配资源并保留 errno，成功后按 Payload 所有权约定移交。
- [ ] 可在首次收到非零正文尺寸时启动 shell，保证它从一开始就知道正确尺寸。
  未启动或已关闭的 fd 返回 -1。允许用 `revents == 0` 非阻塞检查子进程退出。
  这些接口仅供已知类型的测试调用，宿主集成时再接入通用回调。

## 终端会话与数据流

- [ ] 使用 PTY 启动带控制终端的交互式 shell，可用 `forkpty`。子进程使用
  正常终端行规程，避免继承宿主的无回显、非规范输入设置。关闭无关描述符，
  确保后启动的 shell 不持有其他会话的 master。处理 exec 失败。
- [ ] master 使用非阻塞 I/O。读到的字节交给 libvterm 解析，更新屏幕和光标。
  键盘编码结果及终端查询应答都写回对应 master。禁止把子进程原始输出
  直接转发给外层终端，避免清屏、移动光标等控制序列影响其他窗口。
- [ ] 处理短读写、EINTR、EAGAIN 和挂断。待写数据排队，有积压时才请求
  POLLOUT。每轮限制处理量，持续输出不能饿死其他窗口。挂断时先读完尾部数据。
- [ ] shell 自行退出后保留最后一屏、隐藏光标并停止监听失效 fd。
  关闭实例时释放解析器、队列和 PTY，终止并回收所属子进程。处理子进程
  不及时退出的情况，避免无限等待、僵尸进程或误回收其他实例的子进程。

## 实现 PayloadOps

- [ ] `resize` 同步 libvterm 网格和 PTY 窗口尺寸（TIOCSWINSZ），使用扣除边框
  后的行列数。零尺寸时暂停显示，保留会话并继续处理输出。恢复后重新同步。
- [ ] `handle_key` 处理普通字节、UTF-8、Enter、Tab、退格、Esc、方向键、
  Home/End、Delete 和可收到的控制键。Key 的 1..255 是输入字节，
  不要把 UTF-8 的每个字节当成独立码点再次编码。特殊键按终端模式编码。
- [ ] `render` 从屏幕网格读取字符和颜色，按 PayloadArea 的绝对起点绘制。
  支持普通字符和中文宽字符，正确处理续格、右边缘和反色。仅追加 TUI 命令，
  恢复颜色，不清除区域外内容。零尺寸无输出。遵循负 n 传播和 ENOSPC 重试约定。
  渲染必须只读，不在其中读取 PTY、推进会话或清除后续重绘所需的状态。
- [ ] `get_cursor` 将网格的零基位置换算成区域内的一基终端坐标。
  尊重应用隐藏光标的请求，越界或零尺寸时隐藏。真实光标由 Screen 统一控制。
- [ ] `destroy` 完成会话清理。首版暂缓滚动历史、鼠标、剪贴板及复杂字素簇。

## 独立验收（本任务完成标准）

- [ ] 用测试驱动创建两个实例，调用 resize、poll、process_io 和 PayloadOps。
  一个执行延迟输出，另一个持续交互。没有新按键时延迟输出仍出现，内容互不串扰。
- [ ] 在真实 PTY 中用 `stty size` 校验初始尺寸和缩放结果，覆盖缩到零再恢复。
  验证输入回显、换行、退格、中文及子进程退出后的最后一段输出。
- [ ] 用可控字节流检查颜色、光标定位和隐藏、清屏、宽字符裁剪。
  在非 (1,1) 起点验证不会擦除邻窗。小容量失败后重试与一次成功的结果一致。
- [ ] 测试无效 shell 路径、主动关闭、自然退出、反复创建销毁以及关闭其中一个
  会话后另一个仍可工作。测试设置超时，运行 ASan/UBSan 并记录结果。

## 宿主接入清单（由主线负责，不阻塞上述开发）

- [ ] Viewport 持有 Payload，计算正文区域，负责绑定、resize、先画框再画内容、
  关闭与销毁。首版可拒绝覆盖非空窗口。将工厂注册到现有 `CLI.open`，
  成功绑定返回 OPEN_CONTENT，失败释放新实例。根构建按需启用终端依赖。
- [ ] 当前 `get_key()` 只轮询 stdin。为 Payload 增加可选的通用 I/O 回调，
  主循环统一等待 stdin 和所有会话的 fd，保留按键序列超时与信号处理。
  无焦点、被遮挡、CLI 活跃时都要处理输出。合并重绘请求，关闭窗口后
  不得再用旧轮询结果访问已释放实例。
- [ ] 内容模式未绑定按键交给焦点 Payload。CLI 活跃时优先显示 CLI 光标，
  否则在内容模式查询焦点 Payload。保留现有全局快捷键。
- [ ] 当前宿主保留 ISIG，Ctrl+C 会令主程序退出。主线需确定终端聚焦时的
  中断转发策略，并验证外部 SIGINT、退出和 termios 恢复。模块测试可直接
  传入 KEY_CTRL('C')，验证能中断子终端前台任务。模块不得改动宿主信号配置。
- [ ] 联调路径为 Ctrl+N 新建窗口，Ctrl+P 进入布局模式，按 `:`，输入
  `open vterm` 并回车。验证多窗口切换、后台输出、缩放、关闭与退出。
