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
#include "pixel_ops.h"
#include <string.h>

enum { PIXEL_SIDE_MAX = 8192 };

size_t
malvado_pixels_size(int width, int height)
{
    if (width < 1 || height < 1 || width > PIXEL_SIDE_MAX || height > PIXEL_SIDE_MAX) return 0;
    return (size_t)width * (size_t)height * 4;
}

int
malvado_pixels_region_valid(int width, int height, MvImageRegion region)
{
    return region.x >= 0 && region.y >= 0 && region.width > 0 && region.height > 0 &&
           region.x < width && region.y < height &&
           region.width <= width - region.x && region.height <= height - region.y;
}

static size_t
pixel_offset(int width, int x, int y)
{
    return ((size_t)y * (size_t)width + (size_t)x) * 4;
}

void
malvado_pixels_fill(uint8_t *pixels, int width, MvImageRegion region, MvColor color)
{
    const uint8_t rgba[4] = {color.r, color.g, color.b, color.a};
    for (int y = 0; y < region.height; ++y) {
        uint8_t *row = pixels + pixel_offset(width, region.x, region.y + y);
        for (int x = 0; x < region.width; ++x) memcpy(row + (size_t)x * 4, rgba, 4);
    }
}

void
malvado_pixels_read(const uint8_t *pixels, int width, MvImageRegion region, uint8_t *out)
{
    size_t bytes = (size_t)region.width * 4;
    for (int y = 0; y < region.height; ++y)
        memcpy(out + (size_t)y * bytes, pixels + pixel_offset(width, region.x, region.y + y), bytes);
}

void
malvado_pixels_write(uint8_t *pixels, int width, MvImageRegion region, const uint8_t *in)
{
    size_t bytes = (size_t)region.width * 4;
    for (int y = 0; y < region.height; ++y)
        memcpy(pixels + pixel_offset(width, region.x, region.y + y), in + (size_t)y * bytes, bytes);
}

void
malvado_pixels_expand(const uint8_t *in, int channels, size_t count, uint8_t *out)
{
    int color = channels >= 3;
    for (size_t i = 0; i < count; ++i, in += channels, out += 4) {
        out[0] = in[0];
        out[1] = in[color ? 1 : 0];
        out[2] = in[color ? 2 : 0];
        out[3] = channels == 2 || channels == 4 ? in[channels - 1] : 255;
    }
}

/* Straight-alpha source-over. Channels round to the nearest integer. */
static void
blend_pixel(uint8_t *destination, const uint8_t *source)
{
    uint32_t alpha = source[3];
    if (alpha == 0) return;
    if (alpha == 255) {
        memmove(destination, source, 4); /* Both can be the same pixel. */
        return;
    }
    /* Both weights are alpha values multiplied by 255. Their sum is at least 255. */
    uint32_t source_weight = alpha * 255;
    uint32_t destination_weight = destination[3] * (255 - alpha);
    uint32_t sum = source_weight + destination_weight;
    for (int i = 0; i < 3; ++i)
        destination[i] = (uint8_t)((source[i] * source_weight +
            destination[i] * destination_weight + sum / 2) / sum);
    destination[3] = (uint8_t)((sum + 127) / 255);
}

static void
blend_row(uint8_t *destination, const uint8_t *source, int count, int backward)
{
    for (int i = 0; i < count; ++i) {
        size_t offset = (size_t)(backward ? count - 1 - i : i) * 4;
        blend_pixel(destination + offset, source + offset);
    }
}

int
malvado_pixels_blit_visible(int width, int height, MvImageRegion region, int x, int y)
{
    return x < width && y < height &&
           (int64_t)x + region.width > 0 && (int64_t)y + region.height > 0;
}

void
malvado_pixels_blit(uint8_t *destination, int width, int height,
                    const uint8_t *source, int source_width, MvImageRegion region,
                    int x, int y, int replace)
{
    if (!malvado_pixels_blit_visible(width, height, region, x, y)) return;
    int64_t left = x < 0 ? 0 : x, top = y < 0 ? 0 : y;
    int64_t right = (int64_t)x + region.width, bottom = (int64_t)y + region.height;
    if (right > width) right = width;
    if (bottom > height) bottom = height;
    int columns = (int)(right - left), rows = (int)(bottom - top);
    int source_x = (int)(region.x + (left - x)), source_y = (int)(region.y + (top - y));
    /* For a self copy that moves pixels forward, go backward. Each source pixel
     * is then read before the copy changes it. */
    int backward = destination == source &&
        (top > source_y || (top == source_y && left > source_x));
    for (int i = 0; i < rows; ++i) {
        int row = backward ? rows - 1 - i : i;
        uint8_t *to = destination + pixel_offset(width, (int)left, (int)top + row);
        const uint8_t *from = source + pixel_offset(source_width, source_x, source_y + row);
        if (replace) memmove(to, from, (size_t)columns * 4);
        else blend_row(to, from, columns, backward);
    }
}
