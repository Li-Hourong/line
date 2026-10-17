#include "sk_tui.h"
#include "buffer.h"
#include "screen.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>

#define ENTER_ALT_SCREEN "\033[?1049h\033[2J\033[3J\033[H"
#define LEAVE_ALT_SCREEN "\033[?1049l"

static volatile sig_atomic_t in_alt_screen = 0;
static volatile sig_atomic_t need_resize = 0;
static volatile sig_atomic_t need_exit = 0;

void cleanup_exit(int status, Screen* screen) {
    if (in_alt_screen) {
        write(STDOUT_FILENO, LEAVE_ALT_SCREEN, sizeof(LEAVE_ALT_SCREEN) - 1);
        in_alt_screen = 0;
    }
    screen_free(screen);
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

    //write(STDOUT_FILENO, ENTER_ALT_SCREEN, sizeof(ENTER_ALT_SCREEN) - 1);
    enter_alt_screen();
    in_alt_screen = 1;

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
        sleep(1);
    }

    cleanup_exit(EXIT_SUCCESS, &screen);
    return 0;
}
