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

#include <stdio.h>
#include "malvado/platform.h"

static void
show_window(void)
{
    for (int frame = 0; frame < 60 && !mv_window_should_close(); ++frame) {
        mv_window_begin((MvColor){20, 30, 40, 255});
        mv_window_end();
    }
}

static void
print_size(void)
{
    int width, height;
    if (mv_window_size(&width, &height))
        printf("window: %dx%d\n", width, height);
}

int
main(void)
{
    if (!mv_window_open(320, 240, "Malvado Window Resize"))
        return 1;

    print_size();
    show_window();
    if (!mv_window_should_close()) {
        MvWindowState state;
        int x, y;
        if (mv_window_state(&state))
            printf("state: %d, focused: %s\n", state, mv_window_focused() ? "yes" : "no");
        if (mv_window_position(&x, &y)) {
            if (mv_window_set_position(x + 24, y + 24))
                (void)mv_window_center();
        }
        if (mv_window_maximize()) {
            show_window();
            if (mv_window_state(&state))
                printf("maximized state observed: %s\n",
                       state == MV_WINDOW_STATE_MAXIMIZED ? "yes" : "no");
            (void)mv_window_restore();
            show_window();
        }
        /* Request the resize between draw frames. */
        if (!mv_window_set_size(640, 360)) {
            mv_window_close();
            return 1;
        }
        show_window();
        print_size();
        mv_input_tick();
        printf("resized this tick: %s\n", mv_window_resized() ? "yes" : "no");
    }
    mv_window_close();
    return 0;
}
