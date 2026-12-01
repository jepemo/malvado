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

#include "context_internal.h"
#include "camera_internal.h"
#include "draw_service.h"
#include "game_path.h"
#include "process_graphics.h"
#include "text_service.h"
#include <stdlib.h>

struct MvContextComposition {
    MvDrawService *draw;
    MvTextService *text;
    MvProcessGraphics *graphics;
    MvCameraRegistry cameras;
};

MvDrawService **
malvado_process_draw_service_slot(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state ? &state->draw : NULL;
}

MvTextService **
malvado_process_text_service_slot(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state ? &state->text : NULL;
}

MvProcessGraphics **
malvado_process_graphics_slot(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state ? &state->graphics : NULL;
}

MvCameraRegistry *
malvado_process_camera_registry(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state ? &state->cameras : NULL;
}

static void
retire_early(MvContextComposition *state, MvContext *ctx, MvProcessId id)
{
    /* On shutdown the registry stays intact until teardown. */
    if (!malvado_process_is_closing(ctx)) malvado_process_view_retire(&state->cameras, id);
    DrawNode *commands = malvado_draw_service_detach(state->draw, id);
    malvado_graphics_retire(state->graphics, id);
    malvado_draw_service_release(commands);
}

static void
retire_late(MvContextComposition *state, MvProcessId id)
{
    malvado_text_service_retire(state->text, id);
}

static MvResult
end_tick(MvContextComposition *state, MvContext *ctx, uint64_t tick)
{
    return malvado_graphics_advance(state->graphics, ctx, tick);
}

static void
teardown(MvContextComposition *state)
{
    malvado_text_service_destroy(state->text);
    state->text = NULL;
    malvado_draw_service_destroy(state->draw);
    malvado_graphics_destroy(state->graphics);
    malvado_camera_registry_destroy(&state->cameras);
    free(state);
}

static const MvContextLifecycle standard_lifecycle = {
    .retire_early = retire_early,
    .retire_late = retire_late,
    .end_tick = end_tick,
    .teardown = teardown,
};

MvContext *
mv_context_create_with_game_dir(double ticks_per_second, unsigned max_steps, const char *directory)
{
    MvContextComposition *state = calloc(1, sizeof(*state));
    if (!state) return NULL;
    malvado_camera_registry_init(&state->cameras);
    MvContext *ctx = malvado_context_create(ticks_per_second, max_steps, directory,
                                           &standard_lifecycle, state);
    if (!ctx) free(state);
    return ctx;
}

MvContext *
mv_context_create(double ticks_per_second, unsigned max_steps)
{
    char *directory = malvado_path_launcher_directory();
    MvContext *ctx = mv_context_create_with_game_dir(ticks_per_second, max_steps, directory);
    free(directory);
    return ctx;
}
