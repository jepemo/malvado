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
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "malvado/storage.h"
#include "storage_internal.h"
#include "entropy.h"
#include <windows.h>
#include <winternl.h>
#include <shlobj.h>
#include <stdint.h>
#include <limits.h>
#include <knownfolders.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define STORAGE_FILE_MAX (64u * 1024u * 1024u)
#ifndef FILE_OPEN_REPARSE_POINT
#define FILE_OPEN_REPARSE_POINT 0x00200000
#endif
#ifndef FILE_OPEN
#define FILE_OPEN 1
#endif
#ifndef FILE_CREATE
#define FILE_CREATE 2
#endif
#ifndef FILE_DIRECTORY_FILE
#define FILE_DIRECTORY_FILE 0x00000001
#endif
#ifndef FILE_NON_DIRECTORY_FILE
#define FILE_NON_DIRECTORY_FILE 0x00000040
#endif
#ifndef FILE_SYNCHRONOUS_IO_NONALERT
#define FILE_SYNCHRONOUS_IO_NONALERT 0x00000020
#endif
#ifndef FILE_OPEN_FOR_BACKUP_INTENT
#define FILE_OPEN_FOR_BACKUP_INTENT 0x00004000
#endif

typedef NTSTATUS (NTAPI *NtCreateFileFn)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES,
    PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
typedef NTSTATUS (NTAPI *NtSetInformationFileFn)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, FILE_INFORMATION_CLASS);
typedef struct MvRenameInfo {
    ULONG flags;
    HANDLE root;
    ULONG name_bytes;
    WCHAR name[1];
} MvRenameInfo;
#define MV_FILE_RENAME_INFORMATION_EX 65
#define MV_RENAME_REPLACE_IF_EXISTS 0x00000001
#define MV_RENAME_POSIX_SEMANTICS 0x00000002
typedef struct MvDispositionInfo { BOOLEAN remove; } MvDispositionInfo;

struct MvStorage {
    HANDLE root;
    WCHAR *root_path;
    char *root_utf8;
    WCHAR *known_parent_path;
    WCHAR *root_component;
};

static NtCreateFileFn nt_create_file;
static NtSetInformationFileFn nt_set_file;
static INIT_ONCE nt_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK
load_nt_functions(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return 0;
    nt_create_file = (NtCreateFileFn)(void *)GetProcAddress(ntdll, "NtCreateFile");
    nt_set_file = (NtSetInformationFileFn)(void *)GetProcAddress(ntdll, "NtSetInformationFile");
    return nt_create_file && nt_set_file;
}

static MvStorageStatus
win_error(DWORD error)
{
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return MV_STORAGE_MISSING;
    if (error == ERROR_ACCESS_DENIED || error == ERROR_WRITE_PROTECT) return MV_STORAGE_PERMISSION;
    if (error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_OUTOFMEMORY) return MV_STORAGE_OUT_OF_MEMORY;
    if (error == ERROR_FILENAME_EXCED_RANGE || error == ERROR_BUFFER_OVERFLOW) return MV_STORAGE_LIMIT;
    if (error == ERROR_DIRECTORY) return MV_STORAGE_WRONG_KIND;
    if (error == ERROR_CALL_NOT_IMPLEMENTED || error == ERROR_NOT_SUPPORTED) return MV_STORAGE_UNSUPPORTED;
    return MV_STORAGE_IO;
}

static MvStorageStatus
nt_error(NTSTATUS status)
{
    switch ((ULONG)status) {
    case 0xC0000034: case 0xC000003A: return MV_STORAGE_MISSING; /* OBJECT/PATH_NAME_NOT_FOUND */
    case 0xC0000022: return MV_STORAGE_PERMISSION;
    case 0xC0000035: return MV_STORAGE_WRONG_KIND; /* OBJECT_NAME_COLLISION */
    case 0xC00000BA: return MV_STORAGE_WRONG_KIND; /* FILE_IS_A_DIRECTORY */
    case 0xC0000101: case 0xC0000103: return MV_STORAGE_WRONG_KIND; /* NOT_A_DIRECTORY / NOT_A_FILE */
    case 0xC0000043: return MV_STORAGE_PERMISSION; /* SHARING_VIOLATION */
    case 0xC000009A: return MV_STORAGE_OUT_OF_MEMORY;
    case 0xC00000BB: return MV_STORAGE_UNSUPPORTED;
    default: return MV_STORAGE_IO;
    }
}

static WCHAR *
utf8_to_wide(const char *text)
{
    if (!text || !mv_storage_utf8_valid((const unsigned char *)text)) return NULL;
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (!count) return NULL;
    WCHAR *wide = malloc((size_t)count * sizeof(*wide));
    if (!wide) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count)) { free(wide); return NULL; }
    return wide;
}

static char *
wide_to_utf8(const WCHAR *text)
{
    int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, NULL, 0, NULL, NULL);
    if (!count) return NULL;
    char *utf8 = malloc((size_t)count);
    if (!utf8) return NULL;
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, utf8, count, NULL, NULL)) { free(utf8); return NULL; }
    return utf8;
}

static WCHAR *
wide_duplicate(const WCHAR *text)
{
    size_t count = wcslen(text) + 1;
    WCHAR *copy = malloc(count * sizeof(*copy));
    if (copy) memcpy(copy, text, count * sizeof(*copy));
    return copy;
}

static MvStorageStatus
open_relative_ex(HANDLE parent, const WCHAR *name, ACCESS_MASK access, ULONG disposition,
                 ULONG options, ULONG share, HANDLE *out, NTSTATUS *native_status)
{
    UNICODE_STRING string;
    size_t chars = wcslen(name);
    if (!chars || chars * sizeof(WCHAR) > USHRT_MAX) return MV_STORAGE_LIMIT;
    string.Buffer = (PWSTR)name;
    string.Length = (USHORT)(chars * sizeof(WCHAR));
    string.MaximumLength = string.Length;
    OBJECT_ATTRIBUTES attributes;
    InitializeObjectAttributes(&attributes, &string, OBJ_CASE_INSENSITIVE, parent, NULL);
    IO_STATUS_BLOCK io;
    HANDLE handle = INVALID_HANDLE_VALUE;
    NTSTATUS status = nt_create_file(&handle, access | SYNCHRONIZE, &attributes, &io, NULL,
        FILE_ATTRIBUTE_NORMAL, share, disposition,
        options | FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (native_status) *native_status = status;
    if (status < 0) return nt_error(status);
    *out = handle;
    return MV_STORAGE_OK;
}

static MvStorageStatus
open_relative(HANDLE parent, const WCHAR *name, ACCESS_MASK access, ULONG disposition,
              ULONG options, ULONG share, HANDLE *out)
{
    return open_relative_ex(parent, name, access, disposition, options, share, out, NULL);
}

static MvStorageStatus
verify_handle(HANDLE handle, int want_directory, int require_single_link)
{
    FILE_ATTRIBUTE_TAG_INFO tag;
    if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag))) return win_error(GetLastError());
    if (tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) return MV_STORAGE_WRONG_KIND;
    if (!!(tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != !!want_directory) return MV_STORAGE_WRONG_KIND;
    if (require_single_link) {
        FILE_STANDARD_INFO info;
        if (!GetFileInformationByHandleEx(handle, FileStandardInfo, &info, sizeof(info))) return win_error(GetLastError());
        if (info.NumberOfLinks != 1) return MV_STORAGE_WRONG_KIND;
    }
    return MV_STORAGE_OK;
}

/* Validate the name Windows actually opened, not only the spelling supplied
 * by the caller. This also catches NTFS short-name aliases of reserved names. */
static MvStorageStatus
validate_handle_name(HANDLE handle)
{
    WCHAR name_buffer[16384];
    DWORD chars = GetFinalPathNameByHandleW(handle, name_buffer,
        (DWORD)(sizeof(name_buffer) / sizeof(*name_buffer)), FILE_NAME_NORMALIZED | VOLUME_NAME_NT);
    if (!chars) return win_error(GetLastError());
    if (chars >= sizeof(name_buffer) / sizeof(*name_buffer)) return MV_STORAGE_LIMIT;
    size_t start = chars;
    while (start && name_buffer[start - 1] != L'\\' && name_buffer[start - 1] != L'/') start--;
    if (start == chars) return MV_STORAGE_INVALID_PATH;
    char *name = wide_to_utf8(name_buffer + start);
    if (!name) return MV_STORAGE_OUT_OF_MEMORY;
    MvStorageStatus status = mv_storage_validate_path(name);
    free(name);
    return status;
}

static MvStorageStatus
open_child_dir(HANDLE parent, const WCHAR *name, int create, HANDLE *out)
{
    HANDLE child;
    MvStorageStatus status = open_relative(parent, name, FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES,
        FILE_OPEN, FILE_DIRECTORY_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE, &child);
    if (status == MV_STORAGE_MISSING && create) {
        status = open_relative(parent, name, FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES | FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY,
            FILE_CREATE, FILE_DIRECTORY_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE, &child);
        if (status == MV_STORAGE_WRONG_KIND) status = open_relative(parent, name,
            FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES, FILE_OPEN, FILE_DIRECTORY_FILE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, &child);
    }
    if (status != MV_STORAGE_OK) return status;
    status = verify_handle(child, 1, 0);
    if (status == MV_STORAGE_OK) status = validate_handle_name(child);
    if (status != MV_STORAGE_OK) { CloseHandle(child); return status; }
    *out = child;
    return MV_STORAGE_OK;
}

static MvStorageStatus
ensure_root(MvStorage *storage, int create)
{
    if (storage->root != INVALID_HANDLE_VALUE) return MV_STORAGE_OK;
    if (storage->known_parent_path) {
        HANDLE parent = CreateFileW(storage->known_parent_path,
            FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (parent == INVALID_HANDLE_VALUE) return win_error(GetLastError());
        MvStorageStatus status = verify_handle(parent, 1, 0);
        if (status == MV_STORAGE_OK) status = open_child_dir(parent, storage->root_component, create, &storage->root);
        CloseHandle(parent);
        return status;
    }
    WCHAR *path = wide_duplicate(storage->root_path);
    if (!path) return MV_STORAGE_OUT_OF_MEMORY;
    for (WCHAR *p = path; *p; ++p) if (*p == L'/') *p = L'\\';
    WCHAR drive_root[] = { path[0], L':', L'\\', 0 };
    HANDLE root = CreateFileW(drive_root, FILE_LIST_DIRECTORY | FILE_TRAVERSE | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (root == INVALID_HANDLE_VALUE) { MvStorageStatus error = win_error(GetLastError()); free(path); return error; }
    MvStorageStatus status = verify_handle(root, 1, 0);
    WCHAR *part = path + 3;
    while (status == MV_STORAGE_OK && *part) {
        WCHAR *slash = wcschr(part, L'\\');
        if (slash) *slash = 0;
        HANDLE next;
        status = open_child_dir(root, part, create, &next);
        if (status == MV_STORAGE_OK) { CloseHandle(root); root = next; }
        if (!slash) break;
        part = slash + 1;
    }
    free(path);
    if (status != MV_STORAGE_OK) { CloseHandle(root); return status; }
    storage->root = root;
    return MV_STORAGE_OK;
}

static MvStorageStatus
walk_parent(MvStorage *storage, const char *path, int create, HANDLE *parent, WCHAR **leaf)
{
    MvStorageStatus status = mv_storage_validate_path(path);
    if (status != MV_STORAGE_OK) return status;
    status = ensure_root(storage, create);
    if (status != MV_STORAGE_OK) return status;
    WCHAR *wide = utf8_to_wide(path);
    if (!wide) return MV_STORAGE_OUT_OF_MEMORY;
    HANDLE current = storage->root;
    if (!DuplicateHandle(GetCurrentProcess(), current, GetCurrentProcess(), &current, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        free(wide); return win_error(GetLastError());
    }
    WCHAR *part = wide;
    for (WCHAR *slash; (slash = wcschr(part, L'/')) != NULL;) {
        *slash = 0;
        HANDLE next;
        status = open_child_dir(current, part, create, &next);
        if (status != MV_STORAGE_OK) { CloseHandle(current); free(wide); return status; }
        CloseHandle(current); current = next; part = slash + 1;
    }
    *leaf = wide_duplicate(part);
    free(wide);
    if (!*leaf) { CloseHandle(current); return MV_STORAGE_OUT_OF_MEMORY; }
    *parent = current;
    return MV_STORAGE_OK;
}

static MvStorageStatus
root_configuration(const MvStorageConfig *config, WCHAR **path, char **utf8,
                   WCHAR **known_parent, WCHAR **root_component)
{
    WCHAR *wide = NULL;
    if (config->directory) {
        if (strlen(config->directory) > 1024) return MV_STORAGE_LIMIT;
        wide = utf8_to_wide(config->directory);
        if (!wide) return mv_storage_utf8_valid((const unsigned char *)config->directory)
            ? MV_STORAGE_OUT_OF_MEMORY : MV_STORAGE_INVALID_PATH;
        if (!(((wide[0] >= L'A' && wide[0] <= L'Z') || (wide[0] >= L'a' && wide[0] <= L'z')) &&
              wide[1] == L':' && (wide[2] == L'\\' || wide[2] == L'/') && wide[3])) {
            free(wide); return MV_STORAGE_INVALID_PATH;
        }
        /* Validate before walking. Never let an empty component terminate
         * traversal early and select an ancestor as the storage root. */
        for (WCHAR *p = wide + 3; *p; ++p) if (*p == L'\\') *p = L'/';
        char *relative = wide_to_utf8(wide + 3);
        if (!relative) { free(wide); return MV_STORAGE_OUT_OF_MEMORY; }
        MvStorageStatus status = mv_storage_validate_path(relative);
        free(relative);
        if (status != MV_STORAGE_OK) { free(wide); return status; }
    } else {
        PWSTR local = NULL;
        HRESULT result = SHGetKnownFolderPath(&FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, NULL, &local);
        if (FAILED(result) || !local) return MV_STORAGE_UNCONFIGURED;
        if (wcslen(local) > 1024) { CoTaskMemFree(local); return MV_STORAGE_LIMIT; }
        size_t needed = wcslen(local) + strlen(config->app_id) + 2;
        wide = calloc(needed, sizeof(WCHAR));
        if (!wide) { CoTaskMemFree(local); return MV_STORAGE_OUT_OF_MEMORY; }
        wcscpy(wide, local); wcscat(wide, L"\\");
        WCHAR *id = utf8_to_wide(config->app_id);
        if (!id) { free(wide); CoTaskMemFree(local); return MV_STORAGE_OUT_OF_MEMORY; }
        *known_parent = wide_duplicate(local);
        *root_component = wide_duplicate(id);
        if (!*known_parent || !*root_component) {
            free(*known_parent); free(*root_component); *known_parent = NULL; *root_component = NULL;
            free(id); free(wide); CoTaskMemFree(local); return MV_STORAGE_OUT_OF_MEMORY;
        }
        wcscat(wide, id); free(id); CoTaskMemFree(local);
    }
    char *converted = wide_to_utf8(wide);
    if (!converted) { free(wide); return MV_STORAGE_OUT_OF_MEMORY; }
    if (strlen(converted) > 1024) { free(converted); free(wide); return MV_STORAGE_LIMIT; }
    *path = wide; *utf8 = converted;
    return MV_STORAGE_OK;
}

MvStorageStatus
mv_storage_create(const MvStorageConfig *config, MvStorage **out)
{
    if (!config || !out) return MV_STORAGE_INVALID_ARGUMENT;
    MvStorageStatus status = mv_storage_validate_app_id(config->app_id);
    if (status != MV_STORAGE_OK) return status;
    if (!InitOnceExecuteOnce(&nt_once, load_nt_functions, NULL, NULL)) return MV_STORAGE_UNSUPPORTED;
    MvStorage *storage = calloc(1, sizeof(*storage));
    if (!storage) return MV_STORAGE_OUT_OF_MEMORY;
    storage->root = INVALID_HANDLE_VALUE;
    status = root_configuration(config, &storage->root_path, &storage->root_utf8,
        &storage->known_parent_path, &storage->root_component);
    if (status != MV_STORAGE_OK) { mv_storage_destroy(storage); return status; }
    *out = storage;
    return MV_STORAGE_OK;
}

void
mv_storage_destroy(MvStorage *storage)
{
    if (!storage) return;
    if (storage->root != INVALID_HANDLE_VALUE) CloseHandle(storage->root);
    free(storage->root_path); free(storage->root_utf8); free(storage->known_parent_path);
    free(storage->root_component); free(storage);
}

MvStorageStatus
mv_storage_dir(MvStorage *storage, char **out)
{
    if (!storage || !out) return MV_STORAGE_INVALID_ARGUMENT;
    size_t length = strlen(storage->root_utf8) + 1;
    char *copy = malloc(length);
    if (!copy) return MV_STORAGE_OUT_OF_MEMORY;
    memcpy(copy, storage->root_utf8, length); *out = copy;
    return MV_STORAGE_OK;
}

MvStorageStatus
malvado_storage_read_bounded(MvStorage *storage, const char *path,
    size_t max_bytes, uint8_t **bytes, size_t *length)
{
    if (!storage || !bytes || !length) return MV_STORAGE_INVALID_ARGUMENT;
    if (max_bytes > STORAGE_FILE_MAX) max_bytes = STORAGE_FILE_MAX;
    HANDLE parent; WCHAR *leaf;
    MvStorageStatus status = walk_parent(storage, path, 0, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    HANDLE file;
    for (unsigned attempt = 0;; ++attempt) {
        NTSTATUS native_status = 0;
        status = open_relative_ex(parent, leaf, FILE_READ_DATA | FILE_READ_ATTRIBUTES, FILE_OPEN,
            FILE_NON_DIRECTORY_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            &file, &native_status);
        free(leaf); CloseHandle(parent);
        if (status == MV_STORAGE_OK) break;
        if ((ULONG)native_status != 0xC0000056 || attempt == 2) return status; /* DELETE_PENDING */
        status = walk_parent(storage, path, 0, &parent, &leaf);
        if (status != MV_STORAGE_OK) return status;
    }
    for (unsigned attempt = 0;; ++attempt) {
        status = verify_handle(file, 0, 1);
        if (status == MV_STORAGE_OK) status = validate_handle_name(file);
        if (status != MV_STORAGE_OK) {
            FILE_STANDARD_INFO info;
            int detached = GetFileInformationByHandleEx(file, FileStandardInfo, &info, sizeof(info)) &&
                info.NumberOfLinks == 0;
            CloseHandle(file);
            if (detached && attempt < 2) {
                status = walk_parent(storage, path, 0, &parent, &leaf);
                if (status != MV_STORAGE_OK) return status;
                status = open_relative(parent, leaf, FILE_READ_DATA | FILE_READ_ATTRIBUTES, FILE_OPEN,
                    FILE_NON_DIRECTORY_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &file);
                free(leaf); CloseHandle(parent);
                if (status == MV_STORAGE_OK) continue;
            }
            return status;
        }
        break;
    }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size)) { status = win_error(GetLastError()); CloseHandle(file); return status; }
    if (size.QuadPart < 0 || (uint64_t)size.QuadPart > max_bytes) {
        CloseHandle(file);
        return MV_STORAGE_LIMIT;
    }
    size_t cap = (size_t)size.QuadPart, used = 0;
    uint8_t *data = malloc(cap ? cap : 1);
    if (!data) { CloseHandle(file); return MV_STORAGE_OUT_OF_MEMORY; }
    for (;;) {
        if (used == cap) {
            if (cap == max_bytes) {
                BYTE extra;
                DWORD got = 0;
                if (!ReadFile(file, &extra, 1, &got, NULL)) { status = win_error(GetLastError()); free(data); CloseHandle(file); return status; }
                if (got) { free(data); CloseHandle(file); return MV_STORAGE_LIMIT; }
                break;
            }
            size_t grown_cap = cap ? cap * 2 : 4096;
            if (grown_cap > max_bytes) grown_cap = max_bytes;
            uint8_t *grown = realloc(data, grown_cap);
            if (!grown) { free(data); CloseHandle(file); return MV_STORAGE_OUT_OF_MEMORY; }
            data = grown; cap = grown_cap;
        }
        DWORD got = 0, request = (DWORD)((cap - used) > MAXDWORD ? MAXDWORD : cap - used);
        if (!ReadFile(file, data + used, request, &got, NULL)) { status = win_error(GetLastError()); free(data); CloseHandle(file); return status; }
        if (!got) break;
        used += got;
    }
    if (CloseHandle(file) == 0) { status = win_error(GetLastError()); free(data); return status; }
    *bytes = data; *length = used;
    return MV_STORAGE_OK;
}

MvStorageStatus
mv_storage_read(MvStorage *storage, const char *path, uint8_t **bytes, size_t *length)
{
    return malvado_storage_read_bounded(storage, path, STORAGE_FILE_MAX, bytes, length);
}

MvStorageStatus
mv_storage_write(MvStorage *storage, const char *path, const void *bytes, size_t length)
{
    if (!storage || (!bytes && length)) return MV_STORAGE_INVALID_ARGUMENT;
    if (length > STORAGE_FILE_MAX) return MV_STORAGE_LIMIT;
    HANDLE parent; WCHAR *leaf;
    MvStorageStatus status = walk_parent(storage, path, 1, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    uint8_t random[12]; WCHAR temp[32];
    if (!malvado_random_bytes(random, sizeof(random))) { free(leaf); CloseHandle(parent); return MV_STORAGE_IO; }
    static const WCHAR hex[] = L"0123456789abcdef";
    memcpy(temp, L".mvtmp-", 7 * sizeof(WCHAR));
    for (size_t i = 0; i < sizeof(random); i++) { temp[7 + 2 * i] = hex[random[i] >> 4]; temp[8 + 2 * i] = hex[random[i] & 15]; }
    temp[31] = 0;
    HANDLE file;
    status = open_relative(parent, temp, FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | DELETE, FILE_CREATE,
        FILE_NON_DIRECTORY_FILE, FILE_SHARE_WRITE | FILE_SHARE_DELETE, &file);
    if (status != MV_STORAGE_OK) { free(leaf); CloseHandle(parent); return status; }
    size_t offset = 0;
    while (offset < length) {
        DWORD written = 0, request = (DWORD)((length - offset) > MAXDWORD ? MAXDWORD : length - offset);
        if (!WriteFile(file, (const uint8_t *)bytes + offset, request, &written, NULL) || !written) {
            status = MV_STORAGE_IO; goto write_fail;
        }
        offset += written;
    }
    if (!FlushFileBuffers(file)) { status = win_error(GetLastError()); goto write_fail; }
    HANDLE staged;
    status = open_relative(parent, temp, FILE_READ_ATTRIBUTES | DELETE, FILE_OPEN,
        FILE_NON_DIRECTORY_FILE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &staged);
    if (status != MV_STORAGE_OK) goto write_fail;
    if (!CloseHandle(file)) { status = win_error(GetLastError()); file = staged; goto write_fail; }
    file = staged;
    HANDLE old;
    status = open_relative(parent, leaf, FILE_READ_ATTRIBUTES, FILE_OPEN, FILE_NON_DIRECTORY_FILE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, &old);
    if (status == MV_STORAGE_OK) {
        status = verify_handle(old, 0, 1);
        if (status == MV_STORAGE_OK) status = validate_handle_name(old);
        CloseHandle(old);
        if (status != MV_STORAGE_OK) goto write_fail;
    } else if (status != MV_STORAGE_MISSING) goto write_fail;
    size_t name_bytes = wcslen(leaf) * sizeof(WCHAR);
    size_t info_bytes = sizeof(MvRenameInfo) + name_bytes;
    MvRenameInfo *rename = calloc(1, info_bytes);
    if (!rename) { status = MV_STORAGE_OUT_OF_MEMORY; goto write_fail; }
    rename->flags = MV_RENAME_REPLACE_IF_EXISTS | MV_RENAME_POSIX_SEMANTICS;
    rename->root = parent; rename->name_bytes = (ULONG)name_bytes;
    memcpy(rename->name, leaf, name_bytes);
    IO_STATUS_BLOCK io;
    NTSTATUS renamed = nt_set_file(file, &io, rename, (ULONG)info_bytes,
        (FILE_INFORMATION_CLASS)MV_FILE_RENAME_INFORMATION_EX);
    free(rename);
    if (renamed < 0) {
        /* Do not retry with legacy FileRenameInformation: that would change
         * replacement behavior for callers with open destination readers. */
        status = ((ULONG)renamed == 0xC0000003 || (ULONG)renamed == 0xC000000D)
            ? MV_STORAGE_UNSUPPORTED : nt_error(renamed);
        goto write_fail;
    }
    status = CloseHandle(file) ? MV_STORAGE_OK : MV_STORAGE_POST_COMMIT;
    CloseHandle(parent); free(leaf); return status;
write_fail:
    {
        MvDispositionInfo disposition = { TRUE };
        SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition));
        CloseHandle(file); CloseHandle(parent); free(leaf); return status;
    }
}

static MvStorageStatus
check_export_target(const WCHAR *path)
{
    HANDLE old = CreateFileW(path, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (old == INVALID_HANDLE_VALUE) {
        MvStorageStatus status = win_error(GetLastError());
        return status == MV_STORAGE_MISSING ? MV_STORAGE_OK : status;
    }
    MvStorageStatus status = verify_handle(old, 0, 1);
    CloseHandle(old);
    return status;
}

static MvStorageStatus
write_new_file(const WCHAR *path, const void *bytes, size_t length)
{
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return win_error(GetLastError());
    MvStorageStatus status = MV_STORAGE_OK;
    size_t offset = 0;
    while (status == MV_STORAGE_OK && offset < length) {
        DWORD written = 0, request = (DWORD)((length - offset) > MAXDWORD ? MAXDWORD : length - offset);
        if (!WriteFile(file, (const uint8_t *)bytes + offset, request, &written, NULL)) status = win_error(GetLastError());
        else if (!written) status = MV_STORAGE_IO;
        offset += written;
    }
    if (status == MV_STORAGE_OK && !FlushFileBuffers(file)) status = win_error(GetLastError());
    if (!CloseHandle(file) && status == MV_STORAGE_OK) status = win_error(GetLastError());
    if (status != MV_STORAGE_OK) DeleteFileW(path);
    return status;
}

MvStorageStatus
malvado_write_file_atomic(const char *path, const void *bytes, size_t length)
{
    if (!path || !*path || (!bytes && length)) return MV_STORAGE_INVALID_ARGUMENT;
    if (!mv_storage_utf8_valid((const unsigned char *)path)) return MV_STORAGE_INVALID_PATH;
    WCHAR *target = utf8_to_wide(path);
    if (!target) return MV_STORAGE_OUT_OF_MEMORY;
    size_t leaf = target[0] && target[1] == L':' ? 2 : 0;
    for (size_t i = leaf; target[i]; ++i)
        if (target[i] == L'\\' || target[i] == L'/') leaf = i + 1;
    /* A later colon names an NTFS stream, not a file. */
    if (!target[leaf] || wcschr(target + leaf, L':')) { free(target); return MV_STORAGE_INVALID_PATH; }
    uint8_t random[12];
    if (!malvado_random_bytes(random, sizeof(random))) { free(target); return MV_STORAGE_IO; }
    WCHAR *temp = malloc((leaf + 32) * sizeof(*temp));
    if (!temp) { free(target); return MV_STORAGE_OUT_OF_MEMORY; }
    static const WCHAR hex[] = L"0123456789abcdef";
    memcpy(temp, target, leaf * sizeof(*temp));
    memcpy(temp + leaf, L".mvtmp-", 7 * sizeof(*temp));
    for (size_t i = 0; i < sizeof(random); ++i) {
        temp[leaf + 7 + 2 * i] = hex[random[i] >> 4];
        temp[leaf + 8 + 2 * i] = hex[random[i] & 15];
    }
    temp[leaf + 31] = 0;
    MvStorageStatus status = write_new_file(temp, bytes, length);
    if (status == MV_STORAGE_OK) {
        status = check_export_target(target);
        if (status == MV_STORAGE_OK &&
            !MoveFileExW(temp, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            status = win_error(GetLastError());
        if (status != MV_STORAGE_OK) DeleteFileW(temp);
    }
    free(temp);
    free(target);
    return status;
}

static MvStorageStatus
open_path(MvStorage *storage, const char *path, ACCESS_MASK access, HANDLE *handle)
{
    HANDLE parent; WCHAR *leaf;
    MvStorageStatus status = walk_parent(storage, path, 0, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    status = open_relative(parent, leaf, access, FILE_OPEN,
        FILE_OPEN_FOR_BACKUP_INTENT, FILE_SHARE_READ | FILE_SHARE_WRITE, handle);
    free(leaf); CloseHandle(parent);
    if (status == MV_STORAGE_OK) {
        FILE_ATTRIBUTE_TAG_INFO tag;
        if (!GetFileInformationByHandleEx(*handle, FileAttributeTagInfo, &tag, sizeof(tag))) status = win_error(GetLastError());
        else if (tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) status = MV_STORAGE_WRONG_KIND;
        else status = validate_handle_name(*handle);
        if (status == MV_STORAGE_OK && !(tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY)) status = verify_handle(*handle, 0, 1);
        if (status != MV_STORAGE_OK) { CloseHandle(*handle); *handle = INVALID_HANDLE_VALUE; }
    }
    return status;
}

MvStorageStatus
mv_storage_exists(MvStorage *storage, const char *path, int *out)
{
    if (!storage || !out) return MV_STORAGE_INVALID_ARGUMENT;
    HANDLE handle;
    MvStorageStatus status = open_path(storage, path, FILE_READ_ATTRIBUTES, &handle);
    if (status == MV_STORAGE_MISSING) { *out = 0; return MV_STORAGE_OK; }
    if (status != MV_STORAGE_OK) return status;
    FILE_ATTRIBUTE_TAG_INFO tag;
    if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag))) status = win_error(GetLastError());
    else *out = (tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    CloseHandle(handle); return status;
}

MvStorageStatus
mv_storage_delete(MvStorage *storage, const char *path)
{
    if (!storage) return MV_STORAGE_INVALID_ARGUMENT;
    HANDLE file;
    MvStorageStatus status = open_path(storage, path, FILE_READ_ATTRIBUTES | DELETE, &file);
    if (status != MV_STORAGE_OK) return status;
    status = verify_handle(file, 0, 1);
    if (status != MV_STORAGE_OK) { CloseHandle(file); return status; }
    MvDispositionInfo disposition = { TRUE };
    if (!SetFileInformationByHandle(file, FileDispositionInfo, &disposition, sizeof(disposition))) status = win_error(GetLastError());
    else status = MV_STORAGE_OK;
    CloseHandle(file); return status;
}

MvStorageStatus
mv_storage_mkdir(MvStorage *storage, const char *path)
{
    if (!storage) return MV_STORAGE_INVALID_ARGUMENT;
    HANDLE parent; WCHAR *leaf;
    MvStorageStatus status = walk_parent(storage, path, 1, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    HANDLE directory;
    status = open_child_dir(parent, leaf, 1, &directory);
    if (status == MV_STORAGE_OK) CloseHandle(directory);
    CloseHandle(parent); free(leaf); return status;
}

MvStorageStatus
mv_storage_list(MvStorage *storage, const char *path, MvStorageEntry **entries, size_t *count)
{
    if (!storage || !entries || !count) return MV_STORAGE_INVALID_ARGUMENT;
    HANDLE directory;
    MvStorageStatus status;
    if (!path) { status = ensure_root(storage, 0); directory = storage->root; }
    else status = open_path(storage, path, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES, &directory);
    if (status != MV_STORAGE_OK) return status;
    status = verify_handle(directory, 1, 0);
    if (status != MV_STORAGE_OK) { if (path) CloseHandle(directory); return status; }
    _Alignas(FILE_ID_BOTH_DIR_INFO) BYTE buffer[32768];
    MvStorageEntry *result = NULL; size_t used = 0, scanned = 0; BOOLEAN restart = TRUE;
    for (;;) {
        if (!GetFileInformationByHandleEx(directory, restart ? FileIdBothDirectoryRestartInfo : FileIdBothDirectoryInfo,
                buffer, sizeof(buffer))) {
            DWORD error = GetLastError();
            if (error == ERROR_NO_MORE_FILES) break;
            status = win_error(error); goto list_fail;
        }
        restart = FALSE;
        FILE_ID_BOTH_DIR_INFO *entry = (FILE_ID_BOTH_DIR_INFO *)buffer;
        for (;;) {
            if (++scanned > STORAGE_SCAN_MAX) { status = MV_STORAGE_LIMIT; goto list_fail; }
            size_t chars = entry->FileNameLength / sizeof(WCHAR);
            if (!(entry->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && chars && chars < 1024 &&
                !(chars == 1 && entry->FileName[0] == L'.') && !(chars == 2 && entry->FileName[0] == L'.' && entry->FileName[1] == L'.')) {
                WCHAR name[1024]; memcpy(name, entry->FileName, chars * sizeof(WCHAR)); name[chars] = 0;
                char *utf8 = wide_to_utf8(name);
                if (utf8 && mv_storage_validate_path(utf8) == MV_STORAGE_OK) {
                    int is_directory = (entry->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                    HANDLE child;
                    status = open_relative(directory, name, FILE_READ_ATTRIBUTES, FILE_OPEN,
                        is_directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &child);
                    if (status == MV_STORAGE_OK) { status = verify_handle(child, is_directory, !is_directory); CloseHandle(child); }
                    if (status == MV_STORAGE_WRONG_KIND || status == MV_STORAGE_MISSING) { free(utf8); goto next_entry; }
                    if (status != MV_STORAGE_OK) { free(utf8); goto list_fail; }
                    if (used == STORAGE_LIST_MAX) { free(utf8); status = MV_STORAGE_LIMIT; goto list_fail; }
                    MvStorageEntry *grown = realloc(result, (used + 1) * sizeof(*result));
                    if (!grown) { free(utf8); status = MV_STORAGE_OUT_OF_MEMORY; goto list_fail; }
                    result = grown; result[used].name = utf8;
                    result[used].kind = (entry->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? MV_STORAGE_KIND_DIRECTORY : MV_STORAGE_KIND_FILE;
                    used++;
                } else free(utf8);
            }
        next_entry:
            if (!entry->NextEntryOffset) break;
            entry = (FILE_ID_BOTH_DIR_INFO *)((BYTE *)entry + entry->NextEntryOffset);
        }
    }
    if (path) CloseHandle(directory);
    if (used > 1) qsort(result, used, sizeof(*result), mv_storage_compare_entries);
    *entries = result; *count = used; return MV_STORAGE_OK;
list_fail:
    if (path) CloseHandle(directory);
    mv_storage_list_free(result, used); return status;
}
