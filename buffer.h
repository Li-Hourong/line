#ifndef _BUFFER_
#define _BUFFER_

#include <stddef.h>
#include "sk_tui.h"
#include "gap_buffer.h"

typedef struct  {
    float height, width;
} Size;

// 文档内的相对位置，从 (0, 0) 开始；与终端使用的 POS 区分。
typedef struct {
    int row, col;
} Offset;

typedef struct Buffer {
    char* filename;
    GapBuffer data;
    size_t length; // 与 line_offsets 一起更新的逻辑文本长度
    size_t line_count;
    size_t* line_offsets; // 数组下标和文件字节偏移仍从 0 开始

    int top;        // 视口顶部相对文档起点的行偏移，从 0 开始
    int left_col;   // 视口左侧的显示列偏移，从 0 开始；Tab 展开后计算
    Offset cur_pos;        // 目标位置，上下移动时保留目标字节列
    Offset actual_cur_pos; // 实际字节位置，列偏移不超过当前行长度

    POS position;  // 缓冲区在终端上的起点，从 (1, 1) 开始
    Size size;

    int modified;
} Buffer;

void buffer_init(Buffer* buffer);
void buffer_free(Buffer* buffer);
int buffer_open(Buffer* buffer, const char *filename);
// 通过同目录 ~文件名临时文件原子替换；成功返回 0 并清零 modified。
// 失败返回 -1 并保留标志。临时文件已存在或 filename 是符号链接时拒绝保存。
int buffer_save(Buffer* buffer);
// 直接编辑 data 后调用；重建逻辑行索引并同步 length，失败返回 -1。
int buffer_reindex(Buffer *buffer);
void buffer_resize(Buffer* buffer, Size s);
void render_buffer(Buffer *b);
// row 从 0 开始；返回不含换行符的字节数，空行或无效行返回 0。
size_t get_line_length(const Buffer *buffer, size_t row);
// 字节列偏移转换为显示列；不修改用于编辑的 cur_pos / actual_cur_pos。
int get_display_col(const Buffer *buffer, size_t row, size_t byte_col);
// 逻辑字节偏移上的 UTF-8 字符边界，非法字节按单字节处理。
size_t buffer_next_char(const Buffer *buffer, size_t position);
size_t buffer_prev_char(const Buffer *buffer, size_t position);
// 将行内字节偏移对齐到字符边界；forward 非零时向后对齐，否则向前。
int buffer_align_col(const Buffer *buffer, size_t row, int byte_col, int forward);
// 使用实际位置和视口计算终端绝对坐标，统一供按键处理和重绘调用。
POS buffer_cursor_position(const Buffer *buffer);
void ensure_cursor_visible(Buffer *buffer);

#endif
