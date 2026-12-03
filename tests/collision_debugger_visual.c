/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| | _     _  ____| |  ___
 * | || || |/ _  | || |   | |/ _  | | / _ \
 * | || || ( ( | | | \ \ / /( ( | | |( (_) )
 * |_||_||_|\_||_|_|  \___/  \_||_|_| \___/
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
#include "input_internal.h"
#include "raylib.h"
#include "runner/runtime.h"

typedef struct {
    unsigned tick, checked;
    unsigned legend_pixels;
} Capture;

static unsigned
count_color(Image image, int x, int y, int width, int height, Color expected)
{
    unsigned count = 0;
    for (int j = y; j < y + height; ++j)
        for (int i = x; i < x + width; ++i) {
            Color c = GetImageColor(image, i * image.width / 640, j * image.height / 480);
            if (c.r == expected.r && c.g == expected.g && c.b == expected.b) ++count;
        }
    return count;
}

static void
check_tick(void *user)
{
    Capture *state = user;
    ++state->tick;
    if (state->tick == 55) {
        mv_keyboard_sample(MV_KEY_C, 1, 0);
        mv_keyboard_sample(MV_KEY_B, 1, 0);
        mv_keyboard_sample(MV_KEY_P, 1, 0);
    }
    if (state->tick == 75) mv_keyboard_sample(MV_KEY_ESCAPE, 1, 0);
}

static void
check_frame(void *user)
{
    Capture *state = user;
    unsigned stage = 0;
    if (state->tick >= 3 && state->tick < 8) stage = 1;
    if (state->tick >= 45 && state->tick <= 55) stage = 2;
    if (state->tick >= 60) stage = 4;
    if (!stage || (state->checked & stage)) return;
    Image image = LoadImageFromScreen();
    assert(image.data);
    int wall = stage == 1 ? 440 : 348;
    int actor = stage == 1 ? 535 : 443;
    assert(count_color(image, 300, 225, 15, 30, (Color){70, 190, 245, 255}) > 100);
    assert(count_color(image, wall + 2, 220, 30, 40, (Color){105, 80, 60, 255}) > 900);
    assert(count_color(image, wall - 1, 220, 3, 40, ORANGE) >= 30);
    assert(count_color(image, actor - 8, 232, 16, 16, (Color){240, 150, 70, 255}) > 200);
    unsigned legend = count_color(image, 12, 12, 600, 20, WHITE);
    if (stage == 1) state->legend_pixels = legend;
    assert(legend > 20 && legend == state->legend_pixels);
    unsigned colliders = count_color(image, 285, 205, 75, 75, MAGENTA);
    if (stage == 4) {
        assert(colliders == 0);
        assert(count_color(image, 298, 218, 45, 45, SKYBLUE) > 40);
        assert(count_color(image, 315, 235, 11, 11, YELLOW) > 0);
    } else {
        assert(colliders > 40);
        assert(count_color(image, actor - 22, 218, 45, 45, MAGENTA) > 40);
    }
    UnloadImage(image);
    state->checked |= stage;
}

int
main(int argc, char **argv)
{
    assert(argc == 2);
    Capture state = {0};
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_hook(check_tick, &state);
    malvado_debug_set_frame_hook(check_frame, &state);
    assert(malvado_run(2, args) == 0);
    assert(state.tick == 76 && state.checked == 7);
    return 0;
}
