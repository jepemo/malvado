/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_PALETTE_H
#define MALVADO_PALETTE_H
#include "malvado/color.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct MvPalette MvPalette;
/* A palette copies 1..256 colors and starts with one owning reference. Calls
 * are context-free and owner-thread only. Retain adds one ref; release removes
 * one and destroys at zero. Clone is independent with one ref. Failure never
 * changes caller outputs or existing palette contents. */
MvResult mv_palette_create(const MvColor *colors, size_t count, MvPalette **out);
MvResult mv_palette_retain(MvPalette *palette);
MvResult mv_palette_release(MvPalette *palette);
MvResult mv_palette_size(const MvPalette *palette, size_t *out);
MvResult mv_palette_get(const MvPalette *palette, size_t index, MvColor *out);
MvResult mv_palette_set(MvPalette *palette, size_t index, MvColor color);
/* Copy all colors; insufficient capacity returns MV_BUFFER_TOO_SMALL without writes. */
MvResult mv_palette_copy(const MvPalette *palette, MvColor *out, size_t capacity);
MvResult mv_palette_clone(const MvPalette *palette, MvPalette **out);
/* Search squared RGB distance, ignoring alpha. First (lowest) matching index wins. */
MvResult mv_palette_find(const MvPalette *palette, MvColor color, size_t *out);
/* Rotate inclusive [first,last] by signed positions. Bounds must be valid; a
 * one-element range and zero rotation are no-ops. INT64_MIN is supported. */
MvResult mv_palette_rotate(MvPalette *palette, size_t first, size_t last, int64_t steps);
#ifdef __cplusplus
}
#endif
#endif
