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

#include <stdio.h>
#include "malvado/malvado.h"

int
main(void)
{
    MvContext *game = mv_context_create(60, 5);
    if (!game)
        return 1;

    MvGameInfo info;
    if (mv_game_info(game, &info) != MV_OK) {
        mv_context_destroy(game);
        return 1;
    }
    printf("game version: %s\n", info.version ? info.version : "(none)");
    puts("ready");
    mv_context_destroy(game);
    return 0;
}
