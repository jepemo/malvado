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
#include "malvado/palette.h"
#include <stdlib.h>
#include <stdint.h>

struct MvPalette {
    size_t size;
    uint32_t refs;
    MvColor colors[256];
};

MvResult
mv_palette_create(const MvColor *colors, size_t count, MvPalette **out)
{
    if (!colors || !out || count < 1 || count > 256) return MV_INVALID_ARGUMENT;
    MvPalette *palette = malloc(sizeof(*palette));
    if (!palette) return MV_OUT_OF_MEMORY;
    palette->size = count;
    palette->refs = 1;
    for (size_t i = 0; i < count; ++i) palette->colors[i] = colors[i];
    *out = palette;
    return MV_OK;
}

MvResult
mv_palette_retain(MvPalette *palette)
{
    if (!palette) return MV_INVALID_ARGUMENT;
    if (palette->refs == UINT32_MAX) return MV_OVERFLOW;
    ++palette->refs;
    return MV_OK;
}

MvResult
mv_palette_release(MvPalette *palette)
{
    if (!palette) return MV_INVALID_ARGUMENT;
    if (--palette->refs == 0) free(palette);
    return MV_OK;
}

MvResult
mv_palette_size(const MvPalette *palette, size_t *out)
{
    if (!palette || !out) return MV_INVALID_ARGUMENT;
    *out = palette->size;
    return MV_OK;
}

MvResult
mv_palette_get(const MvPalette *palette, size_t index, MvColor *out)
{
    if (!palette || !out) return MV_INVALID_ARGUMENT;
    if (index >= palette->size) return MV_NOT_FOUND;
    *out = palette->colors[index];
    return MV_OK;
}

MvResult
mv_palette_set(MvPalette *palette, size_t index, MvColor color)
{
    if (!palette) return MV_INVALID_ARGUMENT;
    if (index >= palette->size) return MV_NOT_FOUND;
    palette->colors[index] = color;
    return MV_OK;
}

MvResult
mv_palette_copy(const MvPalette *palette, MvColor *out, size_t capacity)
{
    if (!palette || !out) return MV_INVALID_ARGUMENT;
    if (capacity < palette->size) return MV_BUFFER_TOO_SMALL;
    for (size_t i = 0; i < palette->size; ++i) out[i] = palette->colors[i];
    return MV_OK;
}

MvResult
mv_palette_clone(const MvPalette *palette, MvPalette **out)
{
    if (!palette || !out) return MV_INVALID_ARGUMENT;
    return mv_palette_create(palette->colors, palette->size, out);
}

MvResult
mv_palette_find(const MvPalette *palette, MvColor color, size_t *out)
{
    if (!palette || !out) return MV_INVALID_ARGUMENT;
    size_t best_index = 0;
    uint32_t best_distance = UINT32_MAX;
    for (size_t i = 0; i < palette->size; ++i) {
        int red = (int)color.r - palette->colors[i].r;
        int green = (int)color.g - palette->colors[i].g;
        int blue = (int)color.b - palette->colors[i].b;
        uint32_t distance = (uint32_t)(red * red + green * green + blue * blue);
        if (distance < best_distance) {
            best_distance = distance;
            best_index = i;
        }
    }
    *out = best_index;
    return MV_OK;
}

MvResult
mv_palette_rotate(MvPalette *palette, size_t first, size_t last, int64_t steps)
{
    if (!palette || first > last || last >= palette->size) return MV_INVALID_ARGUMENT;
    size_t count = last - first + 1;
    if (count < 2) return MV_OK;
    int64_t modulus = (int64_t)count;
    int64_t shift = steps % modulus;
    if (shift < 0) shift += modulus;
    if (shift == 0) return MV_OK;
    MvColor temporary[256];
    for (size_t i = 0; i < count; ++i) {
        temporary[(i + (size_t)shift) % count] = palette->colors[first + i];
    }
    for (size_t i = 0; i < count; ++i) palette->colors[first + i] = temporary[i];
    return MV_OK;
}
