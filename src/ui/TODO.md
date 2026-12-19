# Input 任务：区分关闭视口与退出 line

本轮只改宿主按键映射、CLI 命令、相关文档和测试。保留现有 Key、解码器、
PayloadOps、termios 和 libuv 接口。原始字节保留方案另行讨论。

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

## 验收

- [ ] 更新 tests/test_bindings.c、test_layout_input.c、test_cli.c 中旧的退出预期。
  覆盖两种退出命令、带参数拒绝、CLI 中 Ctrl+Q 不丢输入、无焦点及最后一个窗口。
- [ ] 用 tests/test_payload.c 的模拟实例验证宿主按键不会泄漏到内容，F2、q/Q、
  普通输入仍能转交。无需等待具体 Terminal 或 Editor 工厂注册。
- [ ] 更新 tests/test_cli_pty.py。原来的末尾 Ctrl+Q 应只关闭视口，验证进程仍响应，
  再从布局模式输入 `:exit` 并回车，检查退出及终端恢复。保留信号退出测试。
- [ ] 运行 `make test`、`make test-pty` 和 `make sanitize`，报告结果。
