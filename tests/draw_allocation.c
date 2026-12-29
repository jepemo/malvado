/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ___ | | _ _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |  \ ( (_| | |_| |
 * |_||_||_|\_||_|_|\_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "draw_service.h"
#include "process_manager.h"
#include <assert.h>
#include <stdlib.h>

static long fail_at = -1;
static long live; /* Blocks from the replaced allocators. */

static int
should_fail(void)
{
    if (fail_at < 0) return 0;
    return --fail_at == 0;
}

void *test_draw_malloc(size_t size)
{
    void *pointer = should_fail() ? NULL : malloc(size);
    live += pointer != NULL;
    return pointer;
}

void *test_draw_calloc(size_t count, size_t size)
{
    void *pointer = should_fail() ? NULL : calloc(count, size);
    live += pointer != NULL;
    return pointer;
}

void *test_draw_realloc(void *pointer, size_t size)
{
    return should_fail() ? NULL : realloc(pointer, size);
}

void test_draw_free(void *pointer)
{
    live -= pointer != NULL;
    free(pointer);
}

static MvStepResult
idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static void
destroy_owned(void *data)
{
    ++*(int *)data;
}

/* A shape allocates its mesh, the node, the service and its table. */
static void
vector_failures(void)
{
    MvContext *ctx = mv_context_create(60, 4);
    MvProcessId id;
    MvProcessRef ref;
    size_t count;
    const MvDrawPoint points[] = {{0, 0}, {9, 0}, {9, 9}};
    const MvColor color = {1, 2, 3, 4};
    assert(ctx);
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    for (long at = 1; at <= 4; ++at) {
        fail_at = at;
        assert(mv_process_draw_polygon(ctx, ref, points, 3, 1, 1, color) == MV_OUT_OF_MEMORY);
        assert(fail_at == 0 && live == 0);
        assert(mv_process_draw_count(ctx, ref, &count) == MV_OK && count == 0);
    }
    fail_at = -1;
    assert(mv_process_draw_polygon(ctx, ref, points, 3, 1, 1, color) == MV_OK);
    long before = live;
    for (long at = 1; at <= 2; ++at) {
        fail_at = at;
        assert(mv_process_draw_bezier(ctx, ref, points, 3, 2, color) == MV_OUT_OF_MEMORY);
        assert(fail_at == 0 && live == before);
        assert(mv_process_draw_count(ctx, ref, &count) == MV_OK && count == 1);
    }
    fail_at = -1;
    mv_context_destroy(ctx);
    assert(live == 0);
}

int
main(void)
{
    vector_failures();
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    MvProcessId ids[5];
    MvProcessRef refs[5];
    for (size_t i = 0; i < 5; ++i) {
        assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &ids[i]) == MV_OK);
        assert(mv_process_ref_create(ctx, ids[i], &refs[i]) == MV_OK);
    }

    MvDrawService **slot = malvado_process_draw_service_slot(ctx);
    assert(slot && !*slot);
    int releases = 0;
    MvStoredDraw command = {.kind = MV_STORED_CUSTOM, .data = &releases,
                            .destroy = destroy_owned};
    const long initial_failures[] = {1, 2, 3, 4};
    for (size_t i = 0; i < sizeof(initial_failures) / sizeof(initial_failures[0]); ++i) {
        MvStoredDraw attempted = command;
        if (initial_failures[i] == 2 || initial_failures[i] == 3 || initial_failures[i] == 4)
            attempted.text = "owned text";
        fail_at = initial_failures[i];
        assert(malvado_process_draw_owned(ctx, refs[0], attempted) == MV_OUT_OF_MEMORY);
        fail_at = -1;
        assert(!*slot && releases == 0);
        size_t count = 99;
        assert(mv_process_draw_count(ctx, refs[0], &count) == MV_OK && count == 0);
    }

    for (size_t i = 0; i < 4; ++i)
        assert(malvado_process_draw_owned(ctx, refs[i], command) == MV_OK);
    MvDrawService *service = *slot;
    assert(service);
    fail_at = 2; /* The node allocation succeeds; growing the full table fails. */
    assert(malvado_process_draw_owned(ctx, refs[4], command) == MV_OUT_OF_MEMORY);
    fail_at = -1;
    assert(*slot == service && releases == 0);
    for (size_t i = 0; i < 4; ++i) {
        size_t count = 0;
        assert(mv_process_draw_count(ctx, refs[i], &count) == MV_OK && count == 1);
    }
    size_t count = 99;
    assert(mv_process_draw_count(ctx, refs[4], &count) == MV_OK && count == 0);
    assert(malvado_process_draw_owned(ctx, refs[4], command) == MV_OK);
    mv_context_destroy(ctx);
    assert(releases == 5);
    return 0;
}
