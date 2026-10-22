#ifndef __CONFIG__
#define __CONFIG__

#include "sk_tui.h"

typedef struct config {
    Color state_bar_bg;
    Color state_bar_txt;
    int fold_line;
    int line_no;
    int tab_space; // Tab 固定插入的空格数；小于等于 0 时不插入
    Cursor cursor_config;
} Config;

// 编译期配置：修改后重新编译生效。
static const Cursor cursor_config = {
    .cursor_color = {0xA0, 0xDD, 0x33},
    .line_color = {0x33, 0x66, 0x12},
    .pattern = 1
};

static const Config config = {
    .state_bar_bg = {0xA0, 0xDD, 0x33},
    .state_bar_txt = {0, 0, 0},
    .fold_line = 0,  // 预留，尚未接入
    .line_no = 0,    // 预留，尚未接入
    .tab_space = 4,
    .cursor_config = cursor_config
};

#endif
