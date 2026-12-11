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
#include "malvado/malvado.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define getcwd _getcwd
#define mkdir(path, mode) _mkdir(path)
#define rmdir _rmdir
#define unlink _unlink
#else
#include <unistd.h>
#include <sys/stat.h>
#endif

static char unchanged[] = "unchanged";

int
main(int argc, char **argv)
{
    assert(argc == 2);
    char previous[4096];
    assert(getcwd(previous, sizeof(previous)));
    assert(chdir(argv[1]) == 0);
    (void)unlink("asset-read-config/payload.bin");
    (void)unlink("asset-read-config/empty.bin");
    (void)unlink("asset-read-config/oversized.bin");
    (void)rmdir("asset-read-config");
    assert(mkdir("asset-read-config", 0700) == 0);
    FILE *file = fopen("asset-read-config/payload.bin", "wb");
    assert(file);
    const unsigned char expected[] = {'a', 0, 'b', 0xff};
    assert(fwrite(expected, 1, sizeof(expected), file) == sizeof(expected));
    assert(fclose(file) == 0);
    file = fopen("asset-read-config/empty.bin", "wb");
    assert(file && fclose(file) == 0);
    file = fopen("asset-read-config/oversized.bin", "wb");
    assert(file && fseek(file, 64L * 1024 * 1024, SEEK_SET) == 0);
    assert(fputc(0, file) == 0 && fclose(file) == 0);

    MvContext *ctx = mv_context_create_with_game_dir(60.0, 5, ".");
    assert(ctx);
    assert(chdir(previous) == 0);
    assert(mv_set_assets_dir(ctx, "asset-read-config") == MV_OK);

    char *bytes = NULL;
    size_t length = 0;
    assert(mv_asset_read(ctx, "payload.bin", &bytes, &length) == MV_OK);
    assert(length == sizeof(expected) && memcmp(bytes, expected, length) == 0);
    mv_context_destroy(ctx);
    assert(memcmp(bytes, expected, length) == 0);
    mv_asset_bytes_free(bytes);

    ctx = mv_context_create_with_game_dir(60.0, 5, argv[1]);
    assert(ctx);
    assert(mv_set_assets_dir(ctx, "asset-read-config") == MV_OK);
    assert(mv_asset_read(ctx, "empty.bin", &bytes, &length) == MV_OK);
    assert(bytes && length == 0);
    mv_asset_bytes_free(bytes);
    bytes = unchanged;
    length = 123;
    assert(mv_asset_read(ctx, "oversized.bin", &bytes, &length) == MV_OVERFLOW);
    assert(bytes == unchanged && length == 123);
    assert(mv_asset_read(ctx, "missing.bin", &bytes, &length) == MV_NOT_FOUND);
    assert(bytes == unchanged && length == 123);
    assert(mv_asset_read(ctx, ".", &bytes, &length) == MV_IO_ERROR);
    assert(bytes == unchanged && length == 123);
    assert(mv_asset_read(ctx, "", &bytes, &length) == MV_INVALID_ARGUMENT);
    assert(bytes == unchanged && length == 123);
    assert(mv_asset_read(NULL, "x", &bytes, &length) == MV_INVALID_ARGUMENT);
    assert(mv_asset_read(ctx, "x", NULL, &length) == MV_INVALID_ARGUMENT);
    mv_context_destroy(ctx);
    assert(chdir(argv[1]) == 0);
    assert(unlink("asset-read-config/payload.bin") == 0);
    assert(unlink("asset-read-config/empty.bin") == 0);
    assert(unlink("asset-read-config/oversized.bin") == 0);
    assert(rmdir("asset-read-config") == 0);
    return 0;
}
