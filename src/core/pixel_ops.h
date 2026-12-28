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
#ifndef MALVADO_PIXEL_OPS_H
#define MALVADO_PIXEL_OPS_H
#include <stddef.h>
#include <stdint.h>
#include "malvado/platform.h"

/* Pixel buffers are tightly packed rows of straight-alpha RGBA8. Callers check
 * each size and region first. The other functions assume valid values. */

/* Return the byte size of a buffer, or 0 if a side is outside 1..8192. */
size_t malvado_pixels_size(int width, int height);
/* A valid region is not empty and lies fully inside the buffer. */
int malvado_pixels_region_valid(int width, int height, MvImageRegion region);
void malvado_pixels_fill(uint8_t *pixels, int width, MvImageRegion region, MvColor color);
/* Copy a region from a buffer to packed bytes, or from packed bytes to a buffer. */
void malvado_pixels_read(const uint8_t *pixels, int width, MvImageRegion region, uint8_t *out);
void malvado_pixels_write(uint8_t *pixels, int width, MvImageRegion region, const uint8_t *in);
/* Convert packed 8-bit gray, gray and alpha, RGB, or RGBA pixels (1..4 channels). */
void malvado_pixels_expand(const uint8_t *in, int channels, size_t count, uint8_t *out);
/* Return 0 if a region at (x, y) is fully outside the destination. */
int malvado_pixels_blit_visible(int width, int height, MvImageRegion region, int x, int y);
/* Copy a source region to (x, y) and clip it to the destination. The source and
 * destination can be the same buffer. The result then uses the old source pixels. */
void malvado_pixels_blit(uint8_t *destination, int width, int height,
                         const uint8_t *source, int source_width, MvImageRegion region,
                         int x, int y, int replace);
#endif
