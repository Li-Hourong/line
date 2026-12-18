#define _POSIX_C_SOURCE 200809L
#include "editor/buffer.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

// 链接时包装 fwrite、fflush、fclose、fsync 和 rename，验证各阶段失败。
size_t __real_fwrite(const void *, size_t, size_t, FILE *);
int __real_fclose(FILE *);
int __real_fflush(FILE *);
int __real_fsync(int);
int __real_rename(const char *, const char *);
static int fail_write;
static int fail_close;
static int fail_flush;
static int fail_sync_at;
static int fail_rename;

int __wrap_fflush(FILE *file) {
    if (fail_flush) {
        fail_flush = 0;
        errno = EIO;
        return EOF;
    }
    return __real_fflush(file);
}

int __wrap_fsync(int fd) {
    if (fail_sync_at && --fail_sync_at == 0) {
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}

int __wrap_rename(const char *from, const char *to) {
    if (fail_rename) {
        fail_rename = 0;
        errno = EIO;
        return -1;
    }
    return __real_rename(from, to);
}

size_t __wrap_fwrite(const void *data, size_t size, size_t count, FILE *file) {
    if (fail_write) {
        fail_write = 0;
        errno = EIO;
        return 0;
    }
    return __real_fwrite(data, size, count, file);
}

int __wrap_fclose(FILE *file) {
    int result = __real_fclose(file);
    if (fail_close) {
        fail_close = 0;
        errno = EIO;
        return EOF;
    }
    return result;
}

static void expect_file(const char *path, const char *text, size_t length) {
    FILE *file = fopen(path, "rb");
    assert(file);
    char bytes[256];
    assert(fread(bytes, 1, sizeof(bytes), file) == length);
    assert(memcmp(bytes, text, length) == 0);
    assert(fclose(file) == 0);
}

int main(void) {
    Buffer b;
    buffer_init(&b);
    b.modified = 1;
    assert(buffer_save(NULL) == -1);
    assert(buffer_save(&b) == -1 && b.modified == 1);

    char path[] = "/tmp/line-save-test-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    assert(close(fd) == 0);
    b.filename = strdup(path);
    assert(b.filename);
    assert(chmod(path, 0640) == 0);
    char temporary[128];
    assert(snprintf(temporary, sizeof(temporary), "/tmp/~%s", strrchr(path, '/') + 1) > 0);
    const char text[] = "hello\0world\r\n\n";
    const size_t length = sizeof(text) - 1;
    assert(gap_buffer_insert(&b.data, 0, text, length) == 0);
    assert(buffer_reindex(&b) == 0);
    for (size_t i = 0; i <= length; i++) {
        assert(gap_buffer_move(&b.data, i) == 0);
        size_t gap_end = b.data.gap_end;
        b.modified = 1;
        assert(buffer_save(&b) == 0 && b.modified == 0);
        assert(b.data.gap_start == i && b.data.gap_end == gap_end);
        expect_file(path, text, length);
        struct stat info;
        assert(stat(path, &info) == 0 && (info.st_mode & 0777) == 0640);
        assert(access(temporary, F_OK) == -1);
    }

    FILE *old = fopen(path, "wb");
    assert(old && fwrite("old", 1, 3, old) == 3 && fclose(old) == 0);
    b.modified = 1;
    int *failures[] = {&fail_write, &fail_flush, &fail_close, &fail_sync_at, &fail_rename};
    for (size_t i = 0; i < sizeof(failures) / sizeof(*failures); i++) {
        *failures[i] = 1;
        assert(buffer_save(&b) == -1 && b.modified == 1);
        expect_file(path, "old", 3);
        assert(access(temporary, F_OK) == -1);
    }

    FILE *collision = fopen(temporary, "wb");
    assert(collision && fwrite("keep", 1, 4, collision) == 4 && fclose(collision) == 0);
    assert(buffer_save(&b) == -1 && errno == EEXIST && b.modified == 1);
    expect_file(path, "old", 3);
    expect_file(temporary, "keep", 4);
    assert(unlink(temporary) == 0);

    fail_sync_at = 2; // rename 已完成，但同步父目录失败。
    assert(buffer_save(&b) == -1 && b.modified == 1);
    expect_file(path, text, length);
    assert(access(temporary, F_OK) == -1);
    assert(buffer_save(&b) == 0 && b.modified == 0);
    expect_file(path, text, length);

    assert(gap_buffer_erase(&b.data, 0, length) == 0);
    assert(buffer_reindex(&b) == 0);
    b.modified = 1;
    assert(buffer_save(&b) == 0 && b.modified == 0);
    expect_file(path, "", 0);
    assert(unlink(path) == 0);
    assert(symlink(temporary, path) == 0);
    b.modified = 1;
    assert(buffer_save(&b) == -1 && errno == ELOOP && b.modified == 1);
    assert(unlink(path) == 0);
    assert(gap_buffer_insert(&b.data, 0, "new", 3) == 0);
    assert(buffer_save(&b) == 0); // filename 不存在时创建文件
    expect_file(path, "new", 3);
    assert(unlink(path) == 0);
    free(b.filename);
    b.filename = strdup("/tmp"); // 目录不能作为文件打开写入
    assert(b.filename);
    b.modified = 1;
    assert(buffer_save(&b) == -1 && b.modified == 1);
    buffer_free(&b);
    return 0;
}
