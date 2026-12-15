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

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <string.h>
#include "malvado/collision.h"

static MvStepResult
idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

int
main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    MvContext *other = mv_context_create(60, 5);
    assert(ctx && other);
    MvProcessId ids[4];
    MvProcessRef refs[4];
    for (int i = 0; i < 4; ++i) {
        assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &ids[i]) == MV_OK);
        assert(mv_process_ref_create(ctx, ids[i], &refs[i]) == MV_OK);
    }
    assert(mv_process_set_type(ctx, ids[1], 1) == MV_OK);
    assert(mv_process_set_type(ctx, ids[2], 1) == MV_OK);
    assert(mv_process_set_type(ctx, ids[3], 2) == MV_OK);
    MvCollisionShape circle = {.kind = MV_COLLISION_CIRCLE, .radius = 2};
    MvCollisionTransform position = {0, 0, 0, 1};
    for (int i = 0; i < 4; ++i)
        assert(mv_process_collider_set(ctx, refs[i], circle, position) == MV_OK);
    MvProcessRef out[3];
    size_t count = 99;
    assert(mv_process_collider_find(ctx, refs[0], 1, out, 1, &count) == MV_OK);
    assert(count == 2 && out[0].id == ids[1]);
    MvProcessRef first;
    assert(mv_process_collider_first(ctx, refs[0], 1, &first) == MV_OK && first.id == ids[1]);
    size_t spatial_count = 0;
    MvProcessRef spatial_hits[4];
    MvCollisionFilter filter = {.type = 1};
    assert(mv_process_query(ctx, circle, position, filter, spatial_hits, 1, &spatial_count) == MV_OK);
    assert(spatial_count == 2 && spatial_hits[0].id == ids[1]);
    filter.exclude = refs[1];
    assert(mv_process_query(ctx, circle, position, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 1 && spatial_hits[0].id == ids[2]);
    MvCollisionFilter invalid_filter = {.exclude = refs[0]};
    invalid_filter.exclude.runtime.low++;
    spatial_count = 91;
    spatial_hits[0] = refs[3];
    assert(mv_process_query(ctx, circle, position, invalid_filter, spatial_hits, 4, &spatial_count) == MV_INVALID_ARGUMENT);
    assert(spatial_count == 91 && spatial_hits[0].id == ids[3]);
    invalid_filter = (MvCollisionFilter){.exclude = {.runtime = {1, 0, 0}, .id = 0}};
    assert(mv_process_query(ctx, circle, position, invalid_filter, spatial_hits, 4, &spatial_count) == MV_INVALID_ARGUMENT);
    assert(spatial_count == 91 && spatial_hits[0].id == ids[3]);
    filter = (MvCollisionFilter){.type = 1};
    assert(mv_process_query(ctx, circle, (MvCollisionTransform){100, 100, 0, 1}, filter,
                            spatial_hits, 4, &spatial_count) == MV_OK && spatial_count == 0);
    MvCollisionRayHit ray_hit = {0};
    filter = (MvCollisionFilter){.type = 1, .exclude = refs[0]};
    assert(mv_process_raycast(ctx,
                              (MvCollisionPoint){-5, 0}, (MvCollisionPoint){5, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_OK);
    assert(spatial_hits[0].id == ids[1] && ray_hit.hit && ray_hit.normal_x == -1 && ray_hit.distance == 3);
    /* Ray results are nearest-first, unlike overlap lists which use creation order. */
    assert(mv_process_collider_set(ctx, refs[1], circle,
                                   (MvCollisionTransform){2, 0, 0, 1}) == MV_OK);
    assert(mv_process_collider_set(ctx, refs[2], circle,
                                   (MvCollisionTransform){0, 0, 0, 1}) == MV_OK);
    assert(mv_process_query(ctx, circle, position, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 2 && spatial_hits[0].id == ids[1] && spatial_hits[1].id == ids[2]);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){-5, 0}, (MvCollisionPoint){8, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_OK);
    assert(spatial_hits[0].id == ids[2] && ray_hit.distance == 3);
    assert(mv_process_collider_set(ctx, refs[1], circle, position) == MV_OK);
    assert(mv_process_collider_set(ctx, refs[2], circle, position) == MV_OK);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){-2, 0}, (MvCollisionPoint){-3, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_OK);
    assert(spatial_hits[0].id == ids[1] && ray_hit.fraction == 0 && ray_hit.normal_x == -1);
    unsigned char ray_before[sizeof(ray_hit)], process_before[sizeof(spatial_hits[0])];
    memcpy(ray_before, &ray_hit, sizeof(ray_hit));
    memcpy(process_before, &spatial_hits[0], sizeof(spatial_hits[0]));
    assert(mv_process_raycast(ctx, (MvCollisionPoint){-5, 5}, (MvCollisionPoint){5, 5},
                              filter, &spatial_hits[0], &ray_hit) == MV_NOT_FOUND);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){0, 0}, (MvCollisionPoint){0, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_INVALID_ARGUMENT);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){-1e100, 0}, (MvCollisionPoint){1e100, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_INVALID_ARGUMENT);
    assert(memcmp(&ray_hit, ray_before, sizeof(ray_hit)) == 0);
    assert(memcmp(&spatial_hits[0], process_before, sizeof(spatial_hits[0])) == 0);
    first = refs[0];
    assert(mv_process_collider_first(other, refs[0], 1, &first) == MV_INVALID_ARGUMENT);
    assert(first.id == ids[0]);
    assert(mv_process_collider_first(ctx, refs[0], 1, &first) == MV_OK && first.id == ids[1]);
    MvProcessInfo info;
    assert(mv_process_info(ctx, first, &info) == MV_OK && info.id == ids[1] && info.type == 1);
    memset(&info, 0x5a, sizeof(info));
    unsigned char before[sizeof(info)];
    memcpy(before, &info, sizeof(info));
    assert(mv_process_info(NULL, first, &info) == MV_INVALID_ARGUMENT);
    assert(mv_process_info(ctx, first, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_info(other, first, &info) == MV_INVALID_ARGUMENT);
    MvProcessRef future = first;
    future.id = UINT64_MAX;
    assert(mv_process_info(ctx, future, &info) == MV_NOT_FOUND);
    assert(memcmp(&info, before, sizeof(info)) == 0);
    int hit = 99;
    assert(mv_process_collider_test(ctx, refs[0], refs[0], &hit) == MV_OK && !hit);
    assert(mv_process_collider_test(ctx, refs[0], refs[1], &hit) == MV_OK && hit);
    assert(mv_process_signal(ctx, ids[1], MV_SIGNAL_SLEEP, 0) == MV_OK);
    assert(mv_process_signal(ctx, ids[2], MV_SIGNAL_FREEZE, 0) == MV_OK);
    assert(mv_process_query(ctx, circle, position, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 2);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){-5, 0}, (MvCollisionPoint){5, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_OK);
    assert(spatial_hits[0].id == ids[1]);
    assert(mv_process_collider_find(ctx, refs[0], 0, out, 3, &count) == MV_OK && count == 3);
    assert(out[0].id == ids[1] && out[1].id == ids[2] && out[2].id == ids[3]);
    assert(mv_process_collider_set(ctx, refs[1], circle, (MvCollisionTransform){4, 0, 0, 1}) == MV_OK);
    assert(mv_process_collider_test(ctx, refs[0], refs[1], &hit) == MV_OK && !hit);
    assert(mv_process_collider_set(ctx, refs[1], circle, (MvCollisionTransform){NAN, 0, 0, 1}) == MV_INVALID_ARGUMENT);
    assert(mv_process_collider_test(ctx, refs[0], refs[1], &hit) == MV_OK && !hit);
    /* Cached bounds follow rotation, offset and scale, including failed updates. */
    MvCollisionShape offset_rect = {.kind = MV_COLLISION_RECT, .width = 4,
                                    .height = 2, .offset_x = 10};
    assert(mv_process_collider_set(ctx, refs[1], offset_rect,
                                   (MvCollisionTransform){0, -20, 90, 2}) == MV_OK);
    assert(mv_process_collider_first(ctx, refs[0], 1, &first) == MV_OK && first.id == ids[1]);
    assert(mv_process_collider_set(ctx, refs[1], offset_rect,
                                   (MvCollisionTransform){0, -20, 0, 2}) == MV_OK);
    assert(mv_process_collider_first(ctx, refs[0], 1, &first) == MV_OK && first.id == ids[2]);
    assert(mv_process_collider_set(ctx, refs[1], offset_rect,
                                   (MvCollisionTransform){NAN, 0, 0, 1}) == MV_INVALID_ARGUMENT);
    assert(mv_process_collider_first(ctx, refs[0], 1, &first) == MV_OK && first.id == ids[2]);
    assert(mv_process_collider_clear(ctx, refs[2]) == MV_OK);
    assert(mv_process_collider_clear(ctx, refs[2]) == MV_OK);
    assert(mv_process_collider_bind(ctx, refs[1], &circle) == MV_OK);
    assert(mv_process_set_position(ctx, refs[1], 10, 0) == MV_OK);
    MvCollisionTransform moved = {10, 0, 0, 1};
    assert(mv_process_query(ctx, circle, moved, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 1 && spatial_hits[0].id == ids[1]);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){5, 0}, (MvCollisionPoint){15, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_OK);
    assert(spatial_hits[0].id == ids[1] && ray_hit.distance == 3);
    assert(mv_process_set_scale(ctx, refs[1], 0) == MV_OK);
    assert(mv_process_query(ctx, circle, moved, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 0);
    assert(mv_process_raycast(ctx, (MvCollisionPoint){5, 0}, (MvCollisionPoint){15, 0},
                              filter, &spatial_hits[0], &ray_hit) == MV_NOT_FOUND);
    assert(mv_process_collider_find(ctx, refs[0], 0, out, 3, &count) == MV_OK && count == 1 && out[0].id == ids[3]);
    assert(mv_process_collider_set(other, refs[0], circle, position) == MV_INVALID_ARGUMENT);
    int killed;
    assert(mv_process_kill(ctx, refs[3], &killed) == MV_OK && killed);
    filter = (MvCollisionFilter){.exclude = refs[3]};
    assert(mv_process_query(ctx, circle, position, filter, spatial_hits, 4, &spatial_count) == MV_OK);
    assert(spatial_count == 1 && spatial_hits[0].id == ids[0]);
    assert(mv_process_info(ctx, refs[3], &info) == MV_NOT_FOUND);
    assert(memcmp(&info, before, sizeof(info)) == 0);
    assert(mv_process_collider_find(ctx, refs[0], 0, out, 3, &count) == MV_OK && count == 0);
    assert(mv_process_collider_first(ctx, refs[0], 0, &first) == MV_OK && first.id == 0);
    hit = 99;
    assert(mv_process_collider_test(ctx, refs[0], refs[3], &hit) == MV_NOT_FOUND && hit == 99);
    assert(mv_process_collider_clear(ctx, refs[3]) == MV_NOT_FOUND);
    assert(mv_process_collider_clear(ctx, refs[0]) == MV_OK);
    assert(mv_process_collider_find(ctx, refs[0], 0, out, 3, &count) == MV_OK && count == 0);
    assert(mv_process_collider_set(ctx, refs[0], circle, position) == MV_OK);
    unsigned steps;
    assert(mv_context_advance(ctx, 1.0 / 60.0, &steps) == MV_OK);
    MvProcessId replacement;
    MvProcessRef replacement_ref;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &replacement) == MV_OK);
    assert(mv_process_ref_create(ctx, replacement, &replacement_ref) == MV_OK);
    assert(mv_process_collider_set(ctx, replacement_ref, circle, position) == MV_OK);
    assert(mv_process_collider_find(ctx, refs[0], 0, out, 3, &count) == MV_OK && count == 1);
    assert(out[0].id == replacement && replacement != ids[3]);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(mv_process_info(ctx, refs[3], &info) == MV_NOT_FOUND);
    assert(memcmp(&info, before, sizeof(info)) == 0);
    mv_context_destroy(other);
    mv_context_destroy(ctx);
    return 0;
}
