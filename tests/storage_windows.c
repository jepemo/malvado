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
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

int
main(void)
{
    assert(mv_storage_validate_app_id("studio.example-game_2") == MV_STORAGE_OK);
    assert(mv_storage_validate_app_id("Studio.game") == MV_STORAGE_INVALID_IDENTITY);
    WCHAR temp[MAX_PATH], base[MAX_PATH], root[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp));
    assert(swprintf(base, MAX_PATH, L"%lsmv-storage-test-%lu", temp, GetCurrentProcessId()) > 0);
    assert(CreateDirectoryW(base, NULL));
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
    assert(count == 3);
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
    WCHAR child[MAX_PATH];
    assert(swprintf(child, MAX_PATH, L"%ls\\nested", root) > 0);
    assert(RemoveDirectoryW(child));
    assert(RemoveDirectoryW(root));
    assert(swprintf(child, MAX_PATH, L"%ls\\deep", base) > 0);
    assert(RemoveDirectoryW(child));
    assert(RemoveDirectoryW(base));
    return 0;
}
