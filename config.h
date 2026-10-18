#ifndef __CONFIG__
#define __CONFIG__

#include "sk_tui.h"

typedef struct config {
    Color state_bar_bg;
    Color state_bar_txt;
    int fold_line;
    int line_no;
} Config;

// 编译期配置：修改后重新编译生效。
static const Config config = {
    .state_bar_bg = {0xBC, 0xFF, 0x55},
    .state_bar_txt = {0, 0, 0},
    .fold_line = 0,  // 预留，尚未接入
    .line_no = 0,    // 预留，尚未接入
};

#endif
