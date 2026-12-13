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
#include "presentation_internal.h"
#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>

int main(void)
{
    MvGameResolution game = {320, 200, MV_SCALE_INTEGER};
    MvPresentationRect rect;
    assert(mv_game_resolution_valid(&game));
    assert(mv_presentation_rect(&game, 1280, 720, &rect));
    assert(rect.x == 160 && rect.y == 60 && rect.width == 960 && rect.height == 600);
    game.scale_mode = MV_SCALE_FIT;
    assert(mv_presentation_rect(&game, 1280, 720, &rect));
    assert(rect.x == 64 && rect.y == 0 && rect.width == 1152 && rect.height == 720);
    assert(mv_presentation_rect(&game, 1, 2000, &rect));
    assert(rect.x == 0 && rect.width == 1 && rect.height == 1);
    game.width = 4097;
    assert(!mv_game_resolution_valid(&game));
    game = (MvGameResolution){4096, 1025, MV_SCALE_FIT};
    assert(!mv_game_resolution_valid(&game));
    game = (MvGameResolution){320, 200, (MvScaleMode)2};
    assert(!mv_game_resolution_valid(&game));
    game = (MvGameResolution){320, 200, MV_SCALE_INTEGER};
    assert(mv_presentation_rect(&game, 100, 100, &rect));
    assert(rect.x == 0 && rect.y == 19 && rect.width == 100 && rect.height == 62);
    game = (MvGameResolution){640, 480, MV_SCALE_INTEGER};
    assert(mv_presentation_rect(&game, 320, 240, &rect));
    assert(rect.x == 0 && rect.y == 0 && rect.width == 320 && rect.height == 240);
    game = (MvGameResolution){4096, 1, MV_SCALE_INTEGER};
    assert(mv_presentation_rect(&game, 1, 2000, &rect));
    assert(rect.x == 0 && rect.y == 999 && rect.width == 1 && rect.height == 1);
    assert(mv_presentation_rect(NULL, 800, 600, &rect));
    assert(rect.x == 0 && rect.y == 0 && rect.width == 800 && rect.height == 600);
    assert(!mv_presentation_rect(&game, 0, 600, &rect));
    game = (MvGameResolution){4096, 1024, MV_SCALE_INTEGER};
    assert(mv_presentation_rect(&game, INT_MAX, INT_MAX, &rect));
    assert(rect.x >= 0 && rect.y >= 0 &&
           (int64_t)rect.x + rect.width <= INT_MAX &&
           (int64_t)rect.y + rect.height <= INT_MAX);

    MvGameResolution mapping_game = {100, 50, MV_SCALE_FIT};
    MvPresentationRect mapping_rect;
    assert(mv_presentation_rect(&mapping_game, 300, 200, &mapping_rect));
    assert(mapping_rect.x == 0 && mapping_rect.y == 25 &&
           mapping_rect.width == 300 && mapping_rect.height == 150);
    double gx = -1, gy = -1;
    assert(mv_window_to_game_coordinates(25, 12.5, 100, 50, 300, 200,
                                         &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == 25 && fabs(gy - (25.0 / 3.0)) < 1e-12);
    gx = gy = -1;
    assert(!mv_window_to_game_coordinates(50, 0, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == -1 && gy == -1);
    assert(mv_window_to_game_coordinates(0, 6.25, 100, 50, 300, 200,
                                         &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == 0 && gy == 0);
    gx = gy = -1;
    assert(!mv_window_to_game_coordinates(0, 6.249999, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == -1 && gy == -1);
    assert(!mv_window_to_game_coordinates(-0.25, 10, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == -1 && gy == -1);
    assert(!mv_window_to_game_coordinates(0, 43.75, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(gx == -1 && gy == -1);
    assert(!mv_window_to_game_coordinates(NAN, 1, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(!mv_window_to_game_coordinates(1, INFINITY, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    assert(!mv_window_to_game_coordinates(DBL_MAX, 1, 100, 50, 300, 200,
                                          &mapping_rect, 100, 50, &gx, &gy));
    return 0;
}
