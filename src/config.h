#ifndef __CONFIG__
#define __CONFIG__

#include "tui/tui.h"

typedef struct config {
    Color state_bar_bg;
    Color state_bar_txt;
    Color global_bg;
    Color global_fg;
    Color margin_bg;
    Color margin_fg;

    int fold_line;
    int line_no;
    int tab_space; // Tab 固定插入的空格数；小于等于 0 时不插入
    Cursor cursor_config;
} Config;

// 编译期配置：修改后重新编译生效。
// static const Cursor cursor_config = {
//     .cursor_color = {0xA0, 0xDD, 0x33},
//     .line_color = {0x33, 0x66, 0x12},
//     .pattern = 1
// };

static const Cursor cursor_config = {
    .cursor_color = {0x40, 0x90, 0xF7},
    .line_color = {0x25, 0x4F, 0x78},
    .pattern = 1
};


static const Config config = {
    .state_bar_bg = {0x00, 0xA0, 0xFF},
    .state_bar_txt = {0x00, 0x00,0x00},
    .global_bg = {0x16, 0x16, 0x16},
    .global_fg = {0xD0, 0xD0, 0xD0},
    .margin_bg = {0x16, 0x16, 0x16},
    .margin_fg = {0x70, 0x70, 0x70},
    .fold_line = 0,  // 预留，尚未接入
    .line_no = 0,    // 预留，尚未接入
    .tab_space = 4,
    .cursor_config = cursor_config
};

#endif
