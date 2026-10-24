#include "config.h"
#include "sk_tui.h"
#include "viewport.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <signal.h>
#include <errno.h>
#include <locale.h>


void viewport_init(Viewport* v) {
    v->position.row = 1;
    v->position.col = 1;
    v->size.width_ratio = 1.0;
    v->size.width = get_terminal_width()*v->size.width_ratio;
    v->size.height_ratio = 1.0;
    v->size.height = get_terminal_height()*v->size.height_ratio;
}

int viewport_split(Viewport* v, Direct d, Viewport* n) {
    if (d == LEFT) {
        if (v->size.width<3) {
            return -1;
        }
        v->size.width--;
        v->size.width_ratio = v->size.width/get_terminal_width();
    }
    else if (d == RIGHT) {
        if (v->size.width<3) {
            return -1;
        }
        v->position.col++;
        v->size.width--;
        v->size.width_ratio = v->size.width/get_terminal_width();
    }
    else if (d == TOP) {
        if (v->size.height<3) {
            return -1;
        }
        v->position.row++;
        v->size.width--;
        v->size.width_ratio = v->size.width/get_terminal_width();    
    }

    return 0;
}
    
#define ENTER_ALT_SCREEN "\033[?1049h\033[2J\033[3J\033[H"
#define LEAVE_ALT_SCREEN "\033[?1049l"

static volatile sig_atomic_t in_alt_screen = 0;
static volatile sig_atomic_t need_resize = 0;
static volatile sig_atomic_t need_exit = 0;
static struct termios g_orig_termios;
static int raw_mode_enabled = 0;

// 进入原始模式：逐字符读取，不回显
int enable_raw_mode(void) {
    if (raw_mode_enabled) return 0;
    if (tcgetattr(STDIN_FILENO, &g_orig_termios) == -1) return -1;

    struct termios raw = g_orig_termios;
    // 非规范、无回显模式；保留 ISIG，让 Ctrl+C 仍然产生 SIGINT。
    raw.c_lflag &= ~(ICANON | ECHO);
    // 关闭输入流控制，防止 Ctrl+Q / Ctrl+S 被终端拦截
    raw.c_iflag &= ~(IXON | ICRNL);
    // 设置 read 至少返回 1 个字符，且无超时
    raw.c_cc[VMIN]  = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) return -1;
    raw_mode_enabled = 1;
    return 0;
}

// 恢复原始终端属性
void disable_raw_mode(void) {
    if (!raw_mode_enabled) return;
    int result;
    do {
        result = tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_orig_termios);
    } while (result == -1 && errno == EINTR);
    if (result == -1) {
        perror("line: could not restore terminal");
        return;
    }
    raw_mode_enabled = 0;
}

void cleanup_exit(int status, Screen* screen) {
    if (in_alt_screen) {
        write(STDOUT_FILENO, LEAVE_ALT_SCREEN, sizeof(LEAVE_ALT_SCREEN) - 1);
        in_alt_screen = 0;
    }
    disable_raw_mode();
    screen_free(screen);
    reset_cursor();
    exit(status);
}

static void handle_exit_signal(int sig) {
    (void)sig;
    need_exit = 1;  // 清理留给主循环，避免在信号处理函数中调用 free
}

void handle_sigwinch(int sig) {
    (void)sig;
    need_resize = 1;  // 只设置标志，具体重绘留给主循环
}

void refresh(Screen* s) {
    clear_screen();
    render_screen(s);
}


int main(int argc, char **argv) {
    setlocale(LC_CTYPE, "");
    Screen screen;
    screen_init(&screen);

    if (screen.buf_list == NULL) {
        fprintf(stderr, "line: could not allocate screen\n");
        cleanup_exit(EXIT_FAILURE, &screen);
    }

    Buffer initial_buffer;
    Buffer* init_buf = &initial_buffer;
    buffer_init(init_buf);
    add_buf(&screen, init_buf);
    if (argc > 1 && buffer_open(init_buf, argv[1]) != 0) {
        fprintf(stderr, "line: could not open file: %s\n", argv[1]);
        cleanup_exit(EXIT_FAILURE, &screen);
    }

    struct sigaction sa;
    sa.sa_handler = handle_exit_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // 注册 SIGWINCH
    struct sigaction sa_winch;
    sa_winch.sa_handler = handle_sigwinch;
    sigemptyset(&sa_winch.sa_mask);
    sa_winch.sa_flags = 0;   // 不用 SA_RESTART，让 sleep 被打断
    sigaction(SIGWINCH, &sa_winch, NULL);

    if (enable_raw_mode() == -1) {
        perror("line: could not enable raw mode");
        cleanup_exit(EXIT_FAILURE, &screen);
    }

    //write(STDOUT_FILENO, ENTER_ALT_SCREEN, sizeof(ENTER_ALT_SCREEN) - 1);
    enter_alt_screen();
    in_alt_screen = 1;

    //set cursor
    char command[32];
    int n = set_cur_color(config.cursor_config.cursor_color, command, 0, sizeof(command));
    n = set_cur_pattern(config.cursor_config.pattern, command, n, sizeof(command));
    write(STDOUT_FILENO, command, n);
    
    
    refresh(&screen);
    while (!need_exit) {
        if (need_resize) {
            need_resize = 0;
            // 终端尺寸变了：先清屏，再重绘
            // 注意：备用屏幕本身不随窗口变化自动重排，最好整体清一次
            //write(STDOUT_FILENO, "\033[2J", 4);
            //draw_statusbar(get_terminal_height()-1);
            refresh(&screen);
        }
        Key k = get_key();
        if (!need_exit && k != KEY_NONE) {
            handle_key(k, screen.buf_list[screen.focus]);
            render_state(&screen);
        }
    }

    cleanup_exit(EXIT_SUCCESS, &screen);
    return 0;
}
