#ifndef LINE_VTERM_SESSION_H
#define LINE_VTERM_SESSION_H

#include <stddef.h>
#include <sys/types.h>

// 模块内部独占资源，不可复制。master 供事件循环借用，关闭前必须取消监听。
typedef struct {
    int master;
    pid_t pid;
} TerminalSession;

// out 不持有活动会话。初始尺寸必须非零，失败返回 -1 并设置 errno。
int session_start(TerminalSession *out, const char *shell, size_t rows, size_t cols);
// 零尺寸保留上次有效窗口大小。
int session_resize(TerminalSession *s, size_t rows, size_t cols);
// 单次非阻塞传输，重试 EINTR。短写和 EAGAIN 由调用方处理。读取返回 0 表示 EOF。
ssize_t session_read(TerminalSession *s, void *buf, size_t len);
ssize_t session_write(TerminalSession *s, const void *buf, size_t len);
// 非阻塞检查，返回 1 已退出、0 仍运行、-1 错误。退出后仍可读取 master 尾部数据。
int session_reap(TerminalSession *s);
void session_close(TerminalSession *s);

#endif
