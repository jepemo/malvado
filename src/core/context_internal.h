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
MvContextComposition *malvado_context_composition(MvContext *ctx);
int malvado_diagnostic_callback_process(MvContext *ctx, MvProcessId *process);
int malvado_context_diagnostic_level(const MvContext *ctx);
MvResult malvado_context_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level);
int malvado_monotonic_time_ms(uint64_t *milliseconds);
typedef void (*MvDiagnosticSink)(const char *record, size_t length, void *user);
void malvado_diagnostic_backend_emit(MvDiagnosticLevel level,
    const void *bytes, size_t length, MvDiagnosticSink sink, void *user);
int malvado_context_retained_commands(MvContext *ctx, uint64_t *out);
#endif
