#ifndef LINE_VTERM_IO_H
#define LINE_VTERM_IO_H

#include "core/event.h"
#include "session.h"

// 模块内部接口。回调借用本次输出，可排队写回应答，不可在回调内销毁实例。
typedef void (*TerminalOutput)(void *data, const char *bytes, size_t len);

typedef struct {
    TerminalSession session;
    EventLoop *loop;
    EventWatcher *watch, *timer;
    TerminalOutput output;
    void *data;
    char *queue;
    size_t offset, pending, capacity;
    int error; // 异步错误的 errno，正常 EOF 为 0
} TerminalIO;

// 成功后地址须保持稳定，loop 必须比 io 存活更久。
int terminal_io_start(TerminalIO *io, EventLoop *loop, const char *shell,
                      size_t rows, size_t cols, TerminalOutput output, void *data);
// 成功时复制全部字节，失败时不追加。由事件循环分批发送。
int terminal_io_send(TerminalIO *io, const char *bytes, size_t len);
void terminal_io_close(TerminalIO *io);

#endif
