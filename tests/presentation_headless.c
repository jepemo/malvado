/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include "malvado/platform.h"

int main(void)
{
    MvWindowOptions options = {320, 200, "headless", MV_WINDOW_MODE_WINDOWED};
    MvGameResolution game = {320, 200, MV_SCALE_FIT};
    assert(!mv_window_open_game(&options, &game));
    game.width = 4097;
    assert(!mv_window_open_game(&options, &game));
    game = (MvGameResolution){320, 200, (MvScaleMode)2};
    assert(!mv_window_open_game(&options, &game));
    int width = -1, height = -1;
    assert(!mv_game_size(&width, &height) && width == 0 && height == 0);
    double game_x = -1, game_y = -1;
    assert(!mv_window_to_game(1, 1, &game_x, &game_y));
    assert(game_x == -1 && game_y == -1);
    assert(!mv_mouse_game_position(&game_x, &game_y));
    assert(game_x == -1 && game_y == -1);
    return 0;
}
