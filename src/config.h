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
//     .position = {1, 1},
//     .visible = true,
//     .cursor_color = {0xA0, 0xDD, 0x33},
//     .line_color = {0x33, 0x66, 0x12},
//     .pattern = 1
// };

static const Cursor cursor_config = {
    .position = {1, 1},
    .visible = true,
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

#include "ui/input.h"

// ACT_RECENT 参数为连续切换间隔（毫秒）。
// 同一范围内按表序匹配。逐格调整边界用 ±1，贴边和移动用 DIR_*。
static const Binding bindings[] = {
    {CTX_GLOBAL, KEY_CTRL('Q'), ACT_QUIT, 0, "quit"},
    {CTX_VIEW, KEY_CTRL('P'), ACT_LAYOUT, 0, "layout mode"},
    {CTX_VIEW, KEY_CTRL('N'), ACT_NEW, 0, "new viewport"},
    {CTX_LAYOUT, ':', ACT_COMMAND, 0, "command"},
    {CTX_LAYOUT, KEY_ENTER, ACT_CONTENT, 0, "content mode"},
    {CTX_LAYOUT, KEY_TAB, ACT_CYCLE, 1, "next viewport"},
    {CTX_GLOBAL, KEY_SHIFT_TAB, ACT_RECENT, 750, "switch viewport"},
    {CTX_LAYOUT, KEY_UP, ACT_TOP, -1, "move top up"},
    {CTX_LAYOUT, KEY_DOWN, ACT_TOP, 1, "move top down"},
    {CTX_LAYOUT, KEY_LEFT, ACT_LEFT, -1, "move left edge left"},
    {CTX_LAYOUT, KEY_RIGHT, ACT_LEFT, 1, "move left edge right"},
    {CTX_LAYOUT, KEY_SHIFT_UP, ACT_BOTTOM, -1, "move bottom up"},
    {CTX_LAYOUT, KEY_SHIFT_DOWN, ACT_BOTTOM, 1, "move bottom down"},
    {CTX_LAYOUT, KEY_SHIFT_LEFT, ACT_RIGHT, -1, "move right edge left"},
    {CTX_LAYOUT, KEY_SHIFT_RIGHT, ACT_RIGHT, 1, "move right edge right"},
    {CTX_LAYOUT, KEY_CTRL('W'), ACT_EXTEND, DIR_UP, "extend up"},
    {CTX_LAYOUT, KEY_CTRL('A'), ACT_EXTEND, DIR_LEFT, "extend left"},
    {CTX_LAYOUT, KEY_CTRL('S'), ACT_EXTEND, DIR_DOWN, "extend down"},
    {CTX_LAYOUT, KEY_CTRL('D'), ACT_EXTEND, DIR_RIGHT, "extend right"},
    {CTX_LAYOUT, KEY_CTRL_UP, ACT_MOVE, DIR_UP, "move viewport up"},
    {CTX_LAYOUT, KEY_CTRL_LEFT, ACT_MOVE, DIR_LEFT, "move viewport left"},
    {CTX_LAYOUT, KEY_CTRL_DOWN, ACT_MOVE, DIR_DOWN, "move viewport down"},
    {CTX_LAYOUT, KEY_CTRL_RIGHT, ACT_MOVE, DIR_RIGHT, "move viewport right"},
    {CTX_LAYOUT, KEY_CTRL('F'), ACT_FULLSCREEN, 0, "fullscreen viewport"},
    {CTX_LAYOUT, 'r', ACT_CLEAR, 0, "clear viewports"},
    {CTX_LAYOUT, 'R', ACT_CLEAR, 0, "clear viewports"},
    {CTX_LAYOUT, 'q', ACT_QUIT, 0, "quit"},
    {CTX_LAYOUT, 'Q', ACT_QUIT, 0, "quit"},
    {CTX_CLI, ':', ACT_CANCEL, 0, "cancel"},
    {CTX_CLI, KEY_ESC, ACT_CANCEL, 0, "cancel"},
    {CTX_CLI, KEY_ENTER, ACT_SUBMIT, 0, "submit"},
    {CTX_CLI, KEY_LEFT, ACT_PREV, 0, "previous character"},
    {CTX_CLI, KEY_RIGHT, ACT_NEXT, 0, "next character"},
    {CTX_CLI, KEY_HOME, ACT_HOME, 0, "start of command"},
    {CTX_CLI, KEY_END, ACT_END, 0, "end of command"},
    {CTX_CLI, KEY_BACKSPACE, ACT_BACKSPACE, 0, "backspace"},
    {CTX_CLI, KEY_DELETE, ACT_DELETE, 0, "delete"},
};

#endif
