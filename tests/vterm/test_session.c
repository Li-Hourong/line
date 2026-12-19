#define _GNU_SOURCE
#include "session.h"

#include <assert.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static void ready(TerminalSession *s, short events) {
    struct pollfd p = {.fd = s->master, .events = events};
    assert(poll(&p, 1, 3000) == 1);
}

static void send_command(TerminalSession *s, const char *str) {
    size_t left = strlen(str);
    while (left) {
        ready(s, POLLOUT);
        ssize_t n = session_write(s, str, left);
        if (n < 0 && errno == EAGAIN) continue;
        assert(n > 0);
        left -= n;
        str += n;
    }
}

// needle 为 NULL 时一直读到挂断。断言使用实际输出，避免把命令回显误判为结果。
static void receive(TerminalSession *s, const char *needle, const char *expected) {
    char buf[8192] = {0};
    size_t used = 0;
    while (!needle || !strstr(buf, needle)) {
        ready(s, POLLIN);
        assert(used < sizeof(buf) - 1);
        ssize_t n = session_read(s, buf + used, sizeof(buf) - used - 1);
        if (n < 0 && errno == EAGAIN) continue;
        assert(n >= 0);
        if (!n) break;
        used += n;
    }
    if (!strstr(buf, expected)) fprintf(stderr, "expected [%s], got [%s]\n", expected, buf);
    assert(strstr(buf, expected));
    if (needle) assert(strstr(buf, needle));
}

static void check_reaped(pid_t pid) {
    assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
}

static int fd_count(void) {
    DIR *dir = opendir("/proc/self/fd");
    assert(dir);
    int count = 0;
    while (readdir(dir)) count++;
    closedir(dir);
    return count;
}

int main(void) {
    alarm(12);
    assert(setenv("SHELL", "/missing/line-shell", 1) == 0);
    assert(setenv("PS1", "", 1) == 0);
    assert(unsetenv("ENV") == 0);
    int initial_fds = fd_count();
    TerminalSession a, b;
    assert(session_start(&a, "/bin/sh", 0, 80) == -1 && errno == EINVAL);
    assert(session_start(&a, "/missing/line-shell", 24, 80) == -1 && errno == ENOENT);
    session_close(&a);
    assert(session_start(&a, NULL, 24, 80) == 0);
    assert(fcntl(a.master, F_GETFL) & O_NONBLOCK);
    assert(fcntl(a.master, F_GETFD) & FD_CLOEXEC);
    struct termios tty;
    assert(tcgetattr(a.master, &tty) == 0);
    assert((tty.c_lflag & (ECHO | ICANON | ISIG)) == (ECHO | ICANON | ISIG));
    send_command(&a, "test -t 0 && test -t 1 && test -t 2 && stty size </dev/tty\r");
    receive(&a, "24 80\r\n", "stty size");
    assert(session_resize(&a, 0, 0) == 0);
    send_command(&a, "stty size\r");
    receive(&a, "24 80\r\n", "24 80\r\n");
    assert(session_resize(&a, 33, 101) == 0);
    assert(session_resize(&a, USHRT_MAX + 1u, 5) == -1 && errno == EINVAL);
    send_command(&a, "stty size\r");
    receive(&a, "33 101\r\n", "33 101\r\n");

    int extra = open("/dev/null", O_RDONLY);
    assert(extra >= 0);
    assert(session_start(&b, "/bin/sh", 16, 60) == 0);
    char command[256];
    snprintf(command, sizeof(command),
             "test ! -e /proc/$$/fd/%d && test ! -e /proc/$$/fd/%d && printf 'fd%%s\\n' ok\r",
             a.master, extra);
    close(extra);
    send_command(&b, command);
    receive(&b, "fdok\r\n", "fdok\r\n");
    send_command(&b, "trap '' HUP TERM; printf 're%s\\n' ady; read answer\r");
    receive(&b, "ready\r\n", "ready\r\n");
    pid_t pid = b.pid;
    session_close(&b);
    check_reaped(pid);
    assert(session_reap(&a) == 0);
    send_command(&a, "printf '末尾:%s\\n' abx\177c\rexit\r");
    pid = a.pid;
    for (int i = 0; i < 200 && !session_reap(&a); i++) usleep(10000);
    assert(session_reap(&a) == 1);
    receive(&a, NULL, "末尾:abc\r\n");
    check_reaped(pid);
    session_close(&a);
    session_close(&a);
    for (int i = 0; i < 10; i++) {
        assert(session_start(&a, "/bin/sh", 8, 10) == 0);
        pid = a.pid;
        session_close(&a);
        check_reaped(pid);
    }
    assert(fd_count() == initial_fds);
    puts("PASS test_session");
}
