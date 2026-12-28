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

/* Check the same colors in the C and the Lua drawing showcase. An argument
 * selects the Lua file. The Rust test reads the same list of pixels. */
#include <stdlib.h>
#include "test_check.h"
#include "raylib.h"
#include "runner/runtime.h"
#include "malvado/platform.h"

static int checks;

static void
check_pixels(void)
{
    static const int expected[][5] = {
#include "drawing_showcase_pixels.inc"
    };
    Image screen = LoadImageFromScreen();
    TEST_CHECK(screen.data);
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        const int *e = expected[i];
        Color c = GetImageColor(screen, e[0] * screen.width / GetScreenWidth(),
                                e[1] * screen.height / GetScreenHeight());
        if (abs(c.r - e[2]) > 2 || abs(c.g - e[3]) > 2 || abs(c.b - e[4]) > 2) {
            fprintf(stderr, "check %d: (%d, %d) is %d,%d,%d\n", checks, e[0], e[1], c.r, c.g, c.b);
            TEST_CHECK(0);
        }
    }
    UnloadImage(screen);
    ++checks;
}

static void
check_lua(void *user)
{
    (void)user;
    MvContext *ctx = malvado_debug_context();
    MvProcessRef ref;
    size_t count;
    if (checks || mv_process_ref_create(ctx, 1, &ref) != MV_OK) return;
    TEST_CHECK(mv_process_draw_count(ctx, ref, &count) == MV_OK);
    if (!count) return;
    check_pixels();
    TEST_CHECK(mv_process_signal(ctx, ref.id, MV_SIGNAL_KILL, 0) == MV_OK);
}

/* The example has its own constants with these raylib names. */
#undef BLACK
#undef WHITE
#undef GRAY
#undef RED
#undef GREEN
#undef BLUE
#undef ORANGE
#define mv_window_end() (check_pixels(), mv_window_end())
#define mv_window_escape_down() (checks == 2)
#define main example_main
#include "../examples/drawing-showcase/c/main.c"
#undef main

int
main(int argc, char **argv)
{
    if (argc == 1) {
        TEST_CHECK(example_main() == 0 && checks == 2);
        return 0;
    }
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(check_lua, NULL);
    TEST_CHECK(malvado_run(2, args) == 0 && checks == 1);
    return 0;
}
