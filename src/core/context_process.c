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
#include "context_internal.h"
#include "game_path.h"
#include "malvado/process.h"
#include <stdlib.h>

MvContext *
mv_process_context_create_with_game_dir(double rate, unsigned max_steps,
                                        const char *directory)
{
    return malvado_context_create(rate, max_steps, directory, NULL, NULL);
}

MvContext *
mv_process_context_create_with_game_dir_and_info(double rate, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info)
{
    return malvado_context_create_with_game_info(rate, max_steps, directory,
        game_info, NULL, NULL);
}

MvContext *
mv_process_context_create_with_game_info(double rate, unsigned max_steps,
    const MvGameInfo *game_info)
{
    char *directory = malvado_path_launcher_directory();
    MvContext *ctx = mv_process_context_create_with_game_dir_and_info(rate,
        max_steps, directory, game_info);
    free(directory);
    return ctx;
}

MvContext *
mv_process_context_create(double rate, unsigned max_steps)
{
    char *directory = malvado_path_launcher_directory();
    MvGameInfo info;
    char *storage[3] = {NULL, NULL, NULL};
    MvContext *ctx = malvado_game_info_from_environment(&info, storage) ?
        mv_process_context_create_with_game_dir_and_info(rate, max_steps, directory, &info) : NULL;
    for (size_t i = 0; i < 3; ++i) free(storage[i]);
    free(directory);
    return ctx;
}
