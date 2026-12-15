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
#include "indexed_image.h"
#include <stdio.h>

MvResult
malvado_indexed_rgba_map(const uint8_t *rgba, size_t pixels, const MvColor *palette,
    size_t count, uint8_t *indices, uint8_t *mask, char *diagnostic, size_t capacity,
    size_t width)
{
    if (!rgba || !palette || !indices || !mask || !pixels || !width || count < 1 || count > 256)
        return MV_INVALID_ARGUMENT;
    for (size_t a = 0; a < count; ++a) for (size_t b = a + 1; b < count; ++b)
        if (palette[a].r == palette[b].r && palette[a].g == palette[b].g && palette[a].b == palette[b].b) {
            if (diagnostic && capacity) snprintf(diagnostic, capacity, "source palette has duplicate RGB entries %zu and %zu", a, b);
            return MV_INVALID_ARGUMENT;
        }
    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t *p = rgba + i * 4;
        size_t found = 0, x = i % width, y = i / width;
        if (p[3] != 0 && p[3] != 255) {
            if (diagnostic && capacity) snprintf(diagnostic, capacity, "partial alpha at pixel (%zu,%zu)", x, y);
            return MV_INVALID_ARGUMENT;
        }
        int transparent = p[3] == 0;
        for (size_t c = 0; !transparent && c < count; ++c)
            if (p[0] == palette[c].r && p[1] == palette[c].g && p[2] == palette[c].b) { found = c; break; }
        if (!transparent && (p[0] != palette[found].r || p[1] != palette[found].g || p[2] != palette[found].b)) {
            if (diagnostic && capacity) snprintf(diagnostic, capacity, "unmapped RGB at pixel (%zu,%zu)", x, y);
            return MV_INVALID_ARGUMENT;
        }
        indices[i] = (uint8_t)found;
        mask[i] = (uint8_t)!transparent;
    }
    return MV_OK;
}

void
malvado_indexed_rgba_expand(const uint8_t *indices, const uint8_t *mask, size_t pixels,
    const MvColor *palette, uint8_t *rgba)
{
    for (size_t i = 0; i < pixels; ++i) {
        MvColor color = palette[indices[i]];
        rgba[i*4] = color.r;
        rgba[i*4+1] = color.g;
        rgba[i*4+2] = color.b;
        rgba[i*4+3] = mask[i] ? color.a : 0;
    }
}
