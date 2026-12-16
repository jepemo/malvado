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
#include "malvado/storage.h"
#include <stdlib.h>

MvContext *malvado_context_create_with_launcher_defaults(double ticks_per_second,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info,
    const MvStorageConfig *config, MvStorageStatus *storage_status);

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

static void
destroy_context_storage(MvStorage *storage)
{
    mv_storage_destroy(storage);
}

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
    return mv_context_create_with_storage(ticks_per_second, max_steps,
        directory, game_info, NULL, NULL);
}

MvContext *
mv_context_create_with_storage(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvStorageConfig *config, MvStorageStatus *storage_status)
{
    if (storage_status) *storage_status = MV_STORAGE_UNCONFIGURED;
    const char *app_id = config ? config->app_id : (game_info ? game_info->id : NULL);
    if (config && mv_storage_validate_app_id(app_id) != MV_STORAGE_OK) {
        if (storage_status) *storage_status = MV_STORAGE_INVALID_IDENTITY;
        return NULL;
    }
    int fallback_id_valid = !config && app_id &&
        mv_storage_validate_app_id(app_id) == MV_STORAGE_OK;
    static const MvModule *const plan[] = {&malvado_graphics_module, &presentation_module};
    MvContext *ctx = malvado_composed_context_create_with_game_info(ticks_per_second,
        max_steps, directory, game_info, plan, 2);
    if (!ctx) return NULL;
    if (!config && !fallback_id_valid) return ctx;
    MvStorageConfig resolved = config ? *config : (MvStorageConfig){.app_id = app_id};
#if defined(__ANDROID__)
    /* This private value is installed only by the NativeActivity launcher
     * around game startup, then restored before the launcher returns. */
    if (!resolved.android_internal_base) {
        const char *internal_base = getenv("MALVADO_ANDROID_INTERNAL_DATA_PATH");
        if (internal_base && *internal_base) resolved.android_internal_base = internal_base;
    }
#endif
    MvStorage *storage = NULL;
    MvStorageStatus status = mv_storage_create(&resolved, &storage);
    if (storage_status) *storage_status = status;
    if (status != MV_STORAGE_OK) {
        /* A project ID only provides a default. Games that do not use storage
         * must still start when the platform has no usable data root. */
        if (!config) return ctx;
        mv_context_destroy(ctx);
        return NULL;
    }
    malvado_context_set_storage(ctx, storage, destroy_context_storage);
    return ctx;
}

MvContext *
malvado_context_create_with_launcher_defaults(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvStorageConfig *config, MvStorageStatus *storage_status)
{
    MvGameInfo launcher_info = {NULL, NULL, NULL};
    char *launcher_info_storage[3] = {NULL, NULL, NULL};
    char *launcher_directory = NULL;
    if (!malvado_game_info_from_environment(&launcher_info, launcher_info_storage)) return NULL;
    MvGameInfo merged_info = {
        game_info && game_info->name ? game_info->name : launcher_info.name,
        game_info && game_info->version ? game_info->version : launcher_info.version,
        game_info && game_info->id ? game_info->id : launcher_info.id,
    };
    if (!directory) {
        launcher_directory = malvado_path_launcher_directory();
        directory = launcher_directory;
    }
    MvContext *ctx = mv_context_create_with_storage(ticks_per_second, max_steps,
        directory, &merged_info, config, storage_status);
    for (size_t i = 0; i < 3; ++i) free(launcher_info_storage[i]);
    free(launcher_directory);
    return ctx;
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
