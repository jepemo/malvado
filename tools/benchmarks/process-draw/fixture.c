/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \|/ _ \
 * | || || | (_| | | |_| | (_| | (_| | (_) |
 * |_||_||_|\__,_|\_|\__,_|\__,_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "process.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MV_ALLOCATION_PROBE
#include <malloc/malloc.h>
#else
#include <time.h>
#endif

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

#ifdef MV_ALLOCATION_PROBE
/* Only the core is compiled with the allocator names redirected. */
static size_t alloc_calls, requested_bytes, live_usable, peak_usable;

static void record_allocation(void *ptr, size_t requested, size_t old_usable)
{
    if (!ptr) return;
    const size_t usable = malloc_size(ptr);
    CHECK(usable >= requested && live_usable >= old_usable);
    ++alloc_calls;
    requested_bytes += requested;
    live_usable = live_usable - old_usable + usable;
    if (live_usable > peak_usable) peak_usable = live_usable;
}

void *mv_probe_malloc(size_t size)
{
    void *ptr = malloc(size);
    record_allocation(ptr, size, 0);
    return ptr;
}

void *mv_probe_calloc(size_t count, size_t size)
{
    void *ptr = calloc(count, size);
    record_allocation(ptr, count * size, 0);
    return ptr;
}

void *mv_probe_realloc(void *ptr, size_t size)
{
    /* No workload uses zero-size realloc, whose freeing rules vary. */
    CHECK(size != 0);
    const size_t old_usable = ptr ? malloc_size(ptr) : 0;
    void *replacement = realloc(ptr, size);
    record_allocation(replacement, size, old_usable);
    return replacement;
}

void mv_probe_free(void *ptr)
{
    if (ptr) {
        const size_t usable = malloc_size(ptr);
        CHECK(usable != 0 && live_usable >= usable);
        live_usable -= usable;
    }
    free(ptr);
}
#endif

enum { PROCESSES = 1024, FRAMES = 300, REPLACED = 128 };

typedef struct {
    size_t visited;
    uint64_t checksum;
} VisitState;

static MvStepResult step(MvContext *ctx, MvProcessId id, void *data)
{
    (void)ctx;
    (void)id;
    ++*(size_t *)data;
    return MV_STEP_YIELD;
}

#ifdef MV_ALLOCATION_PROBE
#define now_ns() UINT64_C(0)
#else
static uint64_t now_ns(void)
{
    struct timespec value;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &value) == 0);
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
}
#endif

static void check(MvResult actual)
{
    CHECK(actual == MV_OK);
}

static MvProcessRef spawn_process(MvContext *ctx, size_t *steps)
{
    MvProcessId id = 0;
    MvProcessRef ref;
    check(mv_process_spawn(ctx, 0, 0, step, NULL, steps, &id));
    check(mv_process_ref_create(ctx, id, &ref));
    return ref;
}

static void append_draws(MvContext *ctx, MvProcessRef ref, size_t slot)
{
    check(mv_process_draw_box(ctx, ref, (int)slot, 1, 2, 2, 1, (MvColor){1, 2, 3, 255}));
    check(mv_process_draw_box(ctx, ref, (int)slot + 3, 1, 2, 2, 1,
                              (MvColor){1, 2, 3, 255}));
}

static void visit_command(const MvStoredDraw *command, void *data)
{
    VisitState *state = data;
    ++state->visited;
    state->checksum += (unsigned)command->x;
}

static int is_churn(const char *workload)
{
    return strcmp(workload, "churn") == 0 || strcmp(workload, "dense-churn") == 0;
}

static int is_clear(const char *workload)
{
    return strcmp(workload, "clear-sparse") == 0 || strcmp(workload, "clear-dense") == 0;
}

static size_t stride_for(const char *workload)
{
    if (strcmp(workload, "dense") == 0 || strcmp(workload, "dense-churn") == 0 ||
        strcmp(workload, "clear-dense") == 0) return 1;
    if (strcmp(workload, "churn") == 0) return 4;
    return 64;
}

static void run(const char *workload)
{
    const int churn = is_churn(workload);
    const int clear = is_clear(workload);
    const size_t stride = stride_for(workload);
    size_t steps = 0, counted = 0;
    VisitState visits = {0};
    MvProcessRef refs[PROCESSES];
    MvContext *ctx = mv_context_create(60, 5);
    CHECK(ctx);

    uint64_t start = now_ns();
    for (size_t i = 0; i < PROCESSES; ++i) refs[i] = spawn_process(ctx, &steps);
#ifdef MV_ALLOCATION_PROBE
    const size_t worker_alloc_calls = alloc_calls;
    const size_t worker_usable = live_usable;
#endif
    for (size_t i = 0; i < PROCESSES; ++i) {
        if (i % stride == 0) append_draws(ctx, refs[i], i);
    }
    const uint64_t setup_ns = now_ns() - start;

    uint64_t tick_ns = 0, kill_ns = 0, spawn_ns = 0, update_ns = 0;
    uint64_t count_ns = 0, visit_ns = 0;
    for (size_t frame = 0; frame < FRAMES; ++frame) {
        const size_t first = frame * REPLACED % PROCESSES;
        if (churn) {
            start = now_ns();
            for (size_t i = first; i < first + REPLACED; ++i) {
                int killed = 0;
                check(mv_process_kill(ctx, refs[i], &killed));
                CHECK(killed == 1);
            }
            kill_ns += now_ns() - start;
        }
        start = now_ns();
        check(mv_process_tick(ctx));
        tick_ns += now_ns() - start;
        if (churn) {
            start = now_ns();
            for (size_t i = first; i < first + REPLACED; ++i) {
                refs[i] = spawn_process(ctx, &steps);
                if (i % stride == 0) append_draws(ctx, refs[i], i);
            }
            spawn_ns += now_ns() - start;
        }
        if (clear) {
            start = now_ns();
            const int populated = frame % 2 == 0;
            for (size_t i = 0; i < PROCESSES; ++i) {
                check(mv_process_draw_clear(ctx, refs[i]));
                if (populated && i % stride == 0) append_draws(ctx, refs[i], i);
            }
            update_ns += now_ns() - start;
        }
        for (size_t i = 0; i < PROCESSES; ++i) {
            size_t count = SIZE_MAX;
            start = now_ns();
            check(mv_process_draw_count(ctx, refs[i], &count));
            count_ns += now_ns() - start;
            counted += count;
            start = now_ns();
            check(malvado_process_draw_visit(ctx, refs[i], visit_command, &visits));
            visit_ns += now_ns() - start;
        }
    }

    size_t expected_draws = 0;
    if (clear) expected_draws = (FRAMES / 2) * PROCESSES / stride * 2;
    else expected_draws = FRAMES * PROCESSES / stride * 2;
    CHECK(steps == FRAMES * (PROCESSES - (churn ? REPLACED : 0)));
    CHECK(counted == expected_draws && visits.visited == expected_draws);
    CHECK(visits.checksum != 0 || expected_draws == 0);

#ifdef MV_ALLOCATION_PROBE
    (void)setup_ns;
    (void)tick_ns;
    (void)update_ns;
    (void)count_ns;
    (void)visit_ns;
    (void)kill_ns;
    (void)spawn_ns;
    const size_t retained_usable = live_usable;
    mv_context_destroy(ctx);
    CHECK(alloc_calls > 0 && live_usable == 0);
    printf("workload=%s frames=%d processes=%d stride=%zu alloc_calls=%zu"
           " requested_bytes=%zu peak_usable_bytes=%zu retained_usable_bytes=%zu"
           " post_destroy_usable_bytes=%zu worker_alloc_calls=%zu worker_usable_bytes=%zu"
           " steps=%zu counted=%zu visited=%zu checksum=%" PRIu64 "\n",
           workload, FRAMES, PROCESSES, stride, alloc_calls, requested_bytes,
            peak_usable, retained_usable, live_usable, worker_alloc_calls, worker_usable,
            steps, counted, visits.visited, visits.checksum);
#else
    printf("workload=%s frames=%d processes=%d stride=%zu setup_ns=%" PRIu64
           " tick_ns=%" PRIu64 " update_ns=%" PRIu64 " count_ns=%" PRIu64
           " visit_ns=%" PRIu64 " kill_ns=%" PRIu64 " spawn_ns=%" PRIu64
           " steps=%zu counted=%zu visited=%zu checksum=%" PRIu64 "\n",
           workload, FRAMES, PROCESSES, stride, setup_ns, tick_ns, update_ns,
           count_ns, visit_ns, kill_ns, spawn_ns, steps, counted, visits.visited,
           visits.checksum);
    mv_context_destroy(ctx);
#endif
}

int main(int argc, char **argv)
{
    static const char *const workloads[] = {
        "sparse", "dense", "churn", "dense-churn", "clear-sparse", "clear-dense"
    };
    CHECK(argc == 2);
    for (size_t i = 0; i < sizeof(workloads) / sizeof(workloads[0]); ++i) {
        if (strcmp(argv[1], workloads[i]) == 0) {
            run(argv[1]);
            return EXIT_SUCCESS;
        }
    }
    fprintf(stderr, "unknown workload: %s\n", argv[1]);
    return EXIT_FAILURE;
}
