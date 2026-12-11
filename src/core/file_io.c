/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "file_io.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <windows.h>
#include <io.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static int
missing_error(int error)
{
#ifdef _WIN32
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
#else
    return error == ENOENT || error == ENOTDIR;
#endif
}

static FILE *
open_regular(const char *path, MvFileReadResult *failure)
{
#ifdef _WIN32
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (count <= 0) { *failure = MV_FILE_READ_OPEN_ERROR; return NULL; }
    wchar_t *wide = malloc((size_t)count * sizeof(*wide));
    if (!wide) { *failure = MV_FILE_READ_OUT_OF_MEMORY; return NULL; }
    FILE *file = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, count) == count) {
        HANDLE handle = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle != INVALID_HANDLE_VALUE) {
            BY_HANDLE_FILE_INFORMATION info;
            if (GetFileInformationByHandle(handle, &info) &&
                !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                GetFileType(handle) == FILE_TYPE_DISK) {
                int fd = _open_osfhandle((intptr_t)handle, _O_RDONLY | _O_BINARY);
                if (fd >= 0) file = _fdopen(fd, "rb");
                if (!file && fd >= 0) _close(fd);
                if (fd < 0) CloseHandle(handle);
            } else CloseHandle(handle);
        } else if (missing_error((int)GetLastError())) *failure = MV_FILE_READ_NOT_FOUND;
    }
    free(wide);
    return file;
#else
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        if (missing_error(errno)) *failure = MV_FILE_READ_NOT_FOUND;
        return NULL;
    }
    struct stat status;
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode)) { close(fd); return NULL; }
    int flags = fcntl(fd, F_GETFL);
    if (flags >= 0) (void)fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    FILE *file = fdopen(fd, "rb");
    if (!file) close(fd);
    return file;
#endif
}

MvFileReadResult
mv_read_file_bytes(const char *path, size_t maximum, char **bytes, size_t *length)
{
    if (!path || !*path || !bytes || !length) return MV_FILE_READ_OPEN_ERROR;
    MvFileReadResult failure = MV_FILE_READ_OPEN_ERROR;
    FILE *file = open_regular(path, &failure);
    if (!file) return failure;
#ifdef _WIN32
    LARGE_INTEGER size_on_disk;
    if (!GetFileSizeEx((HANDLE)_get_osfhandle(_fileno(file)), &size_on_disk)) {
        fclose(file);
        return MV_FILE_READ_SIZE_ERROR;
    }
    int64_t end = size_on_disk.QuadPart;
#else
    struct stat status;
    if (fstat(fileno(file), &status) != 0) { fclose(file); return MV_FILE_READ_SIZE_ERROR; }
    off_t end = status.st_size;
#endif
    if (end >= 0 && (uint64_t)end > maximum) { fclose(file); return MV_FILE_READ_TOO_LARGE; }
    if (end < 0) {
        fclose(file);
        return MV_FILE_READ_SIZE_ERROR;
    }
    size_t size = (size_t)end;
    char *data = malloc(size + 1);
    if (!data) { fclose(file); return MV_FILE_READ_OUT_OF_MEMORY; }
    size_t count = fread(data, 1, size, file);
    int extra = fgetc(file), failed = ferror(file), closed = fclose(file);
    if (count != size || extra != EOF || failed || closed != 0) { free(data); return MV_FILE_READ_DATA_ERROR; }
    data[size] = '\0';
    *bytes = data;
    *length = size;
    return MV_FILE_READ_OK;
}
