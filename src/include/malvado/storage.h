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
#ifndef MALVADO_STORAGE_H
#define MALVADO_STORAGE_H

#include <stddef.h>
#include <stdint.h>
#include "malvado/malvado.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MvStorage MvStorage;

typedef enum MvStorageKind {
    MV_STORAGE_KIND_FILE = 1,
    MV_STORAGE_KIND_DIRECTORY
} MvStorageKind;

typedef struct MvStorageEntry {
    char *name;
    MvStorageKind kind;
} MvStorageEntry;

typedef enum MvStorageStatus {
    MV_STORAGE_OK = 0,
    MV_STORAGE_INVALID_ARGUMENT,
    MV_STORAGE_MISSING,
    MV_STORAGE_INVALID_IDENTITY,
    MV_STORAGE_UNCONFIGURED,
    MV_STORAGE_INVALID_PATH,
    MV_STORAGE_WRONG_KIND,
    MV_STORAGE_UNSUPPORTED,
    MV_STORAGE_LIMIT,
    MV_STORAGE_OUT_OF_MEMORY,
    MV_STORAGE_PERMISSION,
    MV_STORAGE_IO,
    MV_STORAGE_POST_COMMIT
} MvStorageStatus;

typedef struct MvStorageConfig {
    /* Required 1–200 byte lowercase ASCII dot-separated identity. Each component
     * starts and ends with a letter or digit and allows interior '_' and '-'.
     * Windows device names are invalid. The service does not retain this pointer. */
    const char *app_id;
    /* Optional final absolute UTF-8 directory override. The service copies it. */
    const char *directory;
    /* Optional trusted Android NativeActivity internal absolute base. Ignored
     * on other platforms. Android places data in malvado-storage/<app_id>. */
    const char *android_internal_base;
} MvStorageConfig;

/* Validate an app identity independently of creating a service. */
MvStorageStatus mv_storage_validate_app_id(const char *app_id);
const char *mv_storage_status_message(MvStorageStatus status);

/* Unless a function documents otherwise, output parameters and allocated
 * outputs are unchanged on failure. Successful read/dir outputs are owned by
 * the caller and released with mv_storage_free; list outputs are released
 * with mv_storage_list_free. The service owns no caller-provided memory. */
/* Create an owned standalone service. app_id is always required. The output
 * is unchanged on failure. Root directory creation is lazy. */
MvStorageStatus mv_storage_create(const MvStorageConfig *config, MvStorage **out);
void mv_storage_destroy(MvStorage *storage);
/* Copy the resolved, absolute UTF-8 service directory into an owned string. */
MvStorageStatus mv_storage_dir(MvStorage *storage, char **out);

/* Paths are relative UTF-8 paths, use '/' separators, and contain only
 * non-empty components other than '.' and '..'. Windows device names and
 * trailing dots/spaces are rejected on every platform. Paths are limited to
 * 1024 bytes (255 per component). File contents are binary and limited to 64 MiB. Reads, writes,
 * and deletes reject files with multiple hard links. POSIX access is anchored
 * with directory descriptors and does not follow symbolic links. As with
 * ordinary descriptor-based filesystem APIs, external rename/mount changes
 * made concurrently by another process are outside the service's control.
 * Interrupted writes can leave hidden .mvtmp-* files. This version never
 * removes them automatically: recovery is offline-only after every process
 * using this directory has stopped. A recovery tool must bound its scan to
 * depth 64 and 4096 entries per directory, match only .mvtmp- plus 24 lowercase
 * hex digits, and verify regular-file kind, one hard link, owner, and platform
 * access control before removal (mode 0600 on POSIX). Never use age alone.
 * Calls on one service must be serialized by its owner. Independent services
 * may share a root; replacement does not implement a read/modify/write lock.
 * A NULL data pointer is valid only for a zero-length write. */
MvStorageStatus mv_storage_read(MvStorage *storage, const char *path,
                                uint8_t **bytes, size_t *length);
MvStorageStatus mv_storage_write(MvStorage *storage, const char *path,
                                 const void *bytes, size_t length);
/* Sets 1 for a regular file, 0 for a directory or missing path. */
MvStorageStatus mv_storage_exists(MvStorage *storage, const char *path, int *out);
MvStorageStatus mv_storage_delete(MvStorage *storage, const char *path);
/* Return immediate children with copied names and kinds in UTF-8 byte order.
 * NULL path lists the root. An empty path is invalid. If the directory is
 * absent, return MV_STORAGE_MISSING. Invalid, linked and unsupported entries
 * are skipped. Caller releases entries and names with mv_storage_list_free. */
MvStorageStatus mv_storage_list(MvStorage *storage, const char *path,
                                MvStorageEntry **entries, size_t *count);
MvStorageStatus mv_storage_mkdir(MvStorage *storage, const char *path);
void mv_storage_free(void *memory);
void mv_storage_list_free(MvStorageEntry *entries, size_t count);

/* Create a standard context with context-owned storage. A non-NULL config
 * selects its app_id and directory; NULL uses game_info.id only when portable.
 * An invalid explicit app_id fails before context/platform initialization.
 * Missing or legacy non-portable fallback identities leave storage unavailable
 * and report MV_STORAGE_UNCONFIGURED. Failure to resolve an implicit fallback
 * root also leaves the context running without storage; storage_status reports
 * the resolution error. Failure to create explicitly configured storage fails
 * context creation. */
MvContext *mv_context_create_with_storage(double ticks_per_second,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info,
    const MvStorageConfig *config, MvStorageStatus *storage_status);
/* Borrow context-owned storage until context destruction; NULL when unavailable. */
MvStorage *mv_context_storage(const MvContext *ctx);

#ifdef __cplusplus
}
#endif
#endif
