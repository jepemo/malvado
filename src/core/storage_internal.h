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
#ifndef MALVADO_STORAGE_INTERNAL_H
#define MALVADO_STORAGE_INTERNAL_H
#include "malvado/storage.h"

#define STORAGE_LIST_MAX 4096u
#define STORAGE_SCAN_MAX 16384u

int mv_storage_compare_entries(const void *left, const void *right);
int mv_storage_utf8_valid(const unsigned char *text);
MvStorageStatus mv_storage_validate_path(const char *path);
/* Apply a lower byte limit without changing storage path or ownership rules. */
MvStorageStatus malvado_storage_read_bounded(MvStorage *storage, const char *path,
    size_t max_bytes, uint8_t **bytes, size_t *length);
/* Replace one file at a normal path. Storage path and size rules do not apply.
 * A relative path uses the current directory. The folder must exist. A target
 * that is a folder, a link, or a file with more than one hard link returns
 * MV_STORAGE_WRONG_KIND. MV_STORAGE_POST_COMMIT means the new file is in place
 * but the folder sync failed. Other failures keep the old file. */
MvStorageStatus malvado_write_file_atomic(const char *path, const void *bytes, size_t length);
#endif
