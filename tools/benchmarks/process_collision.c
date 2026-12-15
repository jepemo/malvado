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
#include "malvado/collision.h"
#include <stdio.h>
#include <time.h>

enum { PROCESSES = 1000, QUERIES = 1000 };

static MvStepResult
idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static double
milliseconds(clock_t start, clock_t end)
{
    return (double)(end - start) * 1000.0 / CLOCKS_PER_SEC;
}

static int
spatial_queries(MvContext *ctx, MvCollisionShape shape)
{
    MvCollisionWorld *world = mv_collision_world_create();
    if (!world) return 0;
    size_t ids[PROCESSES];
    int ok = 0;
    for (int i = 0; i < PROCESSES; ++i)
        if (!mv_collision_world_add_rect(world, (MvRect){i * 16.0 - 2, -2, 4, 4}, &ids[i]))
            goto done;
    const int iterations = 1000;
    clock_t start = clock();
    for (int i = 0; i < iterations; ++i) {
        double x = (i % PROCESSES) * 16.0;
        MvCollisionRayHit hit;
        MvProcessRef process;
        if (mv_collision_world_raycast(world, (MvCollisionPoint){x - 5, 0},
                                      (MvCollisionPoint){x + 5, 0}, &hit) != 1 ||
            hit.id != ids[i % PROCESSES] ||
            mv_process_raycast(ctx, (MvCollisionPoint){x - 5, 0}, (MvCollisionPoint){x + 5, 0},
                               (MvCollisionFilter){0}, &process, &hit) != MV_OK)
            goto done;
    }
    clock_t rays = clock();
    for (int i = 0; i < iterations; ++i) {
        size_t id, total;
        MvProcessRef process;
        MvCollisionTransform at = {(i % PROCESSES) * 16.0, 0, 0, 1};
        if (mv_collision_world_overlap_all(world, shape, at, &id, 1, &total) != MV_OK ||
            total != 1 || id != ids[i % PROCESSES] ||
            mv_process_query(ctx, shape, at, (MvCollisionFilter){0}, &process, 1, &total) != MV_OK || total != 1)
            goto done;
    }
    clock_t areas = clock();
    for (int i = 0; i < iterations; ++i) {
        size_t j = (size_t)i % PROCESSES;
        if (mv_collision_world_remove_rect(world, ids[j]) != 1 ||
            !mv_collision_world_add_rect(world, (MvRect){-20, -2, 4, 4}, &ids[j]) ||
            mv_collision_world_update_rect(world, ids[j], (MvRect){j * 16.0 - 2, -2, 4, 4}) != 1)
            goto done;
    }
    clock_t edits = clock();
    if (start == (clock_t)-1 || rays == (clock_t)-1 || areas == (clock_t)-1 || edits == (clock_t)-1)
        goto done;
    printf("spatial candidates=%d iterations=%d world+process_rays_ms=%.3f world+process_areas_ms=%.3f edits_ms=%.3f\n",
           PROCESSES, iterations, milliseconds(start, rays), milliseconds(rays, areas),
           milliseconds(areas, edits));
    ok = 1;
done:
    mv_collision_world_destroy(world);
    return ok;
}

int
main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    MvProcessRef refs[PROCESSES];
    MvCollisionShape shape = {.kind = MV_COLLISION_CIRCLE, .radius = 2};
    if (!ctx) return 1;
    for (int i = 0; i < PROCESSES; ++i) {
        MvProcessId id;
        if (mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) != MV_OK ||
            mv_process_ref_create(ctx, id, &refs[i]) != MV_OK ||
            mv_process_collider_set(ctx, refs[i], shape, (MvCollisionTransform){i * 16.0, 0, 0, 1}) != MV_OK)
            return 1;
    }
    if (!spatial_queries(ctx, shape)) {
        mv_context_destroy(ctx);
        return 1;
    }
    clock_t start = clock();
    for (int i = 0; i < QUERIES; ++i) {
        MvProcessRef hit;
        if (mv_process_collider_first(ctx, refs[i % PROCESSES], 0, &hit) != MV_OK || hit.id)
            return 1;
    }
    clock_t misses = clock();
    for (int i = 0; i < PROCESSES; ++i)
        if (mv_process_collider_set(ctx, refs[i], shape, (MvCollisionTransform){0, 0, 0, 1}) != MV_OK)
            return 1;
    clock_t updates = clock();
    for (int i = 0; i < QUERIES; ++i) {
        MvProcessRef hit;
        if (mv_process_collider_first(ctx, refs[i % PROCESSES], 0, &hit) != MV_OK || !hit.id)
            return 1;
    }
    clock_t hits = clock();
    if (start == (clock_t)-1 || misses == (clock_t)-1 || updates == (clock_t)-1 || hits == (clock_t)-1)
        return 1;
    printf("processes=%d queries=%d misses_ms=%.3f updates_ms=%.3f hits_ms=%.3f\n",
           PROCESSES, QUERIES, milliseconds(start, misses), milliseconds(misses, updates),
           milliseconds(updates, hits));
    mv_context_destroy(ctx);
    return 0;
}
