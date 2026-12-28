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
#define WIN32_LEAN_AND_MEAN
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "malvado/storage.h"
#include "storage_internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

static volatile LONG concurrent_failed;
static HANDLE concurrent_start;

static DWORD WINAPI
replace_repeatedly(void *argument)
{
    MvStorage *storage = argument;
    assert(WaitForSingleObject(concurrent_start, INFINITE) == WAIT_OBJECT_0);
    static const char old_value[] = "old-complete-value";
    static const char new_value[] = "new-complete-value";
    for (unsigned i = 0; i < 500; ++i) {
        const char *value = i & 1 ? old_value : new_value;
        if (mv_storage_write(storage, "race.bin", value, strlen(value)) != MV_STORAGE_OK) {
            InterlockedExchange(&concurrent_failed, 1);
            break;
        }
        Sleep(0);
    }
    return 0;
}

static void
check_file(const WCHAR *path, const char *expected)
{
    char bytes[16];
    DWORD count = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    assert(ReadFile(file, bytes, sizeof(bytes), &count, NULL));
    assert(CloseHandle(file));
    assert(count == strlen(expected) && !memcmp(bytes, expected, count));
}

static void
check_file_export(const WCHAR *base)
{
    WCHAR old_directory[MAX_PATH], path[MAX_PATH];
    assert(GetCurrentDirectoryW(MAX_PATH, old_directory));
    assert(SetCurrentDirectoryW(base));
    assert(malvado_write_file_atomic("naïve-雪.png", "first", 5) == MV_STORAGE_OK);
    assert(malvado_write_file_atomic("naïve-雪.png", "next", 4) == MV_STORAGE_OK);
    assert(MultiByteToWideChar(CP_UTF8, 0, "naïve-雪.png", -1, path, MAX_PATH));
    check_file(path, "next");
    assert(malvado_write_file_atomic("", "x", 1) == MV_STORAGE_INVALID_ARGUMENT);
    assert(malvado_write_file_atomic("missing\\out.png", "x", 1) == MV_STORAGE_MISSING);
    assert(malvado_write_file_atomic("file:stream.png", "x", 1) == MV_STORAGE_INVALID_PATH);
    assert(CreateDirectoryW(L"folder", NULL));
    assert(malvado_write_file_atomic("folder", "x", 1) == MV_STORAGE_WRONG_KIND);
    assert(malvado_write_file_atomic("folder/", "x", 1) == MV_STORAGE_INVALID_PATH);
    assert(malvado_write_file_atomic("folder/in.png", "inside", 6) == MV_STORAGE_OK);
    assert(CreateHardLinkW(L"hard.png", L"folder\\in.png", NULL));
    assert(malvado_write_file_atomic("hard.png", "x", 1) == MV_STORAGE_WRONG_KIND);
    check_file(L"folder\\in.png", "inside");
    assert(DeleteFileW(L"hard.png") && DeleteFileW(L"folder\\in.png") && DeleteFileW(path));
    /* This call fails if an export left a temporary file. */
    assert(RemoveDirectoryW(L"folder"));
    WIN32_FIND_DATAW found;
    assert(FindFirstFileW(L".mvtmp-*", &found) == INVALID_HANDLE_VALUE);
    assert(SetCurrentDirectoryW(old_directory));
}

int
main(void)
{
    assert(mv_storage_validate_app_id("studio.example-game_2") == MV_STORAGE_OK);
    assert(mv_storage_validate_app_id("Studio.game") == MV_STORAGE_INVALID_IDENTITY);
    WCHAR temp[MAX_PATH], base[MAX_PATH], root[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp));
    assert(swprintf(base, MAX_PATH, L"%lsmv-storage-test-%lu", temp, GetCurrentProcessId()) > 0);
    assert(CreateDirectoryW(base, NULL));
    check_file_export(base);
    assert(swprintf(root, MAX_PATH, L"%ls\\deep\\storage", base) > 0);
    char utf8_root[MAX_PATH * 4];
    assert(WideCharToMultiByte(CP_UTF8, 0, root, -1, utf8_root, sizeof(utf8_root), NULL, NULL));
    MvStorageConfig config = { "test.storage", utf8_root, NULL };
    MvStorage *storage = NULL;
    MvStorageConfig invalid = { "test.storage", "C:\\\\unsafe", NULL };
    assert(mv_storage_create(&invalid, &storage) == MV_STORAGE_INVALID_PATH && !storage);
    assert(mv_storage_create(&config, &storage) == MV_STORAGE_OK);
    int exists = 1;
    assert(mv_storage_exists(storage, "nested/data.bin", &exists) == MV_STORAGE_OK && !exists);
    assert(GetFileAttributesW(root) == INVALID_FILE_ATTRIBUTES);
    const uint8_t bytes[] = { 0, 0xff, 7 };
    assert(mv_storage_write(storage, "nested/data.bin", bytes, sizeof(bytes)) == MV_STORAGE_OK);
    WCHAR folder_path[MAX_PATH], hardlink_path[MAX_PATH], file_path[MAX_PATH];
    assert(swprintf(folder_path, MAX_PATH, L"%ls\\nested\\as-file", root) > 0);
    assert(CreateDirectoryW(folder_path, NULL));
    WCHAR link_path[MAX_PATH];
    assert(swprintf(link_path, MAX_PATH, L"%ls\\nested\\directory-link", root) > 0);
    if (CreateSymbolicLinkW(link_path, folder_path,
            SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        uint8_t *link_copy = NULL;
        size_t link_length = 0;
        assert(mv_storage_read(storage, "nested/directory-link", &link_copy, &link_length) == MV_STORAGE_WRONG_KIND);
        assert(RemoveDirectoryW(link_path));
    }
    uint8_t *invalid_copy = NULL;
    size_t invalid_length = 0;
    assert(mv_storage_read(storage, "nested/as-file", &invalid_copy, &invalid_length) == MV_STORAGE_WRONG_KIND);
    assert(swprintf(file_path, MAX_PATH, L"%ls\\nested\\data.bin", root) > 0);
    assert(swprintf(hardlink_path, MAX_PATH, L"%ls\\hardlink.bin", base) > 0);
    assert(CreateHardLinkW(hardlink_path, file_path, NULL));
    assert(mv_storage_read(storage, "nested/data.bin", &invalid_copy, &invalid_length) == MV_STORAGE_WRONG_KIND);
    assert(DeleteFileW(hardlink_path));
    WCHAR held_path[MAX_PATH];
    assert(swprintf(held_path, MAX_PATH, L"%ls\\nested\\data.bin", root) > 0);
    HANDLE held = CreateFileW(held_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(held != INVALID_HANDLE_VALUE);
    const uint8_t replacement[] = { 9, 8, 7, 0 };
    assert(mv_storage_write(storage, "nested/data.bin", replacement, sizeof(replacement)) == MV_STORAGE_OK);
    uint8_t old_byte = 0;
    DWORD old_read = 0;
    assert(ReadFile(held, &old_byte, 1, &old_read, NULL) && old_read == 1 && old_byte == 0);
    assert(CloseHandle(held));
    assert(mv_storage_write(storage, "nested/empty", NULL, 0) == MV_STORAGE_OK);
    uint8_t *copy = NULL;
    size_t length = 99;
    assert(mv_storage_read(storage, "nested/empty", &copy, &length) == MV_STORAGE_OK);
    assert(length == 0);
    mv_storage_free(copy);
    assert(mv_storage_write(storage, "race.bin", "old-complete-value", 18) == MV_STORAGE_OK);
    MvStorage *writer_storage = NULL;
    assert(mv_storage_create(&config, &writer_storage) == MV_STORAGE_OK);
    concurrent_start = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(concurrent_start);
    HANDLE writer = CreateThread(NULL, 0, replace_repeatedly, writer_storage, 0, NULL);
    assert(writer);
    static const char old_value[] = "old-complete-value";
    static const char new_value[] = "new-complete-value";
    assert(SetEvent(concurrent_start));
    for (unsigned i = 0; i < 500; ++i) {
        uint8_t *value = NULL;
        size_t value_length = 0;
        MvStorageStatus result = mv_storage_read(storage, "race.bin", &value, &value_length);
        if (result != MV_STORAGE_OK ||
            !((value_length == sizeof(old_value) - 1 && !memcmp(value, old_value, value_length)) ||
              (value_length == sizeof(new_value) - 1 && !memcmp(value, new_value, value_length))))
            InterlockedExchange(&concurrent_failed, 1);
        mv_storage_free(value);
    }
    assert(WaitForSingleObject(writer, INFINITE) == WAIT_OBJECT_0);
    mv_storage_destroy(writer_storage);
    assert(CloseHandle(writer));
    assert(CloseHandle(concurrent_start));
    assert(!concurrent_failed);
    assert(mv_storage_delete(storage, "race.bin") == MV_STORAGE_OK);
    assert(mv_storage_read(storage, "missing", &copy, &length) == MV_STORAGE_MISSING);
    assert(mv_storage_mkdir(storage, "nested") == MV_STORAGE_OK);
    assert(mv_storage_write(storage, "nested/naïve-雪.bin", bytes, sizeof(bytes)) == MV_STORAGE_OK);
    assert(mv_storage_read(storage, "nested/naïve-雪.bin", &copy, &length) == MV_STORAGE_OK);
    assert(length == sizeof(bytes) && memcmp(copy, bytes, length) == 0);
    mv_storage_free(copy);
    assert(mv_storage_read(storage, "nested/data.bin", &copy, &length) == MV_STORAGE_OK);
    assert(length == sizeof(replacement) && memcmp(copy, replacement, length) == 0);
    mv_storage_free(copy);
    MvStorageEntry *entries = NULL;
    size_t count = 0;
    assert(mv_storage_list(storage, "nested", &entries, &count) == MV_STORAGE_OK);
    assert(count == 4);
    mv_storage_list_free(entries, count);
    entries = NULL;
    assert(mv_storage_list(storage, NULL, &entries, &count) == MV_STORAGE_OK);
    assert(count == 1 && entries[0].kind == MV_STORAGE_KIND_DIRECTORY);
    mv_storage_list_free(entries, count);
    assert(mv_storage_exists(storage, "missing", &exists) == MV_STORAGE_OK && !exists);
    assert(mv_storage_write(storage, "../escape", bytes, sizeof(bytes)) == MV_STORAGE_INVALID_PATH);
    assert(mv_storage_delete(storage, "nested/data.bin") == MV_STORAGE_OK);
    assert(mv_storage_delete(storage, "nested/data.bin") == MV_STORAGE_MISSING);
    assert(mv_storage_delete(storage, "nested/empty") == MV_STORAGE_OK);
    assert(mv_storage_delete(storage, "nested/naïve-雪.bin") == MV_STORAGE_OK);
    mv_storage_destroy(storage);
    WCHAR local_app_data[MAX_PATH], default_root[MAX_PATH];
    DWORD local_length = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, MAX_PATH);
    assert(local_length && local_length < MAX_PATH);
    char default_id[64];
    snprintf(default_id, sizeof(default_id), "test.storage.win.%lu", GetCurrentProcessId());
    MvStorageConfig default_config = { default_id, NULL, NULL };
    MvStorage *default_storage = NULL;
    assert(mv_storage_create(&default_config, &default_storage) == MV_STORAGE_OK);
    char *default_directory = NULL;
    assert(mv_storage_dir(default_storage, &default_directory) == MV_STORAGE_OK);
    WCHAR expected_prefix[MAX_PATH];
    assert(swprintf(expected_prefix, MAX_PATH, L"%ls\\", local_app_data) > 0);
    WCHAR actual_directory[MAX_PATH];
    assert(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, default_directory, -1,
        actual_directory, MAX_PATH));
    assert(!_wcsnicmp(actual_directory, expected_prefix, wcslen(expected_prefix)));
    WCHAR id_wide[64];
    assert(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, default_id, -1, id_wide, 64));
    assert(swprintf(default_root, MAX_PATH, L"%ls\\%ls", local_app_data, id_wide) > 0);
    mv_storage_free(default_directory);
    assert(mv_storage_write(default_storage, "isolated", "yes", 3) == MV_STORAGE_OK);
    mv_storage_destroy(default_storage);
    WCHAR default_file[MAX_PATH];
    assert(swprintf(default_file, MAX_PATH, L"%ls\\isolated", default_root) > 0);
    assert(DeleteFileW(default_file));
    assert(RemoveDirectoryW(default_root));
    WCHAR child[MAX_PATH];
    assert(swprintf(child, MAX_PATH, L"%ls\\nested", root) > 0);
    assert(RemoveDirectoryW(folder_path));
    assert(RemoveDirectoryW(child));
    assert(RemoveDirectoryW(root));
    assert(swprintf(child, MAX_PATH, L"%ls\\deep", base) > 0);
    assert(RemoveDirectoryW(child));
    assert(RemoveDirectoryW(base));
    return 0;
}
