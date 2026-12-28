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
#include "test_check.h"
#include "raylib.h"
#include "runner/runtime.h"

typedef struct { int red, green; } Frames;

/* The graph, the draw command, and the frozen process use one image. */
static void
check_frame(void *user)
{
    Frames *frames = user;
    Image screen = LoadImageFromScreen();
    TEST_CHECK(screen.data);
    int red = 0, green = 0, blue = 0;
    for (int i = 0; i < 3; ++i) {
        Color color = GetImageColor(screen, (2 + i * 16) * screen.width / 64, 2 * screen.height / 64);
        red += color.r == 255 && !color.g;
        green += color.g == 255 && !color.r;
        blue += color.b != 0;
    }
    UnloadImage(screen);
    TEST_CHECK(!blue && !(red && green));
    frames->red += red == 3;
    frames->green += green == 3;
}

int
main(int argc, char **argv)
{
    TEST_CHECK(argc == 3);
    Frames frames = {0};
    char *args[] = {"malvado-run", argv[1], argv[2]};
    malvado_debug_set_frame_hook(check_frame, &frames);
    int status = malvado_run(3, args);
    malvado_debug_set_frame_hook(NULL, NULL);
    TEST_CHECK(status == 0 && frames.red > 0 && frames.green > 0);
    return 0;
}
