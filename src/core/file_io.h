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
#ifndef MALVADO_CORE_FILE_IO_H
#define MALVADO_CORE_FILE_IO_H

#include <stddef.h>
#include "malvado/malvado.h"

typedef enum {
    MV_FILE_READ_OK,
    MV_FILE_READ_SIZE_ERROR,
    MV_FILE_READ_OUT_OF_MEMORY,
    MV_FILE_READ_DATA_ERROR,
    MV_FILE_READ_NOT_FOUND,
    MV_FILE_READ_OPEN_ERROR,
    MV_FILE_READ_TOO_LARGE
} MvFileReadResult;

/* Read a regular file into an owned, NUL-terminated buffer. Outputs are unchanged on failure. */
MvFileReadResult mv_read_file_bytes(const char *path, size_t maximum, char **bytes, size_t *length);

/* Use the public asset path and ownership rules with a caller-specific byte limit. */
MvResult malvado_asset_read_bounded(const MvContext *ctx, const char *path, size_t maximum,
                                   char **out, size_t *length);

#endif
