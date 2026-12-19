#ifndef LINE_VTERM_TERMINAL_H
#define LINE_VTERM_TERMINAL_H

#include "core/event.h"
#include "ui/payload.h"

// out 为空。成功后由调用方持有，绑定后转交 Viewport。loop 须存活到 destroy。
// 复制可选的 shell 路径，首次非零 resize 才启动并报告 exec 错误。
int terminal_payload_create(Payload *out, EventLoop *loop, const char *shell_path);

#endif
