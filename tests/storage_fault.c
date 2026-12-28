/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| | _   ____  _  | | ___
 * | || || |/ _  | |/ | / _  |/ | | |/ _ \
 * | || || ( ( | | ( ( | ( | ( (| | | |_| |
 * |_||_||_|\_||_|\_||_|\_||_|\___/_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "malvado/storage.h"
#include "storage_internal.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum Fault { NONE, SHORT, FULL, FLUSH, CLOSE, REPLACE, DIRECTORY_SYNC, INTERRUPT };
static enum Fault fault;
static int fail_strdup;
static int replaced_during_lookup;
static int ready_fd;

ssize_t storage_test_write(int fd, const void *buf, size_t count)
{
    if (fault == FULL) { errno = ENOSPC; return -1; }
    if (fault == SHORT && count > 1) count = 1;
    return write(fd, buf, count);
}

int storage_test_close(int fd)
{
    struct stat st;
    int fail = fault == CLOSE && fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
    int result = close(fd);
    if (fail) { errno = EIO; return -1; }
    return result;
}

char *storage_test_strdup(const char *text)
{
    if (fail_strdup) return NULL;
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    if (copy) memcpy(copy, text, size);
    return copy;
}

int storage_test_fstatat(int parent, const char *name, struct stat *info, int flags)
{
    int result = fstatat(parent, name, info, flags);
    if (result == 0 && replaced_during_lookup && !strcmp(name, "score")) {
        /* The lookup can still refer to the old file after it is unlinked. */
        info->st_nlink = 0;
    }
    return result;
}

int storage_test_fsync(int fd)
{
    struct stat st;
    if (fstat(fd, &st) == 0 && ((fault == FLUSH && S_ISREG(st.st_mode)) ||
                               (fault == DIRECTORY_SYNC && S_ISDIR(st.st_mode)))) {
        errno = EIO;
        return -1;
    }
    return fsync(fd);
}

int storage_test_renameat(int from_dir, const char *from, int to_dir, const char *to)
{
    if (fault == REPLACE) { errno = EIO; return -1; }
    if (fault == INTERRUPT) {
        assert(write(ready_fd, "x", 1) == 1);
        for (;;) pause();
    }
    return renameat(from_dir, from, to_dir, to);
}

static void check_bytes(MvStorage *storage, const char *expected)
{
    uint8_t *bytes;
    size_t length;
    assert(mv_storage_read(storage, "score", &bytes, &length) == MV_STORAGE_OK);
    assert(length == strlen(expected) && !memcmp(bytes, expected, length));
    mv_storage_free(bytes);
}

static unsigned check_temporaries(const char *root, int remove)
{
    DIR *dir = opendir(root);
    assert(dir);
    unsigned seen = 0;
    for (struct dirent *entry; (entry = readdir(dir));) {
        if (strncmp(entry->d_name, ".mvtmp-", 7)) continue;
        assert(strlen(entry->d_name) == 31);
        ++seen;
        /* This fixture owns a fresh root and has already joined its writer. */
        if (remove) assert(unlinkat(dirfd(dir), entry->d_name, 0) == 0);
    }
    assert(closedir(dir) == 0);
    return seen;
}

static void check_export_faults(const char *root)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/export.png", root);
    fail_strdup = 1;
    assert(malvado_write_file_atomic(path, "old", 3) == MV_STORAGE_OUT_OF_MEMORY);
    fail_strdup = 0;
    assert(access(path, F_OK) == -1);
    fault = SHORT;
    assert(malvado_write_file_atomic(path, "old", 3) == MV_STORAGE_OK);
    for (enum Fault mode = FULL; mode <= DIRECTORY_SYNC; ++mode) {
        fault = mode;
        assert(malvado_write_file_atomic(path, "new", 3) ==
            (mode == DIRECTORY_SYNC ? MV_STORAGE_POST_COMMIT : MV_STORAGE_IO));
        fault = NONE;
        char bytes[4];
        FILE *file = fopen(path, "rb");
        assert(file && fread(bytes, 1, sizeof(bytes), file) == 3);
        fclose(file);
        assert(!memcmp(bytes, mode == DIRECTORY_SYNC ? "new" : "old", 3));
        assert(check_temporaries(root, 0) == 0);
    }
    assert(unlink(path) == 0);
}

int main(void)
{
#if defined(__ANDROID__)
    /* The emulator runner gives each test run a writable working directory. */
    const char suffix[] = "/mv-storage-fault-XXXXXX";
    char tmp[384];
    assert(getcwd(tmp, sizeof(tmp) - sizeof(suffix)));
    strcat(tmp, suffix);
#elif defined(__APPLE__)
    char tmp[] = "/private/tmp/mv-storage-fault-XXXXXX";
#else
    char tmp[] = "/tmp/mv-storage-fault-XXXXXX";
#endif
    assert(mkdtemp(tmp));
    check_export_faults(tmp);
    MvStorageConfig config = {"test.faults", tmp, NULL};
    MvStorage *storage = NULL;
    assert(mv_storage_create(&config, &storage) == MV_STORAGE_OK);
    char too_long[1030];
    memset(too_long, 'x', sizeof(too_long) - 1);
    too_long[0] = '/'; too_long[sizeof(too_long) - 1] = 0;
    MvStorageConfig invalid_root = {"test.faults", too_long, NULL};
    MvStorage *rejected = NULL;
    assert(mv_storage_create(&invalid_root, &rejected) == MV_STORAGE_LIMIT && !rejected);
    fail_strdup = 1;
    assert(mv_storage_create(&config, &rejected) == MV_STORAGE_OUT_OF_MEMORY && !rejected);
    fail_strdup = 0;
    fault = SHORT;
    assert(mv_storage_write(storage, "score", "old", 3) == MV_STORAGE_OK);
    fault = NONE;
    replaced_during_lookup = 1;
    check_bytes(storage, "old");
    replaced_during_lookup = 0;
    check_bytes(storage, "old");
    for (enum Fault mode = FULL; mode <= REPLACE; ++mode) {
        fault = mode;
        assert(mv_storage_write(storage, "score", "new", 3) == MV_STORAGE_IO);
        fault = NONE;
        check_bytes(storage, "old");
        assert(check_temporaries(tmp, 0) == 0);
    }
    fault = DIRECTORY_SYNC;
    assert(mv_storage_write(storage, "score", "new", 3) == MV_STORAGE_POST_COMMIT);
    fault = NONE;
    check_bytes(storage, "new");
    fault = DIRECTORY_SYNC;
    assert(mv_storage_write(storage, "first/second/score", "nested", 6) == MV_STORAGE_POST_COMMIT);
    fault = NONE;
    check_bytes(storage, "new");
    assert(mv_storage_write(storage, "first/second/score", "nested", 6) == MV_STORAGE_OK);
    uint8_t *nested;
    size_t nested_length;
    assert(mv_storage_read(storage, "first/second/score", &nested, &nested_length) == MV_STORAGE_OK);
    assert(nested_length == 6 && !memcmp(nested, "nested", 6));
    mv_storage_free(nested);
    int ready[2];
    assert(pipe(ready) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        close(ready[0]);
        ready_fd = ready[1];
        fault = INTERRUPT;
        (void)mv_storage_write(storage, "score", "interrupted", 11);
        _exit(1);
    }
    close(ready[1]);
    char token;
    assert(read(ready[0], &token, 1) == 1 && token == 'x');
    close(ready[0]);
    check_bytes(storage, "new");
    MvStorageEntry *entries;
    size_t count;
    assert(mv_storage_list(storage, NULL, &entries, &count) == MV_STORAGE_OK && count == 2);
    mv_storage_list_free(entries, count);
    assert(kill(pid, SIGKILL) == 0);
    int status;
    assert(waitpid(pid, &status, 0) == pid && WIFSIGNALED(status));
    check_bytes(storage, "new");
    assert(check_temporaries(tmp, 1) == 1);
    assert(mv_storage_delete(storage, "score") == MV_STORAGE_OK);
    assert(mv_storage_delete(storage, "first/second/score") == MV_STORAGE_OK);
    mv_storage_destroy(storage);
    char second[sizeof(tmp) + 16];
    snprintf(second, sizeof(second), "%s/first/second", tmp);
    assert(rmdir(second) == 0);
    snprintf(second, sizeof(second), "%s/first", tmp);
    assert(rmdir(second) == 0);
    assert(rmdir(tmp) == 0);
    return 0;
}
