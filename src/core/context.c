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

#include "context_internal.h"
#include "clock.h"
#include "game_path.h"
#include "game_info_packet.h"
#include "process_manager.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

struct MvContext {
    MalvadoClock clock;
    uint64_t ticks;
    MvProcesses *processes;
    char *game_dir;
    char *assets_dir;
    char *game_info_storage;
    MvGameInfo game_info;
    MvStorage *storage;
    void (*storage_destroy)(MvStorage *);
    atomic_int diagnostic_level;
    atomic_uint_least32_t debug_flags;
    int (*retained_commands)(MvContext *, uint64_t *);
};

int
malvado_game_info_from_environment(MvGameInfo *info, char **storage)
{
    const char *packet = getenv("MALVADO_PROJECT_INFO");
    info->name = info->version = info->id = NULL;
    storage[0] = storage[1] = storage[2] = NULL;
    if (!packet || !*packet) return 1;
    size_t packet_length = 0;
    while (packet_length <= MALVADO_GAME_INFO_PACKET_MAX && packet[packet_length]) ++packet_length;
    if (packet_length > MALVADO_GAME_INFO_PACKET_MAX) return 0;
    MalvadoDecodedGameInfo decoded;
    char decoded_storage[MALVADO_GAME_INFO_PACKET_MAX / 2 + 3];
    if (!malvado_game_info_packet_decode(packet, packet_length, &decoded,
                                         decoded_storage, sizeof(decoded_storage))) return 0;
    const char *source[3] = {decoded.name, decoded.version, decoded.id};
    const char **target[3] = {&info->name, &info->version, &info->id};
    for (size_t i = 0; i < 3; ++i) {
        if (!source[i]) continue;
        size_t length = strlen(source[i]);
        storage[i] = malloc(length + 1);
        if (!storage[i]) goto allocation_failure;
        memcpy(storage[i], source[i], length + 1);
        *target[i] = storage[i];
    }
    return 1;
allocation_failure:
    for (size_t i = 0; i < 3; ++i) { free(storage[i]); storage[i] = NULL; }
    info->name = info->version = info->id = NULL;
    return 0;
}

MvContext *
malvado_context_create(double ticks_per_second, unsigned max_steps, const char *directory,
    const MvContextLifecycle *lifecycle, MvContextComposition *composition)
{
    return malvado_context_create_with_game_info(ticks_per_second, max_steps, directory,
        NULL, lifecycle, composition);
}

MvContext *
malvado_context_create_with_game_info(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvContextLifecycle *lifecycle, MvContextComposition *composition)
{
    size_t lengths[3];
    if (!malvado_game_info_validate(game_info, lengths)) return NULL;
    MvContext *ctx = malloc(sizeof(*ctx));
    if (!ctx)
        return NULL;
    if (!malvado_clock_init(&ctx->clock, ticks_per_second, max_steps)) {
        free(ctx);
        return NULL;
    }
    ctx->game_dir = directory ? malvado_path_absolute(directory) : malvado_path_executable_directory();
    if (!ctx->game_dir) {
        free(ctx);
        return NULL;
    }
    ctx->assets_dir = NULL;
    ctx->storage = NULL;
    ctx->storage_destroy = NULL;
    ctx->game_info_storage = NULL;
    ctx->game_info = (MvGameInfo){NULL, NULL, NULL};
    size_t info_size = 0;
    for (size_t i = 0; i < 3; ++i) info_size += lengths[i] + (lengths[i] != 0);
    if (info_size) {
        ctx->game_info_storage = malloc(info_size);
        if (!ctx->game_info_storage) {
            free(ctx->game_dir);
            free(ctx);
            return NULL;
        }
        const char *source[3] = {game_info->name, game_info->version, game_info->id};
        const char **target[3] = {&ctx->game_info.name, &ctx->game_info.version,
                                  &ctx->game_info.id};
        char *destination = ctx->game_info_storage;
        for (size_t i = 0; i < 3; ++i) {
            if (!lengths[i]) continue;
            *target[i] = destination;
            memcpy(destination, source[i], lengths[i] + 1);
            destination += lengths[i] + 1;
        }
    }
    ctx->ticks = 0;
    atomic_init(&ctx->diagnostic_level, MV_DIAG_INFO);
    atomic_init(&ctx->debug_flags, 0);
    ctx->retained_commands = lifecycle ? lifecycle->retained_commands : NULL;
    const char *assets_directory = getenv("MALVADO_ASSETS_DIR");
    if (assets_directory && *assets_directory &&
        mv_set_assets_dir(ctx, assets_directory) != MV_OK) {
        free(ctx->assets_dir);
        free(ctx->game_dir);
        free(ctx->game_info_storage);
        if (ctx->storage_destroy) ctx->storage_destroy(ctx->storage);
        free(ctx);
        return NULL;
    }
    ctx->processes = mv_processes_create(ctx, lifecycle, composition);
    if (!ctx->processes) {
        free(ctx->assets_dir);
        free(ctx->game_dir);
        free(ctx->game_info_storage);
        if (ctx->storage_destroy) ctx->storage_destroy(ctx->storage);
        free(ctx);
        return NULL;
    }
    return ctx;
}

void
mv_context_destroy(MvContext *ctx)
{
    if (ctx && mv_processes_can_destroy(ctx->processes)) {
        mv_processes_destroy(ctx->processes);
        free(ctx->assets_dir);
        free(ctx->game_dir);
        free(ctx->game_info_storage);
        if (ctx->storage_destroy) ctx->storage_destroy(ctx->storage);
        free(ctx);
    }
}

void
malvado_context_set_storage(MvContext *ctx, MvStorage *storage,
    void (*destroy)(MvStorage *))
{
    if (ctx) {
        if (ctx->storage_destroy) ctx->storage_destroy(ctx->storage);
        ctx->storage = storage;
        ctx->storage_destroy = destroy;
    }
}

MvStorage *
mv_context_storage(const MvContext *ctx)
{
    return ctx ? ctx->storage : NULL;
}

MvResult
mv_game_info(const MvContext *ctx, MvGameInfo *out)
{
    if (!ctx || !out) return MV_INVALID_ARGUMENT;
    *out = ctx->game_info;
    return MV_OK;
}

const char *
mv_context_game_dir(const MvContext *ctx)
{
    return ctx ? ctx->game_dir : NULL;
}

const char *
mv_get_assets_dir(const MvContext *ctx)
{
    return ctx && ctx->assets_dir ? ctx->assets_dir : mv_context_game_dir(ctx);
}

MvResult
mv_set_assets_dir(MvContext *ctx, const char *path)
{
    if (!ctx) return MV_INVALID_ARGUMENT;
    char *directory = NULL;
    if (path && strcmp(path, ".")) {
        size_t size;
        MvResult result = malvado_path_join(ctx->game_dir, path, NULL, 0, &size);
        if (result != MV_OK) return result;
        directory = malloc(size);
        if (!directory) return MV_OUT_OF_MEMORY;
        (void)malvado_path_join(ctx->game_dir, path, directory, size, NULL);
    }
    free(ctx->assets_dir);
    ctx->assets_dir = directory;
    return MV_OK;
}

MvResult
mv_resolve_asset_path(const MvContext *ctx, const char *path, char *out,
                      size_t capacity, size_t *required)
{
    if (!ctx) return MV_INVALID_ARGUMENT;
    return malvado_path_join(mv_get_assets_dir(ctx), path, out, capacity, required);
}

MvProcesses *mv_context_processes(MvContext *ctx) { return ctx ? ctx->processes : NULL; }

/* The configured simulation rate in hertz. Zero for no context; context
 * creation always validates a finite positive rate. */
double
malvado_context_rate(const MvContext *ctx)
{
    return ctx ? ctx->clock.rate : 0;
}

MvResult
mv_context_advance(MvContext *ctx, double elapsed_seconds, unsigned *steps)
{
    if (!ctx || !steps || !isfinite(elapsed_seconds) || elapsed_seconds < 0)
        return MV_INVALID_ARGUMENT;

    /* Compute on a copy so a failed operation never changes the context. */
    MalvadoClock clock = ctx->clock;
    unsigned count = malvado_clock_advance(&clock, elapsed_seconds);
    if (!isfinite(clock.remainder) || !isfinite(clock.dropped_seconds) ||
        UINT64_MAX - ctx->ticks < count)
        return MV_OVERFLOW;
    ctx->clock = clock;
    ctx->ticks += count;
    *steps = count;
    return MV_OK;
}

uint64_t
mv_context_ticks(const MvContext *ctx)
{
    return ctx ? ctx->ticks : 0;
}

double
mv_context_dropped_seconds(const MvContext *ctx)
{
    return ctx ? ctx->clock.dropped_seconds : 0;
}

int malvado_context_diagnostic_level(const MvContext *ctx)
{
    return ctx ? atomic_load_explicit(&ctx->diagnostic_level, memory_order_relaxed) : MV_DIAG_INFO;
}

MvResult
mv_debug_set(MvContext *ctx, uint32_t mask, uint32_t enabled)
{
    if (!ctx || (mask & ~((uint32_t)MV_DEBUG_ALL)) || (enabled & ~mask))
        return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    uint_least32_t current = atomic_load_explicit(&ctx->debug_flags, memory_order_relaxed);
    uint_least32_t updated;
    do {
        updated = (current & ~mask) | enabled;
    } while (!atomic_compare_exchange_weak_explicit(&ctx->debug_flags, &current, updated,
        memory_order_relaxed, memory_order_relaxed));
    return MV_OK;
}

MvResult
mv_debug_config(const MvContext *ctx, uint32_t *enabled)
{
    if (!ctx || !enabled) return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing((MvContext *)ctx)) return MV_BUSY;
    *enabled = (uint32_t)atomic_load_explicit(&ctx->debug_flags, memory_order_relaxed);
    return MV_OK;
}

MvResult malvado_context_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level)
{
    if (!ctx || level < MV_DIAG_TRACE || level > MV_DIAG_OFF) return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    atomic_store_explicit(&ctx->diagnostic_level, level, memory_order_relaxed);
    return MV_OK;
}

int
malvado_context_retained_commands(MvContext *ctx, uint64_t *out)
{
    if (!ctx || !out || !ctx->retained_commands) return 0;
    return ctx->retained_commands(ctx, out);
}
