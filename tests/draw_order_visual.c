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
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "runner/runtime.h"

typedef struct { int red, green, strict, legacy_properties, frames, styled; } Seen;

static int
near(Color color, int red, int green, int blue)
{
    return abs((int)color.r - red) <= 6 &&
           abs((int)color.g - green) <= 6 &&
           abs((int)color.b - blue) <= 6;
}

static void
check_frame(void *user)
{
    Seen *seen = user;
    Image image = LoadImageFromScreen();
    assert(image.data);
    if (seen->legacy_properties && !seen->styled && ++seen->frames >= 3) {
        int width = GetScreenWidth(), height = GetScreenHeight();
        Color alpha = GetImageColor(image, 14 * image.width / width, 22 * image.height / height);
        Color add = GetImageColor(image, 30 * image.width / width, 22 * image.height / height);
        Color multiply = GetImageColor(image, 46 * image.width / width, 22 * image.height / height);
        Color normal = GetImageColor(image, 58 * image.width / width, 22 * image.height / height);
        Color zero = GetImageColor(image, 14 * image.width / width, 40 * image.height / height);
        assert(near(alpha, 40, 150, 60));
        assert(near(add, 80, 200, 120));
        assert(near(multiply, 40, 89, 60));
        assert(near(zero, 80, 100, 120));
        assert(near(normal, 0, 255, 0));
        seen->styled = 1;
    }
    int x = 12 * image.width / GetScreenWidth();
    int y = 12 * image.height / GetScreenHeight();
    Color pixel = GetImageColor(image, x, y);
    if (seen->strict)
        assert((pixel.r > 240 && pixel.g < 10) || (pixel.g > 240 && pixel.r < 10));
    if (pixel.r > 240 && pixel.g < 10) {
        assert(!seen->green);
        seen->red = 1;
    }
    if (pixel.g > 240 && pixel.r < 10) {
        assert(seen->red);
        seen->green = 1;
    }
    UnloadImage(image);
}

int
main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    Seen seen = {.strict = argc == 3 && strcmp(argv[2], "strict") == 0,
                 .legacy_properties = argc == 3 && strcmp(argv[2], "legacy-properties") == 0};
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(check_frame, &seen);
    int result = malvado_run(2, args);
    malvado_debug_set_frame_hook(NULL, NULL);
    assert(result == 0 && seen.red && seen.green);
    assert(!seen.legacy_properties || seen.styled);
    return 0;
}
