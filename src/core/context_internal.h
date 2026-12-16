/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_CONTEXT_INTERNAL_H
#define MALVADO_CONTEXT_INTERNAL_H
#include "malvado/malvado.h"
#include "game_info_text.h"
typedef struct MvStorage MvStorage;

#ifndef MALVADO_GAME_INFO_PACKET_MAX
#define MALVADO_GAME_INFO_PACKET_MAX 16384u
#endif

static inline int
malvado_game_info_validate(const MvGameInfo *info, size_t lengths[3])
{
    const char *fields[3] = {info ? info->name : NULL,
                             info ? info->version : NULL,
                             info ? info->id : NULL};
    size_t total = 0;
    for (size_t i = 0; i < 3; ++i) {
        lengths[i] = 0;
        if (!fields[i]) continue;
        while (lengths[i] <= MALVADO_GAME_INFO_FIELD_MAX && fields[i][lengths[i]])
            ++lengths[i];
        if (!malvado_game_info_text_valid(fields[i], lengths[i])) return 0;
        total += lengths[i];
    }
    /* Each UTF-8 byte is represented by two bytes in the launcher packet. */
    return total <= MALVADO_GAME_INFO_PACKET_MAX / 2;
}

typedef struct MvContextComposition MvContextComposition;

typedef struct {
    /* After mailbox cleanup, before the user destructor (also on shutdown). */
    void (*retire_early)(MvContextComposition *, MvContext *, MvProcessId);
    /* After owned resources on tick retirement; shutdown uses teardown instead. */
    void (*retire_late)(MvContextComposition *, MvProcessId);
    /* After compaction, while the scheduler is busy. Non-OK overrides the step result. */
    MvResult (*end_tick)(MvContextComposition *, MvContext *, uint64_t tick);
    /* After all user destructors and generic resource cleanup. Releases composition. */
    void (*teardown)(MvContextComposition *);
    /* Optional presentation gauge. Returns 1 when the scope is available. */
    int (*retained_commands)(MvContext *, uint64_t *);
} MvContextLifecycle;

/* Hooks may be NULL or omitted. The table must outlive the context. On failure
 * the caller still owns composition; on success teardown is responsible for it. */
MvContext *malvado_context_create(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvContextLifecycle *lifecycle, MvContextComposition *composition);
MvContext *malvado_context_create_with_game_info(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvContextLifecycle *lifecycle, MvContextComposition *composition);
void malvado_context_set_storage(MvContext *ctx, MvStorage *storage,
    void (*destroy)(MvStorage *));
int malvado_game_info_from_environment(MvGameInfo *info, char **storage);
MvContextComposition *malvado_context_composition(MvContext *ctx);
double malvado_context_rate(const MvContext *ctx);
int malvado_diagnostic_callback_process(MvContext *ctx, MvProcessId *process);
int malvado_context_diagnostic_level(const MvContext *ctx);
MvResult malvado_context_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level);
int malvado_monotonic_time_ms(uint64_t *milliseconds);
int malvado_monotonic_seconds(double *seconds);
typedef void (*MvDiagnosticSink)(const char *record, size_t length, void *user);
void malvado_diagnostic_backend_emit(MvDiagnosticLevel level,
    const void *bytes, size_t length, MvDiagnosticSink sink, void *user);
int malvado_context_retained_commands(MvContext *ctx, uint64_t *out);
#endif
