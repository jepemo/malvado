/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | (_| | |_| |
 * |_||_||_||_\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "file_io.h"
#include "malvado/malvado.h"
#include <stdlib.h>

enum { MV_ASSET_READ_MAXIMUM = 64 * 1024 * 1024 };

MvResult
mv_asset_read(const MvContext *ctx, const char *path, char **out, size_t *length)
{
    return malvado_asset_read_bounded(ctx, path, MV_ASSET_READ_MAXIMUM, out, length);
}

MvResult
malvado_asset_read_bounded(const MvContext *ctx, const char *path, size_t maximum,
                           char **out, size_t *length)
{
    if (!ctx || !path || !out || !length) return MV_INVALID_ARGUMENT;

    size_t path_size = 0;
    MvResult result = mv_resolve_asset_path(ctx, path, NULL, 0, &path_size);
    if (result != MV_OK) return result;
    char *resolved = malloc(path_size);
    if (!resolved) return MV_OUT_OF_MEMORY;
    result = mv_resolve_asset_path(ctx, path, resolved, path_size, NULL);
    if (result != MV_OK) { free(resolved); return result; }

    char *data = NULL;
    size_t data_length = 0;
    MvFileReadResult read_result = mv_read_file_bytes(resolved, maximum, &data, &data_length);
    free(resolved);
    switch (read_result) {
    case MV_FILE_READ_OK:
        *out = data;
        *length = data_length;
        return MV_OK;
    case MV_FILE_READ_OUT_OF_MEMORY: return MV_OUT_OF_MEMORY;
    case MV_FILE_READ_NOT_FOUND: return MV_NOT_FOUND;
    case MV_FILE_READ_TOO_LARGE: return MV_OVERFLOW;
    default: return MV_IO_ERROR;
    }
}

void
mv_asset_bytes_free(char *bytes)
{
    free(bytes);
}
