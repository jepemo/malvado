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

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdlib.h>
#include "raylib.h"
#include "runner/runtime.h"

static void
set_marker(const char *name, const char *value)
{
#ifdef _WIN32
    assert(_putenv_s(name, value) == 0);
#else
    assert(setenv(name, value, 1) == 0);
#endif
}

static void
clear_marker(const char *name)
{
#ifdef _WIN32
    assert(_putenv_s(name, "") == 0);
#else
    assert(unsetenv(name) == 0);
#endif
}

static void
check_frame(void *user)
{
    int *captured = user;
    if (!*captured) {
        MvContext *context = malvado_debug_context();
        size_t total = 0;
        assert(context && mv_process_snapshot(context, NULL, 0, &total) == MV_OK);
        MvProcessInfo *processes = calloc(total ? total : 1, sizeof(*processes));
        assert(processes);
        assert(mv_process_snapshot(context, processes, total, &total) == MV_OK);
        for (size_t i = 0; i < total; ++i) {
            MvProcessRef ref;
            double x, y;
            if (mv_process_ref_create(context, processes[i].id, &ref) != MV_OK ||
                mv_process_position(context, ref, &x, &y) != MV_OK || x != 284 || y != 200)
                continue;
            Image screen = LoadImageFromScreen();
            assert(screen.data);
            int width = GetScreenWidth(), height = GetScreenHeight();
            Color player = GetImageColor(screen, 284 * screen.width / width,
                                         200 * screen.height / height);
            Color wall = GetImageColor(screen, 320 * screen.width / width,
                                       200 * screen.height / height);
            assert(player.r == 80 && player.g == 190 && player.b == 255);
            assert(wall.r == 255 && wall.g == 165 && wall.b == 70);
            UnloadImage(screen);
            *captured = 1;
            set_marker("WORLD_VISUAL_RENDERED", "1");
            break;
        }
        free(processes);
    }
}

int
main(int argc, char **argv)
{
    assert(argc == 2);
    set_marker("WORLD_VISUAL_RENDERED", "pending");
    int captured = 0;
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(check_frame, &captured);
    int result = malvado_run(2, args);
    malvado_debug_set_frame_hook(NULL, NULL);
    assert(result == 0 && captured);
    clear_marker("WORLD_VISUAL_RENDERED");
    return 0;
}
