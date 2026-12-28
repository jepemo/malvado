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
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "pixel_ops.h"

enum { SIDE = 6, BYTES = SIDE * SIDE * 4 };

static void
sizes_and_regions(void)
{
    assert(malvado_pixels_size(1, 1) == 4);
    assert(malvado_pixels_size(8192, 8192) == (size_t)8192 * 8192 * 4);
    assert(!malvado_pixels_size(0, 1) && !malvado_pixels_size(1, 0));
    assert(!malvado_pixels_size(-1, 1) && !malvado_pixels_size(8193, 1));
    assert(!malvado_pixels_size(1, INT_MAX));
    assert(malvado_pixels_region_valid(4, 3, (MvImageRegion){0, 0, 4, 3}));
    assert(malvado_pixels_region_valid(4, 3, (MvImageRegion){3, 2, 1, 1}));
    const MvImageRegion invalid[] = {
        {-1, 0, 1, 1}, {0, -1, 1, 1}, {0, 0, 0, 1}, {0, 0, 1, 0}, {4, 0, 1, 1}, {0, 3, 1, 1},
        {1, 0, 4, 1}, {0, 1, 1, 3}, {1, 1, INT_MAX, 1}, {1, 1, 1, INT_MAX},
        {INT_MAX, INT_MAX, INT_MAX, INT_MAX}, {INT_MIN, 0, 1, 1}, {0, 0, INT_MIN, 1}
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
        assert(!malvado_pixels_region_valid(4, 3, invalid[i]));
}

static void
fill_and_copy(void)
{
    uint8_t pixels[4 * 3 * 4] = {0};
    malvado_pixels_fill(pixels, 4, (MvImageRegion){1, 1, 2, 2}, (MvColor){1, 2, 3, 4});
    for (int y = 0; y < 3; ++y) for (int x = 0; x < 4; ++x) {
        const uint8_t inside[] = {1, 2, 3, 4}, outside[] = {0, 0, 0, 0};
        int filled = x >= 1 && x < 3 && y >= 1;
        assert(!memcmp(pixels + (y * 4 + x) * 4, filled ? inside : outside, 4));
    }
    for (size_t i = 0; i < sizeof(pixels); ++i) pixels[i] = (uint8_t)i;
    uint8_t copy[16];
    malvado_pixels_read(pixels, 4, (MvImageRegion){2, 1, 2, 2}, copy);
    const uint8_t expected[] = {24, 25, 26, 27, 28, 29, 30, 31, 40, 41, 42, 43, 44, 45, 46, 47};
    assert(!memcmp(copy, expected, sizeof(copy)));
    malvado_pixels_write(pixels, 4, (MvImageRegion){0, 0, 2, 2}, copy);
    assert(!memcmp(pixels, expected, 8) && pixels[8] == 8);
    assert(!memcmp(pixels + 16, expected + 8, 8) && pixels[24] == 24);
}

static void
expand_channels(void)
{
    const uint8_t in[] = {1, 2, 3, 4, 5, 6, 7, 8};
    const uint8_t expected[4][8] = {
        {1, 1, 1, 255, 2, 2, 2, 255}, {1, 1, 1, 2, 3, 3, 3, 4},
        {1, 2, 3, 255, 4, 5, 6, 255}, {1, 2, 3, 4, 5, 6, 7, 8}
    };
    for (int channels = 1; channels <= 4; ++channels) {
        uint8_t out[8];
        malvado_pixels_expand(in, channels, 2, out);
        assert(!memcmp(out, expected[channels - 1], sizeof(out)));
    }
}

static void
blend(const uint8_t destination[4], const uint8_t source[4], const uint8_t expected[4])
{
    uint8_t result[4];
    memcpy(result, destination, 4);
    malvado_pixels_blit(result, 1, 1, source, 1, (MvImageRegion){0, 0, 1, 1}, 0, 0, 0);
    assert(!memcmp(result, expected, 4));
}

static void
alpha_values(void)
{
    blend((uint8_t[]){9, 8, 7, 6}, (uint8_t[]){1, 2, 3, 0}, (uint8_t[]){9, 8, 7, 6});
    blend((uint8_t[]){9, 8, 7, 6}, (uint8_t[]){1, 2, 3, 255}, (uint8_t[]){1, 2, 3, 255});
    /* A transparent destination does not change the source color. */
    blend((uint8_t[]){200, 200, 200, 0}, (uint8_t[]){10, 20, 30, 1}, (uint8_t[]){10, 20, 30, 1});
    blend((uint8_t[]){0, 0, 255, 255}, (uint8_t[]){255, 0, 0, 128}, (uint8_t[]){128, 0, 127, 255});
    /* alpha = 128 + 128 * 127 / 255 = 191.75, red = 255 * 128 / 191.75 = 170.2. */
    blend((uint8_t[]){0, 0, 255, 128}, (uint8_t[]){255, 0, 0, 128}, (uint8_t[]){170, 0, 85, 192});
    /* White on white stays white for each pair of alpha values. */
    for (int s = 1; s < 256; ++s) for (int d = 0; d < 256; ++d) {
        uint8_t pixel[] = {255, 255, 255, (uint8_t)d};
        const uint8_t white[] = {255, 255, 255, (uint8_t)s};
        malvado_pixels_blit(pixel, 1, 1, white, 1, (MvImageRegion){0, 0, 1, 1}, 0, 0, 0);
        assert(pixel[0] == 255 && pixel[1] == 255 && pixel[2] == 255);
        assert(pixel[3] >= s && pixel[3] >= d);
    }
}

static void
reference_blit(uint8_t *destination, const uint8_t *source, MvImageRegion region,
               int x, int y, int replace)
{
    for (int row = 0; row < region.height; ++row) for (int column = 0; column < region.width; ++column) {
        int to_x = x + column, to_y = y + row;
        if (to_x < 0 || to_y < 0 || to_x >= SIDE || to_y >= SIDE) continue;
        const uint8_t *from = source + ((region.y + row) * SIDE + region.x + column) * 4;
        uint8_t *to = destination + (to_y * SIDE + to_x) * 4;
        if (replace) memcpy(to, from, 4);
        else malvado_pixels_blit(to, 1, 1, from, 1, (MvImageRegion){0, 0, 1, 1}, 0, 0, 0);
    }
}

/* Each pixel can be its own source. */
static void
exact_self_blit(void)
{
    const uint8_t original[] = {1, 2, 3, 255, 40, 50, 60, 128, 7, 8, 9, 0, 200, 0, 100, 1};
    uint8_t expected[sizeof(original)], actual[sizeof(original)];
    for (int i = 0; i < 4; ++i) {
        memcpy(expected + i * 4, original + i * 4, 4);
        malvado_pixels_blit(expected + i * 4, 1, 1, original + i * 4, 1, (MvImageRegion){0, 0, 1, 1}, 0, 0, 0);
    }
    assert(expected[3] == 255 && expected[7] == 192 && expected[11] == 0);
    memcpy(actual, original, sizeof(actual));
    malvado_pixels_blit(actual, 2, 2, actual, 2, (MvImageRegion){0, 0, 2, 2}, 0, 0, 0);
    assert(!memcmp(actual, expected, sizeof(actual)));
}

static void
clip_and_overlap(void)
{
    uint8_t original[BYTES], expected[BYTES], actual[BYTES];
    for (int i = 0; i < BYTES; ++i) original[i] = (uint8_t)(i * 37 + 11);
    const MvImageRegion regions[] = {{0, 0, 6, 6}, {1, 2, 3, 2}, {5, 5, 1, 1}, {0, 3, 6, 3}};
    for (size_t r = 0; r < sizeof(regions) / sizeof(*regions); ++r)
        for (int y = -7; y <= 7; ++y) for (int x = -7; x <= 7; ++x)
            for (int replace = 0; replace < 2; ++replace) {
                memcpy(expected, original, BYTES);
                reference_blit(expected, original, regions[r], x, y, replace);
                memcpy(actual, original, BYTES);
                malvado_pixels_blit(actual, SIDE, SIDE, original, SIDE, regions[r], x, y, replace);
                assert(!memcmp(actual, expected, BYTES));
                memcpy(actual, original, BYTES);
                malvado_pixels_blit(actual, SIDE, SIDE, actual, SIDE, regions[r], x, y, replace);
                assert(!memcmp(actual, expected, BYTES));
            }
    const int extremes[] = {INT_MIN, INT_MAX};
    for (int i = 0; i < 2; ++i) {
        memcpy(actual, original, BYTES);
        malvado_pixels_blit(actual, SIDE, SIDE, original, SIDE, regions[0], extremes[i], 0, 1);
        malvado_pixels_blit(actual, SIDE, SIDE, original, SIDE, regions[0], 0, extremes[i], 0);
        assert(!memcmp(actual, original, BYTES));
    }
}

int
main(void)
{
    sizes_and_regions();
    fill_and_copy();
    expand_channels();
    alpha_values();
    clip_and_overlap();
    exact_self_blit();
    return 0;
}
