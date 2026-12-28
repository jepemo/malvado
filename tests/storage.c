/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\____|\___/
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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void
check_concurrent_replacement(MvStorage *storage, const MvStorageConfig *config)
{
    uint8_t before[8192], after[8192];
    memset(before, 0x11, sizeof(before));
    memset(after, 0x22, sizeof(after));
    assert(mv_storage_write(storage, "race", before, sizeof(before)) == MV_STORAGE_OK);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        MvStorage *writer = NULL;
        assert(mv_storage_create(config, &writer) == MV_STORAGE_OK);
        for (int i = 0; i < 30; ++i)
            assert(mv_storage_write(writer, "race", i % 2 ? before : after, sizeof(before)) == MV_STORAGE_OK);
        mv_storage_destroy(writer);
        _exit(0);
    }
    for (int i = 0; i < 30; ++i) {
        uint8_t *bytes;
        size_t length;
        assert(mv_storage_read(storage, "race", &bytes, &length) == MV_STORAGE_OK);
        assert(length == sizeof(before));
        assert(!memcmp(bytes, before, length) || !memcmp(bytes, after, length));
        mv_storage_free(bytes);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(mv_storage_delete(storage, "race") == MV_STORAGE_OK);
}

static void
check_file(const char *path, const char *expected)
{
    char bytes[16];
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fread(bytes, 1, sizeof(bytes), file) == strlen(expected));
    assert(!memcmp(bytes, expected, strlen(expected)));
    assert(fclose(file) == 0);
}

static void
check_file_export(const char *root)
{
    char old_directory[1024];
    assert(getcwd(old_directory, sizeof(old_directory)));
    assert(chdir(root) == 0);
    mode_t old_mask = umask(027);
    assert(malvado_write_file_atomic("out.png", "first", 5) == MV_STORAGE_OK);
    umask(old_mask);
    struct stat info;
    assert(stat("out.png", &info) == 0 && (info.st_mode & 0777) == 0640);
    check_file("out.png", "first");
    assert(malvado_write_file_atomic("./out.png", "next", 4) == MV_STORAGE_OK);
    check_file("out.png", "next");
    char path[600];
    assert(snprintf(path, sizeof(path), "%s/out.png", root) > 0);
    assert(malvado_write_file_atomic(path, "absolute", 8) == MV_STORAGE_OK);
    check_file("out.png", "absolute");

    assert(malvado_write_file_atomic(NULL, "x", 1) == MV_STORAGE_INVALID_ARGUMENT);
    assert(malvado_write_file_atomic("", "x", 1) == MV_STORAGE_INVALID_ARGUMENT);
    assert(malvado_write_file_atomic("missing/out.png", "x", 1) == MV_STORAGE_MISSING);
    assert(access("missing", F_OK) == -1);
    assert(malvado_write_file_atomic("out.png/child", "x", 1) == MV_STORAGE_WRONG_KIND);
    assert(mkdir("folder", 0700) == 0);
    assert(malvado_write_file_atomic("folder", "x", 1) == MV_STORAGE_WRONG_KIND);
    assert(malvado_write_file_atomic("folder/", "x", 1) == MV_STORAGE_INVALID_PATH);
    assert(symlink("out.png", "link.png") == 0);
    assert(malvado_write_file_atomic("link.png", "x", 1) == MV_STORAGE_WRONG_KIND);
    assert(unlink("link.png") == 0);
    /* A link in the folder part is normal. Only the target must not be a link. */
    assert(symlink("folder", "folder-link") == 0);
    assert(malvado_write_file_atomic("folder-link/in.png", "inside", 6) == MV_STORAGE_OK);
    check_file("folder/in.png", "inside");
    if (link("folder/in.png", "hard.png") == 0) {
        assert(malvado_write_file_atomic("hard.png", "x", 1) == MV_STORAGE_WRONG_KIND);
        check_file("folder/in.png", "inside");
        assert(unlink("hard.png") == 0);
    }
    if (geteuid() != 0) {
        assert(chmod("folder", 0500) == 0);
        assert(malvado_write_file_atomic("folder/in.png", "x", 1) == MV_STORAGE_PERMISSION);
        assert(chmod("folder", 0700) == 0);
        check_file("folder/in.png", "inside");
    }
    /* These calls fail if an export left a temporary file. */
    assert(unlink("folder/in.png") == 0 && rmdir("folder") == 0);
    assert(unlink("folder-link") == 0 && unlink("out.png") == 0);
    assert(chdir(old_directory) == 0);
    assert(rmdir(root) == 0 && mkdir(root, 0700) == 0);
}

int
main(void)
{
    assert(mv_storage_validate_app_id("studio.example-game_2") == MV_STORAGE_OK);
    assert(mv_storage_validate_app_id("Studio.game") == MV_STORAGE_INVALID_IDENTITY);
    assert(mv_storage_validate_app_id("a..b") == MV_STORAGE_INVALID_IDENTITY);
    assert(mv_storage_validate_app_id("org.con.app") == MV_STORAGE_INVALID_IDENTITY);
    assert(mv_storage_validate_app_id("org.bad-.name") == MV_STORAGE_INVALID_IDENTITY);
    char id[202];
    memset(id, 'a', 200); id[200] = '\0';
    assert(mv_storage_validate_app_id(id) == MV_STORAGE_OK);
    id[200] = 'a'; id[201] = '\0';
    assert(mv_storage_validate_app_id(id) == MV_STORAGE_INVALID_IDENTITY);
#if defined(__ANDROID__)
    /* The emulator runner gives each test run a writable working directory. */
    const char suffix[] = "/mv-storage-test-XXXXXX";
    char tmp[384];
    assert(getcwd(tmp, sizeof(tmp) - sizeof(suffix)));
    strcat(tmp, suffix);
#elif defined(__APPLE__)
    char tmp[] = "/private/tmp/mv-storage-test-XXXXXX";
#else
    char tmp[] = "/tmp/mv-storage-test-XXXXXX";
#endif
    assert(mkdtemp(tmp));
#if defined(__linux__) && !defined(__ANDROID__)
    assert(setenv("HOME", tmp, 1) == 0);
    assert(setenv("XDG_DATA_HOME", "relative", 1) == 0);
    MvStorageConfig defaults = {"test.defaults", NULL, NULL};
    MvStorage *default_store;
    assert(mv_storage_create(&defaults, &default_store) == MV_STORAGE_OK);
    char *default_dir, expected[512];
    assert(snprintf(expected, sizeof(expected), "%s/.local/share/test.defaults", tmp) > 0);
    assert(mv_storage_dir(default_store, &default_dir) == MV_STORAGE_OK && !strcmp(default_dir, expected));
    assert(access(default_dir, F_OK) == -1);
    mv_storage_free(default_dir);
    assert(setenv("XDG_DATA_HOME", tmp, 1) == 0);
    assert(mv_storage_dir(default_store, &default_dir) == MV_STORAGE_OK && !strcmp(default_dir, expected));
    mv_storage_free(default_dir);
    mv_storage_destroy(default_store);
    assert(mv_storage_create(&defaults, &default_store) == MV_STORAGE_OK);
    assert(snprintf(expected, sizeof(expected), "%s/test.defaults", tmp) > 0);
    assert(mv_storage_dir(default_store, &default_dir) == MV_STORAGE_OK && !strcmp(default_dir, expected));
    mv_storage_free(default_dir);
    mv_storage_destroy(default_store);
#endif
    char export_root[512];
    assert(snprintf(export_root, sizeof(export_root), "%s/export", tmp) > 0);
    assert(mkdir(export_root, 0700) == 0);
    check_file_export(export_root);
    assert(rmdir(export_root) == 0);
    char root[512];
    assert(snprintf(root, sizeof(root), "%s/deep/storage", tmp) > 0);
    MvStorageConfig config = { "test.storage", root, NULL };
    MvStorage *storage = NULL;
    MvStorageConfig invalid_config = { "bad..identity", root, NULL };
    assert(mv_storage_create(&invalid_config, &storage) == MV_STORAGE_INVALID_IDENTITY);
    assert(storage == NULL);
    assert(mv_storage_create(&config, &storage) == MV_STORAGE_OK && storage);
    char *dir = NULL;
    assert(mv_storage_dir(storage, &dir) == MV_STORAGE_OK && !strcmp(dir, root));
    mv_storage_free(dir);
    MvStorageEntry *entries = NULL;
    size_t count = 0;
    assert(mv_storage_list(storage, NULL, &entries, &count) == MV_STORAGE_MISSING);
    int exists = 1;
    assert(mv_storage_exists(storage, "nested/data.bin", &exists) == MV_STORAGE_OK && !exists);
    assert(mv_storage_delete(storage, "nested/data.bin") == MV_STORAGE_MISSING);
    assert(access(root, F_OK) == -1);

    const unsigned char payload[] = { 0, 1, 0xff, 0x80, 42 };
    MvStorageStatus write_status = mv_storage_write(storage, "nested/data.bin", payload, sizeof(payload));
    if (write_status != MV_STORAGE_OK) fprintf(stderr, "storage write: %s (%d)\n", mv_storage_status_message(write_status), write_status);
    assert(write_status == MV_STORAGE_OK);
    uint8_t *readback = NULL;
    size_t length = 99;
    assert(mv_storage_read(storage, "nested/data.bin", &readback, &length) == MV_STORAGE_OK);
    assert(length == sizeof(payload) && !memcmp(readback, payload, length));
    mv_storage_free(readback);
    readback = NULL;

    assert(mv_storage_exists(storage, "missing", &exists) == MV_STORAGE_OK && !exists);
    assert(mv_storage_read(storage, "missing", &readback, &length) == MV_STORAGE_MISSING);
    assert(readback == NULL && length == sizeof(payload));
    assert(mv_storage_write(storage, "../escape", payload, sizeof(payload)) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_write(storage, "CON.txt", payload, sizeof(payload)) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_write(storage, "COM\xc2\xb9.bin", payload, sizeof(payload)) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_write(storage, "bad\\name", payload, sizeof(payload)) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_write(storage, "large", payload, 64u * 1024u * 1024u + 1u) == MV_STORAGE_LIMIT);
    assert(mv_storage_mkdir(storage, "folder") == MV_STORAGE_OK);
    assert(mv_storage_mkdir(storage, "folder") == MV_STORAGE_OK);
    assert(mv_storage_exists(storage, "folder", &exists) == MV_STORAGE_OK && !exists);
    assert(mv_storage_write(storage, ".MVTMP-protected", NULL, 0) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_write(storage, "folder/child", payload, sizeof(payload)) == MV_STORAGE_OK);
    assert(mv_storage_list(storage, "folder", &entries, &count) == MV_STORAGE_OK);
    assert(count == 1 && !strcmp(entries[0].name, "child"));
    assert(entries[0].kind == MV_STORAGE_KIND_FILE);
    mv_storage_list_free(entries, count);
    check_concurrent_replacement(storage, &config);
    entries = NULL;
    assert(mv_storage_list(storage, "", &entries, &count) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_list(storage, NULL, &entries, &count) == MV_STORAGE_OK);
    assert(count == 2 && !strcmp(entries[0].name, "folder") && !strcmp(entries[1].name, "nested"));
    int found_folder = 0;
    for (size_t i = 0; i < count; i++) {
        if (!strcmp(entries[i].name, "folder")) found_folder = entries[i].kind == MV_STORAGE_KIND_DIRECTORY;
    }
    assert(found_folder);
    mv_storage_list_free(entries, count);

    char linkpath[600];
    assert(snprintf(linkpath, sizeof(linkpath), "%s/nested/link", root) > 0);
    assert(symlink("/tmp", linkpath) == 0);
    assert(mv_storage_read(storage, "nested/link/file", &readback, &length) == MV_STORAGE_WRONG_KIND);
    assert(mv_storage_write(storage, "nested/link", payload, sizeof(payload)) == MV_STORAGE_WRONG_KIND);
    assert(mv_storage_delete(storage, "nested/link") == MV_STORAGE_WRONG_KIND);
    char hardlink[600];
    assert(snprintf(hardlink, sizeof(hardlink), "%s/nested/linked-data", root) > 0);
    char source[600];
    assert(snprintf(source, sizeof(source), "%s/folder/child", root) > 0);
    if (link(source, hardlink) == 0) {
        assert(mv_storage_read(storage, "nested/linked-data", &readback, &length) == MV_STORAGE_WRONG_KIND);
        assert(mv_storage_read(storage, "folder/child", &readback, &length) == MV_STORAGE_WRONG_KIND);
        assert(unlink(hardlink) == 0);
    } else {
#ifdef __ANDROID__
        /* The emulator shell may not be allowed to create hard links. */
        assert(errno == EACCES || errno == EPERM || errno == EOPNOTSUPP);
        fprintf(stderr, "Hard-link check unavailable: %s\n", strerror(errno));
#else
        assert(!"Failed to create a hard link for the storage test");
#endif
    }
    assert(mv_storage_delete(storage, "nested/data.bin") == MV_STORAGE_OK);
    assert(mv_storage_delete(storage, "nested/data.bin") == MV_STORAGE_MISSING);

    mv_storage_destroy(storage);
    assert(mv_storage_create(&config, &storage) == MV_STORAGE_OK);
    assert(mv_storage_read(storage, "folder/child", &readback, &length) == MV_STORAGE_OK);
    assert(length == sizeof(payload) && !memcmp(readback, payload, length));
    mv_storage_free(readback);
    mv_storage_destroy(storage);

    unlink(linkpath);
    char child[600];
    snprintf(child, sizeof(child), "%s/folder/child", root); unlink(child);
    snprintf(child, sizeof(child), "%s/folder", root); rmdir(child);
    snprintf(child, sizeof(child), "%s/nested", root); rmdir(child);
    rmdir(root); snprintf(child, sizeof(child), "%s/deep", tmp); rmdir(child); rmdir(tmp);
    return 0;
}
