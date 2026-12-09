/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | | |/ ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#include "composition.h"
#include "camera_internal.h"
#include "draw_service.h"
#include "game_path.h"
#include "text_service.h"
#include <stdlib.h>

typedef struct {
    MvDrawService *draw;
    MvTextService *text;
    MvCameraRegistry cameras;
} Presentation;

static Presentation *
presentation(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state ? state->presentation : NULL;
}

MvDrawService **
malvado_process_draw_service_slot(MvContext *ctx)
{
    Presentation *state = presentation(ctx);
    return state ? &state->draw : NULL;
}

MvTextService **
malvado_process_text_service_slot(MvContext *ctx)
{
    Presentation *state = presentation(ctx);
    return state ? &state->text : NULL;
}

MvCameraRegistry *
malvado_process_camera_registry(MvContext *ctx)
{
    Presentation *state = presentation(ctx);
    return state ? &state->cameras : NULL;
}

static void *
detach(MvContextComposition *composition, MvContext *ctx, MvProcessId id)
{
    Presentation *state = composition->presentation;
    /* On shutdown the registry stays intact until teardown. */
    if (!malvado_process_is_closing(ctx)) malvado_process_view_retire(&state->cameras, id);
    return malvado_draw_service_detach(state->draw, id);
}

static void
release(void *commands)
{
    malvado_draw_service_release(commands);
}

static void
retire_late(MvContextComposition *composition, MvProcessId id)
{
    Presentation *state = composition->presentation;
    malvado_text_service_retire(state->text, id);
}

static uint64_t
retained_commands(MvContextComposition *composition)
{
    Presentation *state = composition->presentation;
    return state ? malvado_draw_service_command_count(state->draw) : 0;
}

static void
stop_presentation(MvContextComposition *composition)
{
    Presentation *state = composition->presentation;
    malvado_text_service_destroy(state->text);
    state->text = NULL;
    malvado_draw_service_destroy(state->draw);
    malvado_camera_registry_destroy(&state->cameras);
    free(state);
    composition->presentation = NULL;
    composition->presentation_hooks = NULL;
}

static const MvPresentationHooks presentation_hooks = {
    .detach = detach,
    .release = release,
    .retire_late = retire_late,
    .retained_commands = retained_commands,
};

static MvResult
start_presentation(MvContextComposition *composition)
{
    Presentation *state = calloc(1, sizeof(*state));
    if (!state) return MV_OUT_OF_MEMORY;
    malvado_camera_registry_init(&state->cameras);
    composition->presentation = state;
    composition->presentation_hooks = &presentation_hooks;
    return MV_OK;
}

static const MvModule presentation_module = {
    .id = MV_MODULE_PRESENTATION,
    .requires = MV_MODULE_GRAPHICS,
    .start = start_presentation,
    .stop = stop_presentation,
};

MvContext *
mv_context_create_with_game_dir(double ticks_per_second, unsigned max_steps, const char *directory)
{
    static const MvModule *const plan[] = {&malvado_graphics_module, &presentation_module};
    return malvado_composed_context_create(ticks_per_second, max_steps, directory, plan, 2);
}

MvContext *
mv_context_create_with_game_dir_and_info(double ticks_per_second,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info)
{
    static const MvModule *const plan[] = {&malvado_graphics_module, &presentation_module};
    return malvado_composed_context_create_with_game_info(ticks_per_second,
        max_steps, directory, game_info, plan, 2);
}

MvContext *
mv_context_create_with_game_info(double ticks_per_second, unsigned max_steps,
    const MvGameInfo *game_info)
{
    char *directory = malvado_path_launcher_directory();
    MvContext *ctx = mv_context_create_with_game_dir_and_info(ticks_per_second,
        max_steps, directory, game_info);
    free(directory);
    return ctx;
}

MvContext *
mv_context_create(double ticks_per_second, unsigned max_steps)
{
    char *directory = malvado_path_launcher_directory();
    MvGameInfo info;
    char *storage[3] = {NULL, NULL, NULL};
    MvContext *ctx = malvado_game_info_from_environment(&info, storage) ?
        mv_context_create_with_game_dir_and_info(ticks_per_second, max_steps, directory, &info) : NULL;
    for (size_t i = 0; i < 3; ++i) free(storage[i]);
    free(directory);
    return ctx;
}
