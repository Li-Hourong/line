#define _GNU_SOURCE
#include "session.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pty.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utmp.h>

static int window_size(struct winsize *size, size_t rows, size_t cols) {
    if (!rows || !cols || rows > USHRT_MAX || cols > USHRT_MAX) {
        errno = EINVAL;
        return -1;
    }
    *size = (struct winsize){.ws_row = rows, .ws_col = cols};
    return 0;
}

static const char *default_shell(void) {
    const char *path = getenv("SHELL");
    struct stat st;
    if (path && path[0] == '/' && stat(path, &st) == 0 &&
        S_ISREG(st.st_mode) && access(path, X_OK) == 0)
        return path;
    return "/bin/sh";
}

static void child_error(int fd) {
    int error = errno;
    while (write(fd, &error, sizeof(error)) < 0 && errno == EINTR) {}
    _exit(127);
}

static void run_shell(int slave, int report, const char *path) {
    // login_tty 建立新会话、控制终端和标准流。保留错误管道直到 exec 成功。
    if (login_tty(slave) < 0) child_error(report);
    if (close_range(3, UINT_MAX, CLOSE_RANGE_CLOEXEC) < 0) child_error(report);

    sigset_t empty;
    sigemptyset(&empty);
    if (sigprocmask(SIG_SETMASK, &empty, NULL) < 0) child_error(report);
    const int signals[] = {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGCHLD,
                           SIGTSTP, SIGTTIN, SIGTTOU, SIGWINCH};
    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); i++)
        if (signal(signals[i], SIG_DFL) == SIG_ERR) child_error(report);
    if (setenv("TERM", "xterm-256color", 1) < 0) child_error(report);
    execl(path, path, "-i", (char *)NULL);
    child_error(report);
}

int session_start(TerminalSession *out, const char *shell, size_t rows, size_t cols) {
    *out = (TerminalSession){.master = -1};
    struct winsize size;
    if (window_size(&size, rows, cols) < 0) return -1;
    if (!shell) shell = default_shell();

    // 新 PTY 使用内核默认行规程，不复制宿主的 raw 设置。
    int master, slave, channel[2] = {-1, -1};
    if (openpty(&master, &slave, NULL, NULL, &size) < 0) return -1;
    int flags = fcntl(master, F_GETFL);
    if (flags < 0 || fcntl(master, F_SETFL, flags | O_NONBLOCK) < 0 ||
        fcntl(master, F_SETFD, FD_CLOEXEC) < 0 || pipe2(channel, O_CLOEXEC) < 0)
        goto fail;

    pid_t pid = fork();
    if (pid < 0) goto fail;
    if (pid == 0) {
        close(channel[0]);
        close(master);
        run_shell(slave, channel[1], shell);
    }
    close(slave);
    close(channel[1]);
    *out = (TerminalSession){.master = master, .pid = pid};

    // 只等待 exec 的结果，不等待提示符或命令输出。
    int error;
    ssize_t n;
    do {
        n = read(channel[0], &error, sizeof(error));
    } while (n < 0 && errno == EINTR);
    if (n < 0) error = errno;
    close(channel[0]);
    if (n == 0) return 0;
    session_close(out);
    errno = error;
    return -1;

fail: {
    int saved = errno;
    close(master);
    close(slave);
    if (channel[0] >= 0) close(channel[0]);
    if (channel[1] >= 0) close(channel[1]);
    errno = saved;
    return -1;
}
}

int session_resize(TerminalSession *s, size_t rows, size_t cols) {
    if (!rows || !cols) return 0;
    struct winsize size;
    if (window_size(&size, rows, cols) < 0) return -1;
    return ioctl(s->master, TIOCSWINSZ, &size);
}

ssize_t session_read(TerminalSession *s, void *buf, size_t len) {
    ssize_t n;
    do {
        n = read(s->master, buf, len);
    } while (n < 0 && errno == EINTR);
    // Linux PTY 在 slave 全部关闭且尾部数据读完后返回 EIO。
    return n < 0 && errno == EIO ? 0 : n;
}

ssize_t session_write(TerminalSession *s, const void *buf, size_t len) {
    ssize_t n;
    do {
        n = write(s->master, buf, len);
    } while (n < 0 && errno == EINTR);
    return n;
}

int session_reap(TerminalSession *s) {
    if (!s->pid) return 1;
    pid_t result;
    do {
        result = waitpid(s->pid, NULL, WNOHANG);
    } while (result < 0 && errno == EINTR);
    if (result < 0 && errno != ECHILD) return -1;
    if (result == 0) return 0;
    s->pid = 0;
    return 1;
}

void session_close(TerminalSession *s) {
    if (s->master >= 0) {
        close(s->master);
        s->master = -1;
    }
    if (session_reap(s) == 0) {
        // 关闭 master 已触发挂断。强制结束仍存活的 shell，只回收本实例的 PID。
        kill(s->pid, SIGKILL);
        while (waitpid(s->pid, NULL, 0) < 0 && errno == EINTR) {}
        s->pid = 0;
    }
}
