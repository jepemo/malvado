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
#include "raylib.h"
#include "runner/runtime.h"

static Color pixel(Image image, int x, int y)
{
    return GetImageColor(image, x * image.width / GetScreenWidth(),
                         y * image.height / GetScreenHeight());
}

static int black(Color color)
{
    return color.r < 10 && color.g < 10 && color.b < 10;
}

static void check_frame(void *user)
{
    unsigned *checked = user;
    MalvadoProcessInfo processes[16];
    size_t total;
    int64_t tick;
    assert(malvado_debug_snapshot(processes, 16, &total, &tick) && total == 10);
    if (tick < 2) return;
    unsigned stage = tick < 10 ? 0 : tick < 20 ? 1 : 2;
    if (*checked & (1u << stage)) return;
    Image image = LoadImageFromScreen();
    assert(image.data);

    if (stage == 1) {
        /* The half-pixel pivot may cover its center sample on some GPUs.
         * Sample inside the graph and away from the cross and bounds. */
        Color graph = pixel(image, 11, 11);
        assert(graph.r > 240 && graph.g < 10 && graph.b < 10);
    } else {
        Color pivot = stage == 0 ? pixel(image, 40, 40) : pixel(image, 20, 20);
        assert(pivot.r > 240 && pivot.g > 240 && pivot.b < 10);
    }
    if (stage == 0) {
        Color graph = pixel(image, 44, 44);
        assert(graph.r > 200 && graph.g < 30 && graph.b < 30);
        assert(black(pixel(image, 20, 20)));
        assert(pixel(image, 50, 100).g > 200); /* Scaled retained line. */
        assert(pixel(image, 114, 44).b > 200); /* Local scroll before scale. */
    } else if (stage == 1) {
        assert(pixel(image, 12, 25).g > 200);
        assert(pixel(image, 29, 11).b > 200);
    } else {
        Color graph = pixel(image, 22, 22);
        assert(graph.r > 200 && graph.g < 30 && graph.b < 30);
        assert(pixel(image, 25, 50).g > 200);
        assert(pixel(image, 58, 23).b > 200);
    }

    /* Explicit viewport clipping and fixed screen-space UI do not follow main zoom. */
    assert(pixel(image, 105, 85).g > 200);
    assert(black(pixel(image, 98, 85)));
    assert(pixel(image, 150, 20).g > 200);

    int indexed_left = stage == 0 ? 162 : stage == 1 ? 40 : 81;
    int indexed_top = stage == 0 ? 22 : stage == 1 ? 5 : 11;
    int indexed_size = stage == 0 ? 16 : stage == 1 ? 5 : 8;
    int indexed_pixels = 0;
    for (int y = indexed_top; y < indexed_top + indexed_size; ++y) {
        for (int x = indexed_left; x < indexed_left + indexed_size; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 200 && color.b > 200 && color.g < 10) ++indexed_pixels;
        }
    }
    assert(indexed_pixels > 0);

    int legacy_left = stage == 0 ? 72 : stage == 1 ? 18 : 36;
    int legacy_top = stage == 0 ? 72 : stage == 1 ? 18 : 36;
    int legacy_size = stage == 0 ? 16 : stage == 1 ? 5 : 8;
    int legacy_pixels = 0;
    for (int y = legacy_top; y < legacy_top + legacy_size; ++y) {
        for (int x = legacy_left; x < legacy_left + legacy_size; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 200 && color.g < 10 && color.b < 10) ++legacy_pixels;
        }
    }
    assert(legacy_pixels > 0);
    /* A legacy image command keeps its double world position until the
     * renderer rebases it near this camera's large world origin. */
    int distant_pixels = 0;
    for (int y = 82; y < 98; ++y)
        for (int x = 112; x < 128; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 200 && color.g < 10 && color.b < 10) ++distant_pixels;
        }
    assert(distant_pixels > 0);

    int sprite_pixels = 0, text_pixels = 0;
    int sprite_size = stage == 0 ? 16 : stage == 1 ? 4 : 8;
    int sprite_x = (stage == 0 ? 160 : stage == 1 ? 40 : 80) - sprite_size / 2;
    int sprite_y = (stage == 0 ? 100 : stage == 1 ? 25 : 50) - sprite_size / 2;
    for (int y = sprite_y; y < sprite_y + sprite_size; ++y) {
        for (int x = sprite_x; x < sprite_x + sprite_size; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 100 && color.g > 100 && color.b > 100) ++sprite_pixels;
        }
    }
    assert(sprite_pixels > 0);
    int text_x = stage == 0 ? 140 : stage == 1 ? 35 : 70;
    int text_y = stage == 0 ? 80 : stage == 1 ? 20 : 40;
    int text_size = stage == 0 ? 20 : 10;
    for (int y = text_y; y < text_y + text_size; ++y) {
        for (int x = text_x; x < text_x + text_size; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 150 && color.b > 150 && color.g > 150) ++text_pixels;
        }
    }
    assert(text_pixels > 0);

    UnloadImage(image);
    *checked |= 1u << stage;
    if (stage == 2) {
        assert(*checked == 7);
        for (size_t i = 0; i < total; ++i)
            assert(malvado_debug_signal(processes[i].id, "kill"));
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    unsigned checked = 0;
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(check_frame, &checked);
    int result = malvado_run(2, args);
    malvado_debug_set_frame_hook(NULL, NULL);
    assert(result == 0 && checked == 7);
    return 0;
}
