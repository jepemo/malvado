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
#endif
