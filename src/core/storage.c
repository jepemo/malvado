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
#if defined(__ANDROID__)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "malvado/storage.h"
#include "storage_internal.h"
#include "entropy.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef strdup
char *storage_test_strdup(const char *text);
#endif
#if defined(__APPLE__)
#include <pwd.h>
#endif

#define STORAGE_PATH_MAX 1024u
#define STORAGE_FILE_MAX (64u * 1024u * 1024u)

struct MvStorage {
    char *directory;
    int root_fd;
    size_t trusted_base_length;
};

static MvStorageStatus
errno_status(int e)
{
    if (e == ENOENT) return MV_STORAGE_MISSING;
    if (e == EACCES || e == EPERM || e == EROFS) return MV_STORAGE_PERMISSION;
    if (e == ENOTDIR || e == EISDIR || e == ELOOP) return MV_STORAGE_WRONG_KIND;
    if (e == ENOMEM) return MV_STORAGE_OUT_OF_MEMORY;
    if (e == ENAMETOOLONG || e == EFBIG) return MV_STORAGE_LIMIT;
    if (e == ENOSYS || e == ENOTSUP) return MV_STORAGE_UNSUPPORTED;
    return MV_STORAGE_IO;
}

static MvStorageStatus
make_directory_at(int parent, const char *name)
{
    if (!mkdirat(parent, name, 0700))
        return fsync(parent) ? MV_STORAGE_POST_COMMIT : MV_STORAGE_OK;
    if (errno == EEXIST) return MV_STORAGE_OK;
    return errno_status(errno);
}

static MvStorageStatus
open_root_component(int parent, const char *name, int create, int intermediate, int *out)
{
    int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
#ifdef __ANDROID__
    /* Android can grant search permission on an ancestor without read access. */
    if (intermediate) flags |= O_PATH;
#else
    (void)intermediate;
#endif
    int next = openat(parent, name, flags);
    if (next < 0 && errno == ENOENT && create) {
        /* Use a readable descriptor so creation can sync the parent directory. */
        int writable_parent = openat(parent, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (writable_parent < 0) return errno_status(errno);
        MvStorageStatus status = make_directory_at(writable_parent, name);
        close(writable_parent);
        if (status != MV_STORAGE_OK) return status;
        next = openat(parent, name, flags);
    }
    if (next < 0) return errno_status(errno);
    *out = next;
    return MV_STORAGE_OK;
}

static MvStorageStatus
ensure_root(MvStorage *storage, int create)
{
    if (storage->root_fd >= 0) return MV_STORAGE_OK;
    /* Android grants access to the private base without granting directory
     * reads on all of its ancestors. Open that trusted base directly, then
     * walk only the components that belong to the service. */
    if (storage->directory[0] != '/') return MV_STORAGE_INVALID_PATH;
    size_t prefix = storage->trusted_base_length;
    char *base = prefix ? strndup(storage->directory, prefix) : NULL;
    if (prefix && !base) return MV_STORAGE_OUT_OF_MEMORY;
    int fd = open(base ? base : "/", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    int error = errno;
    free(base);
    if (fd < 0) return errno_status(error);
    char *copy = strdup(storage->directory + prefix + 1);
    if (!copy) { close(fd); return MV_STORAGE_OUT_OF_MEMORY; }
    char *part = copy;
    while (*part) {
        char *slash = strchr(part, '/');
        char *rest = part + strlen(part);
        if (slash) {
            *slash = '\0';
            rest = slash + 1;
            while (*rest == '/') ++rest;
        }
        if (*part) {
            int next;
            MvStorageStatus status = open_root_component(fd, part, create, *rest != '\0', &next);
            close(fd);
            if (status != MV_STORAGE_OK) {
                free(copy);
                return status;
            }
            fd = next;
        }
        part = rest;
    }
    free(copy);
    storage->root_fd = fd;
    return MV_STORAGE_OK;
}

static MvStorageStatus
walk_parent(MvStorage *storage, const char *path, int create, int *parent, char **leaf)
{
    MvStorageStatus status = mv_storage_validate_path(path);
    if (status != MV_STORAGE_OK) return status;
    status = ensure_root(storage, create);
    if (status != MV_STORAGE_OK) return status;
    char *copy = strdup(path);
    if (!copy) return MV_STORAGE_OUT_OF_MEMORY;
    int fd = fcntl(storage->root_fd, F_DUPFD_CLOEXEC, 0);
    if (fd < 0) { free(copy); return errno_status(errno); }
    char *part = copy;
    for (char *slash; (slash = strchr(part, '/')) != NULL;) {
        *slash = 0;
        if (create) {
            status = make_directory_at(fd, part);
            if (status != MV_STORAGE_OK) goto fail;
        }
        int next = openat(fd, part, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (next < 0) { status = errno_status(errno); goto fail; }
        close(fd);
        fd = next;
        part = slash + 1;
    }
    *leaf = strdup(part);
    if (!*leaf) { status = MV_STORAGE_OUT_OF_MEMORY; goto fail; }
    *parent = fd;
    free(copy);
    return MV_STORAGE_OK;
fail:
    close(fd);
    free(copy);
    return status;
}

static int
absolute_root(const char *path)
{
    if (!path || path[0] != '/' || !path[1] || !mv_storage_utf8_valid((const unsigned char *)path)) return 0;
    for (const char *p = path + 1; *p;) {
        size_t len = strcspn(p, "/");
        if ((len == 1 && p[0] == '.') || (len == 2 && p[0] == '.' && p[1] == '.')) return 0;
        p += len;
        if (*p) ++p;
    }
    return 1;
}

static char *
make_directory(const MvStorageConfig *config, MvStorageStatus *status)
{
    const char *base = config->directory;
    char fallback[PATH_MAX];
    if (base) {
        if (strlen(base) > STORAGE_PATH_MAX) { *status = MV_STORAGE_LIMIT; return NULL; }
        if (!absolute_root(base)) { *status = MV_STORAGE_INVALID_PATH; return NULL; }
    } else {
#if defined(__ANDROID__)
        if (!config->android_internal_base || config->android_internal_base[0] != '/') { *status = MV_STORAGE_UNCONFIGURED; return NULL; }
        if (snprintf(fallback, sizeof(fallback), "%s/malvado-storage/%s", config->android_internal_base, config->app_id) >= (int)sizeof(fallback)) { *status = MV_STORAGE_LIMIT; return NULL; }
        base = fallback;
#elif defined(__APPLE__)
        struct passwd pwd, *result = NULL;
        char buffer[16384];
        if (getpwuid_r(getuid(), &pwd, buffer, sizeof(buffer), &result) || !result || !result->pw_dir) { *status = MV_STORAGE_UNCONFIGURED; return NULL; }
        if (snprintf(fallback, sizeof(fallback), "%s/Library/Application Support/%s", result->pw_dir, config->app_id) >= (int)sizeof(fallback)) { *status = MV_STORAGE_LIMIT; return NULL; }
        base = fallback;
#else
        const char *xdg = getenv("XDG_DATA_HOME");
        if (absolute_root(xdg) || (xdg && !strcmp(xdg, "/"))) {
            if (snprintf(fallback, sizeof(fallback), "%s/%s", xdg, config->app_id) >= (int)sizeof(fallback)) { *status = MV_STORAGE_LIMIT; return NULL; }
        } else {
            const char *home = getenv("HOME");
            if (!home || home[0] != '/') { *status = MV_STORAGE_UNCONFIGURED; return NULL; }
            if (snprintf(fallback, sizeof(fallback), "%s/.local/share/%s", home, config->app_id) >= (int)sizeof(fallback)) { *status = MV_STORAGE_LIMIT; return NULL; }
        }
        base = fallback;
#endif
    }
    if (strlen(base) > STORAGE_PATH_MAX) { *status = MV_STORAGE_LIMIT; return NULL; }
    if (!absolute_root(base)) { *status = MV_STORAGE_INVALID_PATH; return NULL; }
    char *result = strdup(base);
    if (!result) { *status = MV_STORAGE_OUT_OF_MEMORY; return NULL; }
    *status = MV_STORAGE_OK;
    return result;
}

MvStorageStatus
mv_storage_create(const MvStorageConfig *config, MvStorage **out)
{
    if (!config || !out) return MV_STORAGE_INVALID_ARGUMENT;
    MvStorageStatus status = mv_storage_validate_app_id(config->app_id);
    if (status != MV_STORAGE_OK) return status;
    char *directory = make_directory(config, &status);
    if (!directory) return status;
    MvStorage *storage = calloc(1, sizeof(*storage));
    if (!storage) { free(directory); return MV_STORAGE_OUT_OF_MEMORY; }
    storage->directory = directory;
    storage->root_fd = -1;
#ifdef __ANDROID__
    if (!config->directory) storage->trusted_base_length = strlen(config->android_internal_base);
#endif
    *out = storage;
    return MV_STORAGE_OK;
}

void
mv_storage_destroy(MvStorage *storage)
{
    if (!storage) return;
    if (storage->root_fd >= 0) close(storage->root_fd);
    free(storage->directory);
    free(storage);
}

MvStorageStatus
mv_storage_dir(MvStorage *storage, char **out)
{
    if (!storage || !out) return MV_STORAGE_INVALID_ARGUMENT;
    char *copy = strdup(storage->directory);
    if (!copy) return MV_STORAGE_OUT_OF_MEMORY;
    *out = copy;
    return MV_STORAGE_OK;
}

MvStorageStatus
malvado_storage_read_bounded(MvStorage *storage, const char *path,
    size_t max_bytes, uint8_t **bytes, size_t *length)
{
    if (!storage || !bytes || !length) return MV_STORAGE_INVALID_ARGUMENT;
    if (max_bytes > STORAGE_FILE_MAX) max_bytes = STORAGE_FILE_MAX;
    int parent; char *leaf;
    MvStorageStatus status = walk_parent(storage, path, 0, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    struct stat st;
    if (fstatat(parent, leaf, &st, AT_SYMLINK_NOFOLLOW)) {
        status = errno_status(errno); free(leaf); close(parent); return status;
    }
    /* A replacement can unlink the old file while fstatat is looking it up. */
    if (!S_ISREG(st.st_mode) || st.st_nlink > 1) { free(leaf); close(parent); return MV_STORAGE_WRONG_KIND; }
    int fd = openat(parent, leaf, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) { status = errno_status(errno); free(leaf); close(parent); return status; }
    free(leaf); close(parent);
    if (fstat(fd, &st)) { int e = errno; close(fd); return errno_status(e); }
    /* A concurrent atomic replacement can unlink this open file. Its bytes
     * remain readable through the descriptor until we close it. */
    if (!S_ISREG(st.st_mode) || st.st_nlink > 1) { close(fd); return MV_STORAGE_WRONG_KIND; }
    if (st.st_size < 0 || (uintmax_t)st.st_size > max_bytes) {
        close(fd);
        return MV_STORAGE_LIMIT;
    }
    size_t cap = (size_t)st.st_size;
    uint8_t *data = malloc(cap ? cap : 1);
    if (!data) { close(fd); return MV_STORAGE_OUT_OF_MEMORY; }
    size_t used = 0;
    for (;;) {
        if (used == cap) {
            if (cap == max_bytes) {
                uint8_t extra;
                ssize_t n = read(fd, &extra, 1);
                if (n == 0) break;
                if (n < 0 && errno == EINTR) continue;
                status = n > 0 ? MV_STORAGE_LIMIT : errno_status(errno);
                free(data);
                close(fd);
                return status;
            }
            size_t next = cap ? cap * 2 : 4096;
            if (next > max_bytes) next = max_bytes;
            uint8_t *grown = realloc(data, next);
            if (!grown) { free(data); close(fd); return MV_STORAGE_OUT_OF_MEMORY; }
            data = grown; cap = next;
        }
        ssize_t n = read(fd, data + used, cap - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { status = errno_status(errno); free(data); close(fd); return status; }
        if (!n) break;
        used += (size_t)n;
    }
    if (close(fd)) { free(data); return errno_status(errno); }
    *bytes = data; *length = used;
    return MV_STORAGE_OK;
}

MvStorageStatus
mv_storage_read(MvStorage *storage, const char *path, uint8_t **bytes, size_t *length)
{
    return malvado_storage_read_bounded(storage, path, STORAGE_FILE_MAX, bytes, length);
}

/* Replace one file through a synced temporary file in the same folder. On
 * failure the old file stays and no temporary file remains. */
static MvStorageStatus
write_atomic_at(int parent, const char *leaf, const void *bytes, size_t length, mode_t mode)
{
    MvStorageStatus status;
    uint8_t random[12]; char temp[40];
    if (!malvado_random_bytes(random, sizeof(random))) return MV_STORAGE_IO;
    static const char hex[] = "0123456789abcdef";
    memcpy(temp, ".mvtmp-", 7);
    for (size_t i = 0; i < sizeof(random); i++) { temp[7 + i * 2] = hex[random[i] >> 4]; temp[8 + i * 2] = hex[random[i] & 15]; }
    temp[31] = 0;
    int fd = openat(parent, temp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, mode);
    if (fd < 0) return errno_status(errno);
    size_t offset = 0;
    while (offset < length) {
        ssize_t n = write(fd, (const uint8_t *)bytes + offset, length - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { status = n == 0 ? MV_STORAGE_IO : errno_status(errno); goto write_fail; }
        offset += (size_t)n;
    }
    if (fsync(fd)) { status = errno_status(errno); goto write_fail; }
    if (close(fd)) { status = errno_status(errno); goto temp_fail; }
    struct stat existing;
    if (!fstatat(parent, leaf, &existing, AT_SYMLINK_NOFOLLOW)) {
        if (!S_ISREG(existing.st_mode) || existing.st_nlink != 1) { status = MV_STORAGE_WRONG_KIND; goto temp_fail; }
    } else if (errno != ENOENT) { status = errno_status(errno); goto temp_fail; }
    if (renameat(parent, temp, parent, leaf)) { status = errno_status(errno); goto temp_fail; }
    return fsync(parent) ? MV_STORAGE_POST_COMMIT : MV_STORAGE_OK;
write_fail:
    close(fd);
temp_fail:
    unlinkat(parent, temp, 0);
    return status;
}

MvStorageStatus
mv_storage_write(MvStorage *storage, const char *path, const void *bytes, size_t length)
{
    if (!storage || (!bytes && length)) return MV_STORAGE_INVALID_ARGUMENT;
    if (length > STORAGE_FILE_MAX) return MV_STORAGE_LIMIT;
    int parent; char *leaf;
    MvStorageStatus status = walk_parent(storage, path, 1, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    status = write_atomic_at(parent, leaf, bytes, length, 0600);
    free(leaf); close(parent); return status;
}

MvStorageStatus
malvado_write_file_atomic(const char *path, const void *bytes, size_t length)
{
    if (!path || !*path || (!bytes && length)) return MV_STORAGE_INVALID_ARGUMENT;
    const char *slash = strrchr(path, '/');
    const char *leaf = slash ? slash + 1 : path;
    if (!*leaf) return MV_STORAGE_INVALID_PATH;
    char *folder = strdup(slash ? path : ".");
    if (!folder) return MV_STORAGE_OUT_OF_MEMORY;
    /* Keep the slash. It is the complete folder name for a file in the root. */
    if (slash) folder[leaf - path] = '\0';
    int parent = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    MvStorageStatus status = parent < 0 ? errno_status(errno) : MV_STORAGE_OK;
    free(folder);
    if (status != MV_STORAGE_OK) return status;
    status = write_atomic_at(parent, leaf, bytes, length, 0666);
    close(parent);
    return status;
}

MvStorageStatus
mv_storage_exists(MvStorage *storage, const char *path, int *out)
{
    if (!storage || !out) return MV_STORAGE_INVALID_ARGUMENT;
    int parent; char *leaf;
    MvStorageStatus status = walk_parent(storage, path, 0, &parent, &leaf);
    if (status == MV_STORAGE_MISSING) { *out = 0; return MV_STORAGE_OK; }
    if (status != MV_STORAGE_OK) return status;
    struct stat st;
    if (fstatat(parent, leaf, &st, AT_SYMLINK_NOFOLLOW)) {
        int e = errno; free(leaf); close(parent);
        if (e == ENOENT) { *out = 0; return MV_STORAGE_OK; }
        return errno_status(e);
    }
    if ((!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)) || (S_ISREG(st.st_mode) && st.st_nlink != 1)) status = MV_STORAGE_WRONG_KIND;
    else { *out = S_ISREG(st.st_mode) != 0; status = MV_STORAGE_OK; }
    free(leaf); close(parent); return status;
}

MvStorageStatus
mv_storage_delete(MvStorage *storage, const char *path)
{
    if (!storage) return MV_STORAGE_INVALID_ARGUMENT;
    int parent; char *leaf;
    MvStorageStatus status = walk_parent(storage, path, 0, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    struct stat st;
    if (fstatat(parent, leaf, &st, AT_SYMLINK_NOFOLLOW)) status = errno_status(errno);
    else if (!S_ISREG(st.st_mode) || st.st_nlink != 1) status = MV_STORAGE_WRONG_KIND;
    else if (unlinkat(parent, leaf, 0)) status = errno_status(errno);
    else if (fsync(parent)) status = MV_STORAGE_POST_COMMIT;
    else status = MV_STORAGE_OK;
    free(leaf); close(parent); return status;
}

MvStorageStatus
mv_storage_mkdir(MvStorage *storage, const char *path)
{
    if (!storage) return MV_STORAGE_INVALID_ARGUMENT;
    int parent; char *leaf;
    MvStorageStatus status = walk_parent(storage, path, 1, &parent, &leaf);
    if (status != MV_STORAGE_OK) return status;
    if (mkdirat(parent, leaf, 0700)) {
        if (errno == EEXIST) {
            struct stat st;
            if (fstatat(parent, leaf, &st, AT_SYMLINK_NOFOLLOW)) status = errno_status(errno);
            else status = S_ISDIR(st.st_mode) ? MV_STORAGE_OK : MV_STORAGE_WRONG_KIND;
        } else status = errno_status(errno);
    }
    else if (fsync(parent)) status = MV_STORAGE_POST_COMMIT;
    else status = MV_STORAGE_OK;
    free(leaf); close(parent); return status;
}

MvStorageStatus
mv_storage_list(MvStorage *storage, const char *path, MvStorageEntry **entries, size_t *count)
{
    if (!storage || !entries || !count) return MV_STORAGE_INVALID_ARGUMENT;
    int fd;
    if (!path) { MvStorageStatus s = ensure_root(storage, 0); if (s != MV_STORAGE_OK) return s; fd = openat(storage->root_fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC); }
    else {
        MvStorageStatus s = mv_storage_validate_path(path); if (s != MV_STORAGE_OK) return s;
        int parent; char *leaf; s = walk_parent(storage, path, 0, &parent, &leaf); if (s != MV_STORAGE_OK) return s;
        fd = openat(parent, leaf, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) s = errno_status(errno);
        free(leaf); close(parent);
        if (s != MV_STORAGE_OK) return s;
    }
    if (fd < 0) return errno_status(errno);
    DIR *dir = fdopendir(fd); if (!dir) { int e = errno; close(fd); return errno_status(e); }
    MvStorageEntry *items = NULL; size_t used = 0; struct dirent *entry; MvStorageStatus status = MV_STORAGE_OK;
    size_t scanned = 0;
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) {
            if (errno) { status = errno_status(errno); goto list_fail; }
            break;
        }
        if (++scanned > STORAGE_SCAN_MAX) { status = MV_STORAGE_LIMIT; goto list_fail; }
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") || !strncmp(entry->d_name, ".mvtmp-", 7)) continue;
        if (mv_storage_validate_path(entry->d_name) != MV_STORAGE_OK) continue;
        struct stat st;
        if (fstatat(dirfd(dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW)) {
            if (errno == ENOENT) continue;
            status = errno_status(errno); goto list_fail;
        }
        if ((!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)) || (S_ISREG(st.st_mode) && st.st_nlink != 1)) continue;
        if (used == STORAGE_LIST_MAX) { status = MV_STORAGE_LIMIT; goto list_fail; }
        MvStorageEntry *grown = realloc(items, (used + 1) * sizeof(*items));
        if (!grown) { status = MV_STORAGE_OUT_OF_MEMORY; goto list_fail; }
        items = grown; items[used].name = strdup(entry->d_name);
        if (!items[used].name) { status = MV_STORAGE_OUT_OF_MEMORY; goto list_fail; }
        items[used].kind = S_ISDIR(st.st_mode) ? MV_STORAGE_KIND_DIRECTORY : MV_STORAGE_KIND_FILE;
        used++;
    }
    if (closedir(dir)) { status = errno_status(errno); goto list_fail_no_dir; }
    if (used > 1) qsort(items, used, sizeof(*items), mv_storage_compare_entries);
    *entries = items; *count = used; return MV_STORAGE_OK;
list_fail:
    closedir(dir);
list_fail_no_dir:
    mv_storage_list_free(items, used); return status;
}
