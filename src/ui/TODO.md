# Input 任务：宿主快捷键、退出命令和 KeyEvent 解码

## 分工和交接顺序

1. Input agent 先按下表完成快捷键和 CLI 修改，使用现有接口跑一遍测试。
2. Input agent 在 `src/ui/input.h` 定义下方 KeyEvent 和 KEY_UNKNOWN，告知主线类型已就绪。
   随后修改 `src/ui/input.c`、解码声明和 UI 测试。保留 Key 枚举原有成员的数值，
   暂不引入修饰键位掩码。配置和 CLI 分别由你修改 `src/config.h`、`src/ui/cli.c`。
3. 主线负责 `src/core/app.c` 的分发和 100 ms 超时、`src/ui/viewport.c/.h`、
   `src/ui/payload.h`、`src/vterm/`、`tests/test_payload.c`、`tests/vterm/` 和构建。
   Input agent 不修改这些文件，不改变 termios、libuv、Editor 和 TUI。
4. 两侧签名切换期间可能暂时无法全量编译。不要为此丢弃原始字节、添加临时兼容层
   或改动对方文件。交接时说明已完成项和待联调项，由主线最终跑全部测试。

## 默认行为

| 操作 | 布局模式 | 内容模式 | line 的 CLI 输入期间 |
| --- | --- | --- | --- |
| Ctrl+N | 新建视口 | 新建视口 | 忽略 |
| Ctrl+P | 进入布局模式 | 进入布局模式 | 忽略 |
| Ctrl+Q | 关闭焦点视口 | 关闭焦点视口 | 忽略，保留命令和焦点 |
| Shift+Tab | 切换最近视口 | 切换最近视口 | 沿用现有全局切换，保留输入 |
| q、Q | 无操作 | 交给焦点 Payload | 普通文本 |
| F2 | 无操作 | 交给焦点 Payload | 无操作 |

- [ ] 在 `src/config.h` 将 Ctrl+Q 从 CTX_GLOBAL / ACT_QUIT 改成 CTX_VIEW / ACT_CLOSE，
  英文提示用 `close viewport`。去掉布局模式 q、Q 的退出绑定。保留 F2 解码。
- [ ] 复用 `src/ui/input.c` 的 ACT_CLOSE 和现有映射匹配。关闭后聚焦下一层，
  最后一个关闭后进入空布局，空工作区再按 Ctrl+Q 无操作。每个实例只销毁一次。
- [ ] 宿主绑定优先于 Payload。仅未匹配的内容按键转交焦点 Payload。
  即使匹配的动作无效果，也不重复转发。用户可将 CTX_VIEW 改为 CTX_LAYOUT
  让出对应按键，避免在解码或路由中硬编码 Ctrl+N/Q/P。
- [ ] 在 `src/ui/cli.c` 增加 `exit` 作为 `quit` 的别名。两者均无参数、无需焦点，
  复用 ACT_QUIT，更新 help。保留 `close`。只有宿主 CLI 解析命令，
  内容模式下输入 `exit` 和回车由 Payload 接收。外部 SIGINT、SIGTERM 退出逻辑保持原样。
- [ ] 更新根目录 Readme.md 的快捷键、CLI 用法和退出说明。未保存文档或运行中
  任务的关闭确认留待后续设计，本次不扩展生命周期接口。

## KeyEvent 共同接口

Input agent 在 `src/ui/input.h` 包含 `<stddef.h>`，在 KEY_F2 之后追加 KEY_UNKNOWN。
以下是双方最终使用的接口。保留零初始化的 KeyDecoder 和 KEY_INITIAL 空闲状态。

```c
typedef struct KeyEvent {
    Key key;
    const unsigned char *bytes;
    size_t length;
} KeyEvent;

KeyEvent key_decoder_feed(KeyDecoder *decoder, unsigned char byte);
KeyEvent key_decoder_timeout(KeyDecoder *decoder);
InputAction handle_key(const KeyEvent *event, struct Screen *screen);
```

主线提供 `viewport_handle_key(Viewport *v, const KeyEvent *event)` 和
`PayloadOps.handle_key(void *data, const KeyEvent *event)`，返回值仍为 PayloadResult。
所有事件同步分发，接收方不保存事件或 bytes 指针。异步发送由终端模块自行复制。

## Input agent 的解码和路由工作

- [ ] 每次 feed 消费一个字节。没有事件时返回 `(KeyEvent){0}`，KEY_NONE 仅表示无事件。
  实际输入产生的事件必须带完整原始字节和显式长度，包括 ESC、CSI/SS3 前缀和 NUL。
  bytes 由解码器持有，至少到同一解码器下次 feed 或 timeout 前有效。不得用 strlen
  判断输入长度，也不能返回指向局部变量的指针。
- [ ] 保留已有按键语义和解码表。CR/LF 均可映射 KEY_ENTER，08/7F 均可映射
  KEY_BACKSPACE，但原始字节必须分别保留。普通 UTF-8 按字节处理，不重复编码。
  NUL 用 KEY_UNKNOWN 加单字节 00 表示。不要将未知序列当成 KEY_NONE 丢弃。
- [ ] 单独 Esc 超时返回 KEY_ESC。Alt+j 返回一个 KEY_UNKNOWN 事件，字节为 1B 6A。
  未识别的完整 CSI/SS3 和超时的残缺序列以 KEY_UNKNOWN 交付。连续 Esc 先交付前一个，
  后一个继续等待。遇到新的 ESC 时保留待解析前缀。超长序列采用有界分片，
  直到序列结束或超时，不能把分片中的普通字母误当宿主快捷键。每次至多返回一个事件，
  允许已返回事件时仍有待处理状态。空闲超时不重复发送。
- [ ] `handle_key` 仅用 event->key 匹配 Binding、处理 CLI 和布局。忽略 KEY_NONE。
  未绑定的内容输入连同原始字节交给 viewport_handle_key，KEY_UNKNOWN 也要转发。
  CLI 和布局模式不执行未知序列。保留现有 PayloadResult 到 InputAction 的转换。

## 验收

- [ ] 更新 tests/test_bindings.c、test_layout_input.c、test_cli.c 中旧的退出预期。
  覆盖两种退出命令、带参数拒绝、CLI 中 Ctrl+Q 不丢输入、无焦点及最后一个窗口。
- [ ] Input agent 更新 `tests/test_decode.c`、`tests/test_input.c` 的解码测试，
  以及 `tests/test_layout_input.c`、`tests/test_cli.c` 中的 handle_key 调用。
  同时断言语义和原始字节，覆盖上述边界、分批到达的方向键、连续 Esc 和超长序列。
  将各事件的 bytes 按顺序拼接，确认超时收尾后与输入逐字节一致。
- [ ] 主线在 tests/test_payload.c 验证宿主按键不泄漏、F2 和 q/Q 正常转交、
  未知事件及 NUL 完整到达焦点实例，并在终端测试中验证字节转发与特殊键重编码。
- [ ] 更新 tests/test_cli_pty.py。原来的末尾 Ctrl+Q 应只关闭视口，验证进程仍响应，
  再从布局模式输入 `:exit` 并回车，检查退出及终端恢复。保留信号退出测试。
- [ ] 运行 `make test`、`make test-pty` 和 `make sanitize`，报告结果。
