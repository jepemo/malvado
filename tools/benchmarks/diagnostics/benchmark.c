/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include <malvado/malvado.h>
#include <malvado/process.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { ACTORS = 128, TICKS = 2000 };

typedef struct {
    MvContext *context;
    int filtered_logs;
    volatile int record_level;
    volatile int threshold;
} Workload;

static MvStepResult
actor_step(MvContext *context, MvProcessId id, void *data)
{
    Workload *workload = data;
    (void)id;
    if (workload->filtered_logs) {
#ifdef MV_BENCH_DIAGNOSTICS
        (void)mv_diagnostic_log(context, MV_DIAG_INFO, MV_DIAG_ORIGIN_HOST,
                                "benchmark filtered record", 25);
#else
        /* Match a caller-side severity filter where the old SDK has no logger. */
        if (workload->record_level >= workload->threshold)
            (void)fputs("benchmark filtered record", stderr);
#endif
    }
    return MV_STEP_YIELD;
}

static void
destroy_resource(void *data)
{
    free(data);
}

static uint64_t
now_ns(void)
{
    struct timespec value;
    if (timespec_get(&value, TIME_UTC) != TIME_UTC) return 0;
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
}

static int
run(int filtered_logs, uint64_t *elapsed_ns)
{
    const uint64_t started = now_ns();
    MvContext *context = mv_context_create(60.0, 5);
    if (!context) return 0;
    Workload workload = {.context = context, .filtered_logs = filtered_logs,
                         .record_level = 2, .threshold = 3};
#ifdef MV_BENCH_DIAGNOSTICS
    if (mv_diagnostic_set_level(context, MV_DIAG_WARN) != MV_OK) {
        mv_context_destroy(context);
        return 0;
    }
#endif

    for (int i = 0; i < ACTORS; ++i) {
        MvProcessId id;
        MvProcessRef ref;
        MvResource *resource;
        void *payload = malloc(64);
        if (!payload || mv_process_spawn(context, 0, 0, actor_step, NULL,
                                         &workload, &id) != MV_OK ||
            mv_process_ref_create(context, id, &ref) != MV_OK ||
            mv_resource_create(context, &ref, payload, destroy_resource,
                               &resource) != MV_OK) {
            free(payload);
            mv_context_destroy(context);
            return 0;
        }
        for (int message = 0; message < 4; ++message) {
            MvMessage queued = {.type = MV_MESSAGE_INTEGER,
                                .value.integer = message};
            if (mv_process_send(context, id, &queued) != MV_OK) {
                mv_context_destroy(context);
                return 0;
            }
        }
    }
    for (int tick = 0; tick < TICKS; ++tick) {
        if (mv_process_tick(context) != MV_OK) {
            mv_context_destroy(context);
            return 0;
        }
    }
#ifdef MV_BENCH_DIAGNOSTICS
    MvDiagnosticSnapshot snapshot = {.size = sizeof(snapshot), .version = 1};
    if (mv_diagnostic_snapshot(context, &snapshot) != MV_OK ||
        snapshot.live_processes != ACTORS || snapshot.queued_messages != ACTORS * 4) {
        mv_context_destroy(context);
        return 0;
    }
#endif
    mv_context_destroy(context);
    *elapsed_ns = now_ns() - started;
    return 1;
}

int
main(int argc, char **argv)
{
    if (argc != 2 || (argv[1][0] != 'w' && argv[1][0] != 'f')) {
        fprintf(stderr, "usage: %s workload|filtered\n", argv[0]);
        return 2;
    }
    uint64_t duration;
    if (!run(argv[1][0] == 'f', &duration)) {
        fputs("benchmark workload failed\n", stderr);
        return 1;
    }
    printf("actors=%d ticks=%d ns=%" PRIu64 "\n", ACTORS, TICKS, duration);
    return 0;
}
