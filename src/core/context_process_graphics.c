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
#include "composition.h"
#include "game_path.h"
#include "malvado/process_graphics.h"
#include <stdlib.h>

static void
stop_graphics(MvContextComposition *state)
{
    malvado_graphics_destroy(state->graphics);
    state->graphics = NULL;
}

const MvModule malvado_graphics_module = {
    .id = MV_MODULE_GRAPHICS,
    .stop = stop_graphics,
};

void
malvado_composition_stop(MvContextComposition *state)
{
    while (state->started) {
        const MvModule *module = state->plan[--state->started];
        if (module->stop) module->stop(state);
        state->active &= ~module->id;
    }
    state->plan = NULL;
}

MvResult
malvado_composition_start(MvContextComposition *state, const MvModule *const *plan, size_t count)
{
    if (state->started) return MV_BUSY;
    if (count && !plan) return MV_INVALID_ARGUMENT;
    unsigned seen = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!plan[i]) return MV_INVALID_ARGUMENT;
        unsigned id = plan[i]->id;
        if ((id != MV_MODULE_GRAPHICS && id != MV_MODULE_PRESENTATION) ||
            (seen & id) || (plan[i]->requires & ~seen)) return MV_INVALID_ARGUMENT;
        seen |= id;
    }
    state->plan = plan;
    for (size_t i = 0; i < count; ++i) {
        const MvModule *module = plan[i];
        MvResult result = module->start ? module->start(state) : MV_OK;
        if (result != MV_OK) {
            malvado_composition_stop(state);
            return result;
        }
        state->active |= module->id;
        ++state->started;
    }
    return MV_OK;
}

MvProcessGraphics **
malvado_process_graphics_slot(MvContext *ctx)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    return state && (state->active & MV_MODULE_GRAPHICS) ? &state->graphics : NULL;
}

static void
retire_early(MvContextComposition *state, MvContext *ctx, MvProcessId id)
{
    const MvPresentationHooks *hooks = state->presentation_hooks;
    void *commands = hooks ? hooks->detach(state, ctx, id) : NULL;
    malvado_graphics_retire(state->graphics, id);
    if (hooks) hooks->release(commands);
}

static void
retire_late(MvContextComposition *state, MvProcessId id)
{
    if (state->presentation_hooks) state->presentation_hooks->retire_late(state, id);
}

static MvResult
end_tick(MvContextComposition *state, MvContext *ctx, uint64_t tick)
{
    return malvado_graphics_advance(state->graphics, ctx, tick);
}

static int
retained_commands(MvContext *ctx, uint64_t *out)
{
    MvContextComposition *state = malvado_context_composition(ctx);
    if (!state || !state->presentation_hooks || !state->presentation_hooks->retained_commands || !out)
        return 0;
    *out = state->presentation_hooks->retained_commands(state);
    return 1;
}

static void
teardown(MvContextComposition *state)
{
    malvado_composition_stop(state);
    free(state);
}

static const MvContextLifecycle lifecycle = {
    .retire_early = retire_early,
    .retire_late = retire_late,
    .end_tick = end_tick,
    .teardown = teardown,
    .retained_commands = retained_commands,
};

MvContext *
malvado_composed_context_create(double rate, unsigned max_steps, const char *directory,
                               const MvModule *const *plan, size_t count)
{
    return malvado_composed_context_create_with_game_info(rate, max_steps,
        directory, NULL, plan, count);
}

MvContext *
malvado_composed_context_create_with_game_info(double rate, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvModule *const *plan, size_t count)
{
    MvContextComposition *state = calloc(1, sizeof(*state));
    if (!state) return NULL;
    if (malvado_composition_start(state, plan, count) != MV_OK) {
        free(state);
        return NULL;
    }
    MvContext *ctx = malvado_context_create_with_game_info(rate, max_steps,
        directory, game_info, &lifecycle, state);
    if (!ctx) teardown(state);
    return ctx;
}

MvContext *
mv_process_graphics_context_create_with_game_dir_and_info(double rate,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info)
{
    static const MvModule *const plan[] = {&malvado_graphics_module};
    return malvado_composed_context_create_with_game_info(rate, max_steps,
        directory, game_info, plan, 1);
}

MvContext *
mv_process_graphics_context_create_with_game_info(double rate,
    unsigned max_steps, const MvGameInfo *game_info)
{
    char *directory = malvado_path_launcher_directory();
    MvContext *ctx = mv_process_graphics_context_create_with_game_dir_and_info(
        rate, max_steps, directory, game_info);
    free(directory);
    return ctx;
}

MvContext *
mv_process_graphics_context_create_with_game_dir(double rate, unsigned max_steps,
                                                const char *directory)
{
    static const MvModule *const plan[] = {&malvado_graphics_module};
    return malvado_composed_context_create(rate, max_steps, directory, plan, 1);
}

MvContext *
mv_process_graphics_context_create(double rate, unsigned max_steps)
{
    char *directory = malvado_path_launcher_directory();
    MvGameInfo info;
    char *storage[3] = {NULL, NULL, NULL};
    MvContext *ctx = malvado_game_info_from_environment(&info, storage) ?
        mv_process_graphics_context_create_with_game_dir_and_info(rate, max_steps, directory, &info) : NULL;
    for (size_t i = 0; i < 3; ++i) free(storage[i]);
    free(directory);
    return ctx;
}
