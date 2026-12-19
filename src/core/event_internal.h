#ifndef LINE_EVENT_INTERNAL_H
#define LINE_EVENT_INTERNAL_H
#include "event.h"
#include <uv.h>

// 仅供 core 内部的终端和信号监听使用。
struct EventLoop {
    uv_loop_t uv;
    uv_async_t redraw;
    RedrawCallback draw;
    void *data;
};
#endif
