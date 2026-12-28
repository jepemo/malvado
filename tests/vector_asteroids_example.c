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

/* Play the real C vector asteroids with scripted keys.
 * vector_asteroids_example.lua uses the same script and checks. */
#include "test_check.h"
#include "malvado/platform.h"

static int tick;

static MvResult
script_advance(MvContext *ctx, double elapsed, unsigned *steps)
{
    (void)ctx, (void)elapsed;
    *steps = 5;
    return MV_OK;
}

/* Fire once every ten ticks. First fly and turn to both sides, then stay still. */
#define mv_context_advance script_advance
#define mv_input_tick() (++tick)
#define mv_key_pressed(name) ((name) == MV_KEY_SPACE ? tick % 10 == 0 : tick == 400)
#define mv_key_down(name) (tick < 200 && (name) != (tick / 20 % 2 ? MV_KEY_LEFT : MV_KEY_RIGHT))
#define mv_window_escape_down() 0
#define main example_main
#include "../examples/vector-asteroids/c/main.c"
#undef main

int
main(void)
{
    TEST_CHECK(example_main() == 0);
    printf("score %d after %d ticks\n", score, tick);
    TEST_CHECK(tick == 400 && score == 7);
    return 0;
}
