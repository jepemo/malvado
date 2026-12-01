/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ___ | | _ _ ____  _  | | ___
 * | || || |/ _  | |/ | |___ \| | | |/ _ \
 * | || || ( ( | | |  \ ( (_| | |_| |
 * |_||_||_|\_||_|_|\_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_PROCESS_MANAGER_H
#define MALVADO_PROCESS_MANAGER_H
#include "context_internal.h"

typedef struct MvProcesses MvProcesses;

typedef struct {
    MvProcessRef ref;
    uint64_t type;
    MvProcessStatus status;
    double x, y, angle, scale;
} MvLiveProcess;

MvProcesses *mv_processes_create(MvContext *ctx, const MvContextLifecycle *lifecycle,
                                MvContextComposition *composition);
void mv_processes_destroy(MvProcesses *processes);
int mv_processes_can_destroy(const MvProcesses *processes);
MvProcesses *mv_context_processes(MvContext *ctx);
/* A dead process is available until cleanup or through the most recent tick. */
int mv_process_end_reason(MvContext *ctx, MvProcessId id, MvEndReason *reason);
/* Read the next ID without reserving it. The caller must not yield before spawn. */
MvResult mv_process_next_id(MvContext *ctx, MvProcessId *out);
/* Prepare the unpublished process through its property and graphics setters.
 * The callback must not reenter the scheduler or escape without returning.
 * On failure it must release any state it installed outside the manager. */
typedef MvResult (*MvProcessPrepare)(MvContext *ctx, MvProcessRef ref, void *draft);
MvResult malvado_process_spawn_prepared(MvContext *ctx, MvProcessId creator, MvProcessId owner,
                                      int64_t priority, MvProcessStep step, MvProcessDestroy destroy,
                                      void *user, MvProcessId *id, MvProcessPrepare prepare, void *draft);
MvResult malvado_process_resolve_live(MvContext *ctx, MvProcessRef reference,
                                      MvProcessId *out);
MvResult malvado_process_live_get(MvContext *ctx, MvProcessRef ref, MvLiveProcess *out);
MvResult malvado_process_position_set(MvContext *ctx, MvProcessRef ref, double x, double y);
/* Copy a live process in storage order. Start with cursor zero. */
int malvado_process_live_next(MvContext *ctx, size_t *cursor, MvLiveProcess *out);
uint64_t malvado_process_ticks(MvContext *ctx);
int malvado_process_is_closing(MvContext *ctx);
#endif
