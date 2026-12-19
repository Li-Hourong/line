#ifndef LINE_CLI_H
#define LINE_CLI_H

#include "input.h"
#include <stdbool.h>
#include <stddef.h>

struct viewport;
typedef enum OpenResult { OPEN_UNAVAILABLE, OPEN_FAILED, OPEN_OK, OPEN_CONTENT } OpenResult;
// 装配层负责查找类型和绑定。目标与字符串仅在调用期间借用。
typedef OpenResult (*OpenHandler)(void *context, struct viewport *target,
                                  const char *type, const char *args);

typedef struct CLI {
    bool active;
    char text[512];
    size_t length, cursor;
    const char *input_error;
    char message[256];
    OpenHandler open;
    void *open_context; // 借用，生命周期由装配层管理
} CLI;

InputAction cli_insert(CLI *cli, Key key);
InputAction cli_action(struct Screen *screen, Action action);

#endif
