#ifndef LINE_EVENT_H
#define LINE_EVENT_H

#include <stdint.h>

// 所有调用和回调都在主线程。注册失败返回 NULL，更新失败返回 -1，设置 errno。
typedef struct EventLoop EventLoop;
typedef struct EventWatcher EventWatcher;
typedef void (*EventCallback)(void *data, int events);
typedef void (*RedrawCallback)(void *data);

enum { EVENT_READ = 1, EVENT_WRITE = 2, EVENT_ERROR = 4, EVENT_TIMEOUT = 8 };

EventLoop *event_loop_create(RedrawCallback redraw, void *data);
void event_run(EventLoop *loop);
void event_stop(EventLoop *loop);
void event_loop_destroy(EventLoop *loop); // 仅在循环外调用
void event_request_redraw(EventLoop *loop); // 同一轮的多次请求合并

// fd 归调用方所有，注册后变为非阻塞。每个 fd 只能注册一次，关闭前先取消监听。
EventWatcher *event_watch_fd(EventLoop *loop, int fd, int events,
                             EventCallback callback, void *data);
int event_update_fd(EventWatcher *watcher, int events);

// 创建未启动的定时器。repeat_ms 为 0 表示单次，重新启动会替换旧期限。
EventWatcher *event_timer(EventLoop *loop, EventCallback callback, void *data);
int event_timer_start(EventWatcher *timer, uint64_t delay_ms, uint64_t repeat_ms);
void event_timer_stop(EventWatcher *timer);
// 允许在回调中取消自身，返回后不再访问 data，watcher 立即失效。
void event_unwatch(EventWatcher *watcher);

#endif
