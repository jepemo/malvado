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
#ifndef MALVADO_PRESENTATION_INTERNAL_H
#define MALVADO_PRESENTATION_INTERNAL_H

#include "malvado/platform.h"
#include <math.h>
#include <stdint.h>

#define MV_GAME_RESOLUTION_MAX_AXIS 4096
#define MV_GAME_RESOLUTION_MAX_PIXELS UINT64_C(4194304)

typedef struct {
    int x, y, width, height;
} MvPresentationRect;

static inline int
mv_window_to_game_coordinates(double x, double y, int window_width, int window_height,
                              int drawable_width, int drawable_height,
                              const MvPresentationRect *rect, int game_width,
                              int game_height, double *game_x, double *game_y)
{
    if (!game_x || !game_y || !rect || !isfinite(x) || !isfinite(y) ||
        window_width <= 0 || window_height <= 0 || drawable_width <= 0 ||
        drawable_height <= 0 || rect->width <= 0 || rect->height <= 0 ||
        game_width <= 0 || game_height <= 0) return 0;
    double px = x * ((double)drawable_width / window_width);
    double py = y * ((double)drawable_height / window_height);
    if (!isfinite(px) || !isfinite(py) || px < rect->x || py < rect->y ||
        px >= (double)rect->x + rect->width ||
        py >= (double)rect->y + rect->height) return 0;
    double gx = (px - rect->x) * ((double)game_width / rect->width);
    double gy = (py - rect->y) * ((double)game_height / rect->height);
    if (!isfinite(gx) || !isfinite(gy) || gx < 0 || gy < 0 ||
        gx >= game_width || gy >= game_height) return 0;
    *game_x = gx;
    *game_y = gy;
    return 1;
}

static inline int
mv_game_resolution_valid(const MvGameResolution *game)
{
    return game && game->width > 0 && game->height > 0 &&
           game->width <= MV_GAME_RESOLUTION_MAX_AXIS &&
           game->height <= MV_GAME_RESOLUTION_MAX_AXIS &&
           (uint64_t)game->width * (uint64_t)game->height <= MV_GAME_RESOLUTION_MAX_PIXELS &&
           (game->scale_mode == MV_SCALE_INTEGER || game->scale_mode == MV_SCALE_FIT);
}

static inline int
mv_presentation_rect(const MvGameResolution *game, int width, int height,
                     MvPresentationRect *rect)
{
    if (!rect || width <= 0 || height <= 0) return 0;
    if (!game) {
        *rect = (MvPresentationRect){0, 0, width, height};
        return 1;
    }
    if (!mv_game_resolution_valid(game)) return 0;
    int64_t scale_x = width / game->width;
    int64_t scale_y = height / game->height;
    int64_t scale = scale_x < scale_y ? scale_x : scale_y;
    int64_t out_width, out_height;
    if (game->scale_mode == MV_SCALE_INTEGER && scale > 0) {
        out_width = (int64_t)game->width * scale;
        out_height = (int64_t)game->height * scale;
    } else if ((int64_t)width * game->height <= (int64_t)height * game->width) {
        out_width = width;
        out_height = (int64_t)game->height * width / game->width;
        if (out_height < 1) out_height = 1;
    } else {
        out_height = height;
        out_width = (int64_t)game->width * height / game->height;
        if (out_width < 1) out_width = 1;
    }
    rect->width = (int)out_width;
    rect->height = (int)out_height;
    rect->x = (width - rect->width) / 2;
    rect->y = (height - rect->height) / 2;
    return 1;
}

#endif
