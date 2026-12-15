/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_INDEXED_IMAGE_H
#define MALVADO_INDEXED_IMAGE_H
#include <stddef.h>
#include <stdint.h>
#include "malvado/palette.h"
MvResult malvado_indexed_rgba_map(const uint8_t *rgba, size_t pixel_count,
    const MvColor *palette, size_t palette_count, uint8_t *indices, uint8_t *mask,
    char *diagnostic, size_t diagnostic_capacity, size_t width);
void malvado_indexed_rgba_expand(const uint8_t *indices, const uint8_t *mask,
    size_t pixel_count, const MvColor *palette, uint8_t *rgba);
#endif
