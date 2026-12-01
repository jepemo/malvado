/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \|/ _ \
 * | || || | (_| | | |_| | (_| | (_| | (_) |
 * |_||_||_|\__,_|_|\____|\__,_|\__,_|\___/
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
#include <time.h>

/* Keep checks, including the calls they wrap, active under -DNDEBUG. */
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

size_t malvado_experiment_process_size(void);
size_t malvado_experiment_process_capacity(MvContext *ctx);
size_t malvado_experiment_draw_store_bytes(MvContext *ctx);

#ifdef MOD1_PROBE
size_t mod1_usable_bytes(MvContext *ctx);

static size_t alloc_calls, side_calls, live_blocks, fail_at;

static int fail_alloc(void)
{
    return fail_at && --fail_at == 0;
}

void *mod1_malloc(size_t size)
{
    void *ptr = fail_alloc() ? NULL : malloc(size);
    if (ptr) {
        ++alloc_calls;
        ++live_blocks;
    }
    return ptr;
}

void *mod1_calloc(size_t count, size_t size)
{
    void *ptr = fail_alloc() ? NULL : calloc(count, size);
    if (ptr) {
        ++alloc_calls;
        ++live_blocks;
    }
    return ptr;
}

void *mod1_realloc(void *ptr, size_t size)
{
    int fresh = ptr == NULL;
    CHECK(size != 0);
    void *result = fail_alloc() ? NULL : realloc(ptr, size);
    if (result) {
        ++alloc_calls;
        live_blocks += fresh;
    }
    return result;
}

void mod1_free(void *ptr)
{
    if (ptr) {
        CHECK(live_blocks > 0);
        --live_blocks;
    }
    free(ptr);
}

void *mod1_side_calloc(size_t count, size_t size)
{
    void *ptr = mod1_calloc(count, size);
    if (ptr) ++side_calls;
    return ptr;
}

void *mod1_side_realloc(void *ptr, size_t size)
{
    void *result = mod1_realloc(ptr, size);
    if (result) ++side_calls;
    return result;
}
#endif

static MvStepResult step(MvContext *ctx, MvProcessId id, void *data)
{
    (void)ctx;
    (void)id;
    if (data) ++*(size_t *)data;
    return MV_STEP_YIELD;
}

static MvProcessRef spawn(MvContext *ctx, MvProcessStep run, MvProcessDestroy destroy,
                          void *data)
{
    MvProcessId id;
    MvProcessRef ref;
    CHECK(mv_process_spawn(ctx, 0, 0, run, destroy, data, &id) == MV_OK);
    CHECK(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    return ref;
}

static void kill(MvContext *ctx, MvProcessRef ref)
{
    int killed = 0;
    CHECK(mv_process_kill(ctx, ref, &killed) == MV_OK && killed == 1);
}

typedef struct {
    int draws;
    int processes;
    int expected_draws;
} Cleanup;

typedef struct {
    Cleanup *owner;
    int calls;
} DrawCleanup;

static void draw_destroy(void *data)
{
    DrawCleanup *draw = data;
    Cleanup *state = draw->owner;
    CHECK(state->processes == 0);
    CHECK(++draw->calls == 1);
    CHECK(++state->draws <= state->expected_draws);
}

static void process_destroy(void *data)
{
    Cleanup *state = data;
    CHECK(state->draws == state->expected_draws);
    CHECK(++state->processes == 1);
}

static MvStoredDraw owned(DrawCleanup *draw, const char *text, int x)
{
    return (MvStoredDraw){.kind = MV_STORED_TEXT, .text = text, .x = x,
                         .data = draw, .destroy = draw_destroy};
}

static void check_text(const MvStoredDraw *command, void *data)
{
    int *next = data;
    CHECK(command->kind == MV_STORED_TEXT && command->x == *next);
    CHECK(strcmp(command->text, "copy") == 0);
    ++*next;
}

static void check_count(MvContext *ctx, MvProcessRef ref, size_t expected)
{
    size_t count = SIZE_MAX;
    CHECK(mv_process_draw_count(ctx, ref, &count) == MV_OK && count == expected);
}

static void rejected(MvContext *ctx, MvProcessRef ref, MvResult reason)
{
    Cleanup caller = {.expected_draws = 1};
    DrawCleanup draw = {.owner = &caller};
    size_t count = SIZE_MAX;
    int next = 0;
    CHECK(mv_process_draw_count(ctx, ref, &count) == reason && count == SIZE_MAX);
    CHECK(malvado_process_draw_visit(ctx, ref, check_text, &next) == reason && next == 0);
    CHECK(mv_process_draw_clear(ctx, ref) == reason);
    CHECK(malvado_process_draw_owned(ctx, ref, owned(&draw, "copy", 0)) == reason);
    CHECK(caller.draws == 0);
    draw_destroy(&draw);
}

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *data)
{
    (void)data;
    return step(ctx, id, NULL);
}

#ifdef MOD1_PROBE
static void failed_draw(MvContext *ctx, MvProcessRef ref, size_t allocation, size_t count)
{
    Cleanup caller = {.expected_draws = 1};
    DrawCleanup draw = {.owner = &caller};
    size_t before = live_blocks;
    fail_at = allocation;
    CHECK(malvado_process_draw_owned(ctx, ref, owned(&draw, "copy", 0)) == MV_OUT_OF_MEMORY);
    CHECK(fail_at == 0 && live_blocks == before && caller.draws == 0);
    check_count(ctx, ref, count);
    draw_destroy(&draw);
}

static void failure_fixture(const char *variant)
{
    MvContext *ctx = mv_context_create(60, 5);
    CHECK(ctx);
    MvProcessRef ref = spawn(ctx, idle, NULL, NULL);
    Cleanup retained = {.expected_draws = 1};
    DrawCleanup draw = {.owner = &retained};
    Cleanup spawn_caller = {0};
    int eager = strcmp(variant, "eager") == 0;
    CHECK(malvado_process_draw_owned(ctx, ref, owned(&draw, "copy", 0)) == MV_OK);
    failed_draw(ctx, ref, 1, 1); /* DrawNode */
    failed_draw(ctx, ref, 2, 1); /* text copy */
    int next = 0;
    CHECK(malvado_process_draw_visit(ctx, ref, check_text, &next) == MV_OK && next == 1);
    if (strcmp(variant, "lazy") == 0) {
        /* Fill the first side table, then fail growth after copying the text. */
        for (int i = 1; i < 8; ++i) {
            MvProcessRef filler = spawn(ctx, idle, NULL, NULL);
            CHECK(mv_process_draw_text(ctx, filler, "copy", 0, 0, 12, (MvColor){0}) == MV_OK);
        }
        MvProcessRef extra = spawn(ctx, idle, NULL, NULL);
        size_t bytes = malvado_experiment_draw_store_bytes(ctx);
        failed_draw(ctx, extra, 3, 0);
        CHECK(malvado_experiment_draw_store_bytes(ctx) == bytes);
        next = 0;
        CHECK(malvado_process_draw_visit(ctx, ref, check_text, &next) == MV_OK && next == 1);
        CHECK(mv_process_draw_text(ctx, extra, "copy", 0, 0, 12, (MvColor){0}) == MV_OK);
        check_count(ctx, extra, 1);
    } else if (eager) {
        MvProcessId id = 0;
        size_t before = live_blocks;
        fail_at = 2; /* genealogy succeeds, then eager DrawState fails */
        CHECK(mv_process_spawn(ctx, 0, 0, idle, process_destroy, &spawn_caller, &id) ==
              MV_OUT_OF_MEMORY);
        CHECK(fail_at == 0 && live_blocks == before && id == 0 && spawn_caller.processes == 0);
        MvProcessRef retry = spawn(ctx, idle, process_destroy, &spawn_caller);
        CHECK(retry.id == ref.id + 1);
    }
    mv_context_destroy(ctx);
    CHECK(retained.draws == 1 && live_blocks == 0);
    CHECK(spawn_caller.processes == eager);
}
#endif

static void correctness(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    MvContext *other = mv_context_create(60, 5);
    CHECK(ctx && other);
    Cleanup retire = {.expected_draws = 2}, keep = {.expected_draws = 3};
    Cleanup isolated = {.expected_draws = 1};
    DrawCleanup retiring[] = {{.owner = &retire}, {.owner = &retire}};
    DrawCleanup kept[] = {{.owner = &keep}, {.owner = &keep}, {.owner = &keep}};
    DrawCleanup isolated_draw = {.owner = &isolated};
    MvProcessRef a = spawn(ctx, idle, process_destroy, &retire);
    MvProcessRef b = spawn(ctx, idle, process_destroy, &keep);
    MvProcessRef twin = spawn(other, idle, process_destroy, &isolated);
    CHECK(a.id == twin.id);
    check_count(ctx, a, 0);
    int next = 0;
    CHECK(malvado_process_draw_visit(ctx, a, check_text, &next) == MV_OK && next == 0);
    CHECK(mv_process_draw_clear(ctx, a) == MV_OK);
    CHECK(malvado_process_draw_owned(other, twin, owned(&isolated_draw, "copy", 0)) == MV_OK);
    rejected(other, a, MV_INVALID_ARGUMENT);
    rejected(ctx, (MvProcessRef){0}, MV_INVALID_ARGUMENT);
    check_count(other, twin, 1);

    char text[] = "copy";
    for (int i = 0; i < 2; ++i) {
        CHECK(malvado_process_draw_owned(ctx, a, owned(&retiring[i], text, i)) == MV_OK);
        CHECK(malvado_process_draw_owned(ctx, b, owned(&kept[i], text, i)) == MV_OK);
    }
    text[0] = 'X';
    kill(ctx, a);
    CHECK(retire.draws == 0 && retire.processes == 0);
    rejected(ctx, a, MV_NOT_FOUND);
    CHECK(mv_process_tick(ctx) == MV_OK);
    CHECK(retire.draws == 2 && retire.processes == 1);
    rejected(ctx, a, MV_NOT_FOUND);

    /* b moved when a retired; its retained text and insertion order survive. */
    check_count(ctx, b, 2);
    CHECK(malvado_process_draw_visit(ctx, b, check_text, &next) == MV_OK && next == 2);
    CHECK(mv_process_draw_clear(ctx, b) == MV_OK);
    CHECK(keep.draws == 2 && keep.processes == 0);
    check_count(ctx, b, 0);
    CHECK(mv_process_draw_clear(ctx, b) == MV_OK && keep.draws == 2);
    CHECK(malvado_process_draw_owned(ctx, b, owned(&kept[2], "copy", 0)) == MV_OK);
    check_count(ctx, b, 1);
    mv_context_destroy(ctx);
    CHECK(retire.draws == 2 && retire.processes == 1 && keep.draws == 3 && keep.processes == 1);
    check_count(other, twin, 1);
    mv_context_destroy(other);
    CHECK(isolated.draws == 1 && isolated.processes == 1);
}

enum { PROCESSES = 1024, FRAMES = 300, REPLACED = 128 };

typedef struct {
    size_t commands;
    uint64_t checksum;
} Visits;

static void visit_box(const MvStoredDraw *command, void *data)
{
    Visits *visits = data;
    ++visits->commands;
    visits->checksum += (unsigned)command->x;
}

static MvProcessRef spawn_slot(MvContext *ctx, size_t *steps, size_t slot, size_t stride)
{
    MvProcessRef ref = spawn(ctx, step, NULL, steps);
    if (slot % stride == 0) {
        for (int i = 1; i <= 2; ++i) {
            CHECK(mv_process_draw_box(ctx, ref, i, 0, 2, 2, 1, (MvColor){0}) == MV_OK);
        }
    }
    return ref;
}

static uint64_t now(void)
{
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
}

static void benchmark(const char *workload)
{
    int churn = strcmp(workload, "churn") == 0;
    size_t stride = churn ? 4 : strcmp(workload, "dense") == 0 ? 1 : 64;
    size_t steps = 0, counts = 0, queries = 0;
    Visits visits = {0};
    MvProcessRef refs[PROCESSES];
    MvContext *ctx = mv_context_create(60, 5);
    CHECK(ctx);

    uint64_t start = now();
    for (size_t i = 0; i < PROCESSES; ++i) refs[i] = spawn_slot(ctx, &steps, i, stride);
    uint64_t setup_ns = now() - start;
    uint64_t kill_ns = 0, spawn_ns = 0, tick_ns = 0, draw_ns = 0;
    for (size_t frame = 0; frame < FRAMES; ++frame) {
        size_t first = frame * REPLACED % PROCESSES;
        if (churn) {
            start = now();
            for (size_t i = first; i < first + REPLACED; ++i) kill(ctx, refs[i]);
            kill_ns += now() - start;
        }
        start = now();
        CHECK(mv_process_tick(ctx) == MV_OK);
        tick_ns += now() - start;
        if (churn) {
            start = now();
            for (size_t i = first; i < first + REPLACED; ++i) refs[i] = spawn_slot(ctx, &steps, i, stride);
            spawn_ns += now() - start;
        }
        start = now();
        for (size_t i = 0; i < PROCESSES; ++i) {
            size_t count;
            CHECK(mv_process_draw_count(ctx, refs[i], &count) == MV_OK);
            CHECK(malvado_process_draw_visit(ctx, refs[i], visit_box, &visits) == MV_OK);
            ++queries;
            counts += count;
        }
        draw_ns += now() - start;
    }
    size_t expected_drawers = FRAMES * PROCESSES / stride;
    CHECK(steps == FRAMES * (PROCESSES - (churn ? REPLACED : 0)));
    CHECK(counts == 2 * expected_drawers && visits.commands == counts);
    CHECK(visits.checksum == 3 * expected_drawers);
    size_t process = malvado_experiment_process_size();
    size_t capacity = malvado_experiment_process_capacity(ctx);
    size_t side = malvado_experiment_draw_store_bytes(ctx);
    printf("process=%zu capacity=%zu items=%zu side=%zu total=%zu steps=%zu queries=%zu"
           " counted=%zu visited=%zu checksum=%" PRIu64 " spawned=%d killed=%d ticks=%d"
           " setup_ns=%" PRIu64 " tick_ns=%" PRIu64 " draw_ns=%" PRIu64
           " kill_ns=%" PRIu64 " spawn_ns=%" PRIu64,
           process, capacity, process * capacity, side, process * capacity + side,
           steps, queries, counts, visits.commands, visits.checksum,
           PROCESSES + (churn ? FRAMES * REPLACED : 0), churn ? FRAMES * REPLACED : 0, FRAMES,
           setup_ns, tick_ns, draw_ns, kill_ns, spawn_ns);
#ifdef MOD1_PROBE
    printf(" usable=%zu allocations=%zu side_allocations=%zu", mod1_usable_bytes(ctx),
           alloc_calls, side_calls);
#endif
    mv_context_destroy(ctx);
#ifdef MOD1_PROBE
    CHECK(live_blocks == 0);
#endif
    puts("");
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "check") == 0) {
        correctness();
#ifdef MOD1_PROBE
        CHECK(live_blocks == 0);
        failure_fixture(argv[2]);
#endif
        puts("retained draw checks passed");
        return EXIT_SUCCESS;
    }
    CHECK(argc == 2 && (strcmp(argv[1], "sparse") == 0 || strcmp(argv[1], "dense") == 0 ||
                        strcmp(argv[1], "churn") == 0));
    benchmark(argv[1]);
    return EXIT_SUCCESS;
}
