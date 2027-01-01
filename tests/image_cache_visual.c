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
#include <stdio.h>
#include <string.h>
#include "malvado/platform.h"
#include "../src/platform/render_internal.h"
#include "raylib.h"

static unsigned process_ticks;

static MvStepResult count_ticks(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    ++process_ticks;
    return MV_STEP_YIELD;
}

static MvPlatformDiagnosticSnapshot platform_stats(void)
{
    MvPlatformDiagnosticSnapshot snapshot = {.size = sizeof(snapshot), .version = 1};
    assert(mv_platform_diagnostic_snapshot(&snapshot) == MV_OK);
    return snapshot;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(mv_window_open(64, 64, "Shared PNG textures"));
    malvado_image_reload_tracking(1);
    MvImage *first = mv_image_load("tests/fixtures/red.png");
    MvImage *second = mv_image_load("./tests/fixtures/red.png");
    char absolute[4096];
    int size = snprintf(absolute, sizeof(absolute), "%s/tests/fixtures/red.png", GetWorkingDirectory());
    assert(size > 0 && (size_t)size < sizeof(absolute));
    MvContext *game = mv_context_create_with_game_dir(60, 5, GetWorkingDirectory());
    assert(game && mv_set_assets_dir(game, "tests/fixtures") == MV_OK);
    MvProcessId process;
    MvProcessRef process_ref;
    assert(mv_process_spawn(game, 0, 0, count_ticks, NULL, NULL, &process) == MV_OK);
    assert(mv_process_ref_create(game, process, &process_ref) == MV_OK);
    assert(mv_process_draw_box(game, process_ref, 1, 1, 4, 4, 1,
                              (MvColor){255, 255, 255, 255}) == MV_OK);
    MvDiagnosticSnapshot core = {.size = sizeof(core), .version = 1};
    assert(mv_diagnostic_snapshot(game, &core) == MV_OK);
    assert((core.availability & MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE) != 0);
    assert(core.retained_commands == 1);
    MvPlatformDiagnosticSnapshot frames = platform_stats();
    assert(frames.window_end_calls == 0);
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_window_end();
    frames = platform_stats();
    assert(frames.window_end_calls == 1 && process_ticks == 0);
    assert(mv_process_tick(game) == MV_OK && mv_process_tick(game) == MV_OK);
    assert(process_ticks == 2);
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_window_end();
    frames = platform_stats();
    assert(frames.window_end_calls == 2);
    MvImage *third = mv_image_load_for_game(game, absolute);
    MvImage *from_game = mv_image_load_for_game(game, "red.png");
    assert(first && first == second && first == third && first == from_game);
    frames = platform_stats();
    assert(frames.textures == 1);
    mv_image_destroy(from_game);
    for (int i = 0; i < 50; ++i) {
        MvImage *extra = mv_image_load("tests/fixtures/red.png");
        assert(extra == first);
        mv_image_destroy(extra);
    }
    mv_image_destroy(first);
    mv_image_destroy(second);
    assert(mv_image_width(third) == 8 && mv_image_height(third) == 8);
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_image_draw(third, 10, 10);
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    assert(screen.data);
    Color red = GetImageColor(screen, 11 * screen.width / 64, 11 * screen.height / 64);
    assert(red.r > 240 && red.g < 10 && red.b < 10);
    UnloadImage(screen);
    mv_window_end();
    mv_image_destroy(third);
    /* A live reference is a snapshot. Releasing the last reference evicts it. */
    Image source = GenImageColor(2, 3, RED);
    assert(ExportImage(source, argv[1]));
    UnloadImage(source);
    MvImage *old = mv_image_load(argv[1]);
    assert(old && mv_image_width(old) == 2);
    source = GenImageColor(5, 4, BLUE);
    assert(ExportImage(source, argv[1]));
    UnloadImage(source);
    MvImage *retained = mv_image_load(argv[1]);
    assert(retained == old && mv_image_width(retained) == 2);
    assert(mv_process_set_position(game, process_ref, 12, 12) == MV_OK);
    MvImageGraphic whole = {old, {0, 0, 2, 3}, 1, 1.5};
    assert(malvado_process_image_set_reloadable(game, process_ref, whole, 1) == MV_OK);
    assert(malvado_process_draw_image_reloadable(game, process_ref, old,
        (MvImageRegion){0, 0, 2, 3}, (MvImageTransform){30, 30, 1, 1.5, 1, 0},
        1, 1) == MV_OK);
    MvProcessId shared_id;
    MvProcessRef shared;
    assert(mv_process_spawn(game, 0, 0, count_ticks, NULL, NULL, &shared_id) == MV_OK);
    assert(mv_process_ref_create(game, shared_id, &shared) == MV_OK);
    assert(mv_process_set_position(game, shared, 24, 12) == MV_OK);
    assert(mv_process_image_set(game, shared, whole) == MV_OK); /* Explicit whole rectangle. */
    assert(malvado_process_draw_image_reloadable(game, shared, old,
        (MvImageRegion){0, 0, 2, 3}, (MvImageTransform){42, 30, 1, 1.5, 1, 0},
        0, 1) == MV_OK);
    const char *diagnostic = NULL;
    malvado_image_reload_complex(old, 1);
    assert(!malvado_image_reload(game, argv[1], &diagnostic) && diagnostic);
    assert(mv_image_width(old) == 2 && mv_image_height(old) == 3);
    malvado_image_reload_complex(old, 0);
    assert(malvado_image_reload(game, argv[1], &diagnostic));
    assert(diagnostic == NULL && old == retained);
    assert(mv_image_width(old) == 5 && mv_image_height(old) == 4);
    MvImageGraphic selected;
    int present = 0;
    assert(mv_process_image_get(game, process_ref, &selected, &present) == MV_OK && present);
    assert(selected.image == old && selected.region.width == 5 && selected.region.height == 4);
    assert(selected.pivot_x == 2.5 && selected.pivot_y == 2);
    assert(mv_process_image_get(game, shared, &selected, &present) == MV_OK && present);
    assert(selected.region.width == 2 && selected.region.height == 3); /* Explicit stays fixed. */
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_graphics(game));
    mv_window_flush();
    Image changed = LoadImageFromScreen();
    assert(changed.data);
    Color blue = GetImageColor(changed, 12 * changed.width / 64, 12 * changed.height / 64);
    Color command = GetImageColor(changed, 31 * changed.width / 64, 30 * changed.height / 64);
    Color explicit_draw = GetImageColor(changed, 41 * changed.width / 64, 30 * changed.height / 64);
    Color outside_region = GetImageColor(changed, 40 * changed.width / 64, 30 * changed.height / 64);
    assert(blue.b > 240 && blue.r < 10 && command.b > 240 && command.r < 10);
    assert(explicit_draw.b > 240 && explicit_draw.r < 10);
    assert(outside_region.b < 10 && outside_region.r < 10);
    UnloadImage(changed);
    mv_window_end();
    FILE *invalid = fopen(argv[1], "wb");
    assert(invalid && fwrite("partial", 1, 7, invalid) == 7 && fclose(invalid) == 0);
    assert(!malvado_image_reload(game, argv[1], &diagnostic) && diagnostic);
    assert(mv_image_width(old) == 5 && mv_image_height(old) == 4);
    assert(remove(argv[1]) == 0);
    diagnostic = NULL;
    assert(!malvado_image_reload(game, argv[1], &diagnostic) && diagnostic);
    source = GenImageColor(5, 4, GREEN);
    assert(ExportImage(source, argv[1]));
    UnloadImage(source);
    assert(malvado_image_reload(game, argv[1], &diagnostic));
    assert(mv_image_width(old) == 5 && mv_image_height(old) == 4);
    source = GenImageColor(1, 1, WHITE);
    assert(ExportImage(source, argv[1]));
    UnloadImage(source);
    assert(mv_process_graphic_clear(game, shared) == MV_OK);
    assert(!malvado_image_reload(game, argv[1], &diagnostic) && diagnostic);
    assert(strstr(diagnostic, "explicit retained draw region"));
    assert(mv_image_width(old) == 5 && mv_image_height(old) == 4);
    assert(mv_process_signal(game, shared_id, MV_SIGNAL_KILL, 0) == MV_OK);
    assert(mv_process_tick(game) == MV_OK);
    mv_image_destroy(old);
    mv_image_destroy(retained);
    MvImage *fresh = mv_image_load(argv[1]);
    assert(fresh && mv_image_width(fresh) == 5 && mv_image_height(fresh) == 4);
    mv_image_destroy(fresh);
    assert(remove(argv[1]) == 0);
    assert(!mv_image_load("tests/fixtures/no-such-image.png"));
    mv_context_destroy(game);
    frames = platform_stats();
    assert(frames.textures == 0);
    mv_window_close();
    assert(mv_window_open(32, 32, "New image cache lifetime"));
    frames = platform_stats();
    assert(frames.window_end_calls == 0);
    fresh = mv_image_load("tests/fixtures/red.png");
    assert(fresh && mv_image_width(fresh) == 8);
    mv_image_destroy(fresh);
    malvado_image_reload_tracking(0);
    mv_window_close();
    return 0;
}
