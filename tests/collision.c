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

#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include "malvado/collision.h"

typedef struct {
    size_t count;
    size_t first_id, last_id;
    MvRect first_rect;
} VisitState;

static int
count_visitor(size_t id, MvRect rect, void *user)
{
    VisitState *state = user;
    if (!state->count) {
        state->first_id = id;
        state->first_rect = rect;
    }
    state->last_id = id;
    ++state->count;
    return 1;
}

static int
stop_after_two(size_t id, MvRect rect, void *user)
{
    (void)id;
    (void)rect;
    VisitState *state = user;
    if (state->count >= 2)
        return 0;
    ++state->count;
    return 1;
}

int
main(void)
{
    MvRect a = {0, 0, 10, 10};
    assert(mv_rect_overlaps(a, (MvRect){9, 9, 2, 2}) == 1);
    assert(mv_rect_overlaps(a, (MvRect){10, 0, 1, 1}) == 0);
    assert(mv_rect_overlaps(a, (MvRect){-2, -2, 1, 1}) == 0);
    assert(mv_rect_contains(a, 0, 0) == 1);
    assert(mv_rect_contains(a, 10, 5) == 0);
    assert(mv_rect_contains(a, 5, 10) == 0);
    assert(mv_rect_contains(a, NAN, 0) == -1);
    assert(mv_rect_overlaps(a, (MvRect){0, 0, 0, 1}) == -1);
    assert(mv_rect_overlaps(a, (MvRect){DBL_MAX, 0, DBL_MAX, 1}) == -1);
    assert(mv_rect_overlaps(a, (MvRect){DBL_MAX, 0, 1, 1}) == -1);
    MvCollisionShape circle = {.kind = MV_COLLISION_CIRCLE, .radius = 1};
    MvCollisionShape rect = {.kind = MV_COLLISION_RECT, .width = 4, .height = 2};
    MvCollisionTransform origin = {0, 0, 0, 1};
    assert(mv_collision_overlap(circle, origin, circle, (MvCollisionTransform){1, 0, 0, 1}) == 1);
    assert(mv_collision_overlap(circle, origin, circle, (MvCollisionTransform){2, 0, 0, 1}) == 0);
    assert(mv_collision_contains(circle, origin, (MvCollisionPoint){1, 0}) == 1);
    assert(mv_collision_contains(circle, origin, (MvCollisionPoint){1.01, 0}) == 0);
    MvCollisionShape narrow_rect = {.kind = MV_COLLISION_RECT, .width = 2, .height = 1};
    assert(mv_collision_contains(narrow_rect, (MvCollisionTransform){0x1p52, 0, 0, 1},
                                 (MvCollisionPoint){0x1p52, 0}) == 1);
    MvCollisionRayHit ray = {.fraction = 123};
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-3, 0},
                                (MvCollisionPoint){3, 0}, &ray) == 1);
    assert(ray.hit && fabs(ray.fraction - 1.0 / 3.0) < 1e-12 && ray.normal_x == -1 && ray.normal_y == 0);
    assert(fabs(ray.distance - 2) < 1e-12);
    /* This exact tangent produced a negative discriminant in the quadratic. */
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-2, 1},
                                (MvCollisionPoint){1, 1}, &ray) == 1);
    assert(fabs(ray.fraction - 2.0 / 3.0) < 1e-12 && ray.normal_x == 0 && ray.normal_y == 1);
    MvCollisionShape diagonal_circle = {.kind = MV_COLLISION_CIRCLE, .radius = 5};
    assert(mv_collision_raycast(diagonal_circle, origin, (MvCollisionPoint){-1, 7},
                                (MvCollisionPoint){11, -2}, &ray) == 1);
    assert(fabs(ray.fraction - 1.0 / 3.0) < 1e-12);
    assert(fabs(ray.normal_x - 0.6) < 1e-12 && fabs(ray.normal_y - 0.8) < 1e-12);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-2, 1},
                                (MvCollisionPoint){0, 1}, &ray) == 1);
    assert(ray.fraction == 1 && ray.point_x == 0 && ray.point_y == 1 && ray.normal_y == 1);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-2, 0},
                                (MvCollisionPoint){-1, 0}, &ray) == 1 && ray.fraction == 1);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){1, 0},
                                (MvCollisionPoint){2, 0}, &ray) == 1 && ray.fraction == 0 &&
           ray.normal_x == 1 && ray.normal_y == 0);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){0, 0},
                                (MvCollisionPoint){2, 0}, &ray) == 1 && ray.fraction == 0 &&
           ray.normal_x == 0 && ray.normal_y == 0);
    assert(mv_collision_raycast(rect, origin, (MvCollisionPoint){2, -1},
                                (MvCollisionPoint){0, 0}, &ray) == 1);
    assert(ray.fraction == 0 && ray.normal_x == 1 && ray.normal_y == 0);
    assert(mv_collision_raycast(rect, origin, (MvCollisionPoint){2, -2},
                                (MvCollisionPoint){2, 0}, &ray) == 1);
    assert(ray.fraction == .5 && ray.normal_x == 1 && ray.normal_y == 0);
    assert(mv_collision_raycast(rect, (MvCollisionTransform){0, 0, 90, 1},
                                (MvCollisionPoint){0, 2}, (MvCollisionPoint){0, 3}, &ray) == 1);
    assert(ray.fraction == 0 && fabs(ray.normal_x) < 1e-12 && ray.normal_y == 1);
    ray.fraction = 123;
    unsigned char ray_before[sizeof(ray)];
    memcpy(ray_before, &ray, sizeof(ray));
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-2, 0},
                                (MvCollisionPoint){nextafter(-1, -2), 0}, &ray) == 0);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-2, nextafter(1, 2)},
                                (MvCollisionPoint){1, nextafter(1, 2)}, &ray) == 0);
    /* The point is outside even when its distance from the center rounds to 1. */
    MvCollisionPoint near_boundary = {1, 1e-8};
    assert(mv_collision_contains(circle, origin, near_boundary) == 0);
    assert(mv_collision_raycast(circle, origin, near_boundary,
                                 (MvCollisionPoint){2, 1e-8}, &ray) == 0);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-1e100, 0},
                                (MvCollisionPoint){1e100, 0}, &ray) == -1);
    assert(mv_collision_raycast(rect, origin, (MvCollisionPoint){-1e100, 0},
                                (MvCollisionPoint){1e100, 0}, &ray) == -1);
    assert(mv_collision_raycast(circle, (MvCollisionTransform){0x1p60, 0, 0, 1},
                                (MvCollisionPoint){0x1p60 - 256, 0},
                                (MvCollisionPoint){0x1p60, 0}, &ray) == -1);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-3, 3},
                                (MvCollisionPoint){3, 3}, &ray) == 0 && ray.fraction == 123);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){0, 0},
                                (MvCollisionPoint){0, 0}, &ray) == -1 && ray.fraction == 123);
    assert(mv_collision_raycast(circle, origin, (MvCollisionPoint){-DBL_MAX, 0},
                                (MvCollisionPoint){DBL_MAX, 0}, &ray) == -1 && ray.fraction == 123);
    assert(memcmp(&ray, ray_before, sizeof(ray)) == 0);
    assert(mv_collision_raycast(rect, origin, (MvCollisionPoint){-3, -2},
                                (MvCollisionPoint){-2, -1}, &ray) == 1 &&
           ray.fraction == 1 && ray.normal_x == -1 && ray.normal_y == 0);
    assert(mv_collision_overlap(circle, (MvCollisionTransform){2.5, 0, 0, 1}, rect, origin) == 1);
    assert(mv_collision_overlap(circle, (MvCollisionTransform){3, 0, 0, 1}, rect, origin) == 0);
    assert(mv_collision_overlap(circle, (MvCollisionTransform){2.8, 1.8, 0, 1}, rect, origin) == 0);
    assert(mv_collision_overlap(rect, origin, rect, (MvCollisionTransform){3, 0, 0, 1}) == 1);
    assert(mv_collision_overlap(rect, origin, rect, (MvCollisionTransform){3, 0, 90, 1}) == 0);
    assert(mv_collision_overlap(rect, origin, rect, (MvCollisionTransform){2.5, 0, 90, 1}) == 1);
    MvCollisionShape top_left = {.kind = MV_COLLISION_RECT, .width = 4, .height = 2,
                                  .offset_x = 2, .offset_y = 1};
    assert(mv_collision_overlap(top_left, (MvCollisionTransform){10, 10, 0, 1},
                                circle, (MvCollisionTransform){10.5, 10.5, 0, 1}) == 1);
    assert(mv_collision_overlap(top_left, (MvCollisionTransform){10, 10, 0, 1},
                                circle, (MvCollisionTransform){8, 10, 0, 1}) == 0);
    circle.offset_x = 2;
    assert(mv_collision_overlap(circle, (MvCollisionTransform){0, 0, 90, 1},
                                circle, (MvCollisionTransform){0, 4, -90, 1}) == 1);
    circle.offset_x = 0;
    assert(mv_collision_overlap(circle, origin, circle, (MvCollisionTransform){2.5, 0, 0, 2}) == 1);
    assert(mv_collision_overlap(circle, origin, rect, (MvCollisionTransform){0, 0, NAN, 1}) == -1);
    assert(mv_collision_overlap(circle, origin, rect, (MvCollisionTransform){0, 0, 0, 0}) == -1);
    assert(mv_collision_overlap(rect, (MvCollisionTransform){0, 0, 45, 1},
                                circle, (MvCollisionTransform){0, 1.8, 0, 1}) == 1);
    assert(mv_collision_overlap(circle, (MvCollisionTransform){2.8, 1.8, 0, 1}, rect, origin) ==
           mv_collision_overlap(rect, origin, circle, (MvCollisionTransform){2.8, 1.8, 0, 1}));
    assert(mv_collision_overlap((MvCollisionShape){.kind = MV_COLLISION_RECT, .width = 0, .height = 1},
                                origin, circle, origin) == -1);
    assert(mv_collision_overlap((MvCollisionShape){.kind = MV_COLLISION_CIRCLE, .radius = INFINITY},
                                origin, circle, origin) == -1);
    assert(mv_collision_overlap(circle, (MvCollisionTransform){DBL_MAX, 0, 0, 1}, rect, origin) == -1);
    assert(mv_collision_overlap((MvCollisionShape){.kind = MV_COLLISION_RECT, .width = DBL_MIN, .height = 1},
                                (MvCollisionTransform){0, 0, 45, DBL_MIN}, circle, origin) == -1);
    MvCollisionWorld *world = mv_collision_world_create();
    assert(world);
    size_t id = 99;
    assert(!mv_collision_world_add_rect(world, (MvRect){0, 0, 0, 1}, &id) && id == 99);
    assert(!mv_collision_world_add_rect(world, (MvRect){0, 0, 1, 1}, NULL));
    assert(mv_collision_world_add_rect(world, (MvRect){10, 0, 10, 10}, &id) && id == 1);
    assert(mv_collision_world_add_rect(world, (MvRect){0, 0, 15, 10}, &id) && id == 2);
    MvCollisionWorldRect world_rects[2]; size_t world_count = 77;
    assert(mv_collision_world_rects(world, world_rects, 1, &world_count) == MV_OK);
    assert(world_count == 2 && world_rects[0].id == 1 && world_rects[0].rect.x == 10);
    assert(mv_collision_world_rects(world, world_rects, 2, &world_count) == MV_OK);
    assert(world_count == 2 && world_rects[0].id == 1 && world_rects[1].id == 2);
    world_count = 77;
    assert(mv_collision_world_rects(world, NULL, 1, &world_count) == MV_INVALID_ARGUMENT && world_count == 77);
    assert(mv_collision_world_query(world, circle, (MvCollisionTransform){12, 5, 0, 1}, &id) == 1 && id == 1);
    assert(mv_collision_world_query(world, circle, (MvCollisionTransform){2, 5, 0, 1}, &id) == 1 && id == 2);
    id = 99;
    assert(mv_collision_world_query(world, circle, (MvCollisionTransform){21, 5, 0, 1}, &id) == 0 && id == 99);
    assert(mv_collision_world_query(world, circle, (MvCollisionTransform){0, 0, 0, 0}, &id) == -1 && id == 99);
    assert(mv_collision_world_query(NULL, circle, origin, &id) == -1);
    for (int i = 0; i < 128; ++i) {
        assert(mv_collision_world_add_rect(world, (MvRect){1000 + i * 10, 0, 5, 5}, &id));
        assert(id == (size_t)i + 3);
    }
    assert(mv_collision_world_query(world, rect, (MvCollisionTransform){2270, 2, 45, 1}, &id) == 1);
    assert(id == 130);
    /* The authoritative visitor walks stored obstacles in ascending left-edge
     * order with insertion IDs, and stops at the first zero return. */
    VisitState visited = {0};
    assert(mv_collision_world_visit(world, count_visitor, &visited) == 130);
    assert(visited.count == 130);
    assert(visited.first_id == 2 && visited.last_id == 130);
    assert(visited.first_rect.x == 0 && visited.first_rect.width == 15 &&
           visited.first_rect.height == 10);
    visited = (VisitState){0};
    assert(mv_collision_world_visit(world, stop_after_two, &visited) == 2);
    assert(visited.count == 2);
    assert(mv_collision_world_visit(NULL, count_visitor, &visited) == -1);
    assert(mv_collision_world_visit(world, NULL, &visited) == -1);
    size_t matches[4] = {99, 99, 99, 99};
    size_t match_count = 0;
    assert(mv_collision_world_overlap_all(world, circle, (MvCollisionTransform){12, 5, 0, 1}, matches, 1, &match_count) == MV_OK);
    assert(match_count == 2 && matches[0] == 1 && matches[1] == 99);
    assert(mv_collision_world_overlap_all(world, circle, (MvCollisionTransform){12, 5, 0, 1},
                                          NULL, 0, &match_count) == MV_OK && match_count == 2);
    assert(mv_collision_world_overlap_all(world, circle, (MvCollisionTransform){-1, 5, 0, 1},
                                          matches, 4, &match_count) == MV_OK);
    assert(match_count == 0 && matches[0] == 1 && matches[1] == 99);
    match_count = 99;
    assert(mv_collision_world_overlap_all(world, circle, (MvCollisionTransform){0},
                                          matches, 4, &match_count) == MV_INVALID_ARGUMENT);
    assert(match_count == 99 && matches[0] == 1 && matches[1] == 99);
    MvRect copied;
    assert(mv_collision_world_get_rect(world, 1, &copied) == 1 && copied.x == 10);
    size_t invalid_id = (size_t)INT_MAX + 1;
    assert(mv_collision_world_get_rect(world, invalid_id, &copied) == -1 && copied.x == 10);
    assert(mv_collision_world_update_rect(world, invalid_id, copied) == -1);
    assert(mv_collision_world_remove_rect(world, invalid_id) == -1);
    MvRect too_far = {DBL_MAX / 8, 0, DBL_MAX / 8, 2};
    id = 99;
    assert(mv_collision_world_add_rect(world, too_far, &id) == 0 && id == 99);
    assert(mv_collision_world_update_rect(world, 1, too_far) == -1);
    assert(mv_collision_world_get_rect(world, 1, &copied) == 1 && copied.x == 10);
    assert(mv_collision_world_update_rect(world, 1, (MvRect){30, 0, 10, 10}) == 1);
    assert(mv_collision_world_get_rect(world, 1, &copied) == 1 && copied.x == 30);
    assert(mv_collision_world_update_rect(world, 9999, (MvRect){1, 1, 1, 1}) == 0);
    world_count = 0;
    assert(mv_collision_world_rects(world, world_rects, 2, &world_count) == MV_OK);
    assert(world_count == 130 && world_rects[0].id == 1 && world_rects[1].id == 2);
    MvCollisionRayHit world_hit;
    assert(mv_collision_world_raycast(world, (MvCollisionPoint){-1, 5}, (MvCollisionPoint){40, 5}, &world_hit) == 1);
    assert(world_hit.id == 2 && world_hit.distance == 1);
    assert(mv_collision_world_raycast(world, (MvCollisionPoint){-1, 0},
                                      (MvCollisionPoint){0, 0}, &world_hit) == 1);
    assert(world_hit.id == 2 && world_hit.fraction == 1 && world_hit.normal_x == -1);
    memcpy(ray_before, &world_hit, sizeof(world_hit));
    assert(mv_collision_world_raycast(world, (MvCollisionPoint){-1, -1},
                                      (MvCollisionPoint){40, -1}, &world_hit) == 0);
    assert(mv_collision_world_raycast(world, (MvCollisionPoint){-1e100, 5},
                                      (MvCollisionPoint){1e100, 5}, &world_hit) == -1);
    assert(memcmp(&world_hit, ray_before, sizeof(world_hit)) == 0);
    MvCollisionWorld *fractional = mv_collision_world_create();
    assert(fractional);
    assert(mv_collision_world_add_rect(fractional, (MvRect){0.1, 0.2, 2.3, 1.7}, &id));
    assert(mv_collision_world_raycast(fractional, (MvCollisionPoint){-1, 1},
                                      (MvCollisionPoint){4, 1}, &world_hit) == 1);
    assert(world_hit.id == 1 && fabs(world_hit.point_x - 0.1) < 1e-12 && world_hit.normal_x == -1);
    MvCollisionWorld *narrow = mv_collision_world_create();
    assert(narrow);
    assert(mv_collision_world_add_rect(narrow, (MvRect){0x1p52, 0, 1, 2}, &id));
    assert(mv_collision_world_raycast(narrow, (MvCollisionPoint){0x1p52 + 1, 1},
                                      (MvCollisionPoint){0x1p52 + 2, 1}, &world_hit) == 1);
    assert(world_hit.id == id && world_hit.fraction == 0 && world_hit.normal_x == 1);
    assert(world_hit.point_x == 0x1p52 + 1 && world_hit.point_y == 1);
    mv_collision_world_destroy(narrow);
    mv_collision_world_destroy(fractional);
    assert(mv_collision_world_remove_rect(world, 1) == 1);
    assert(mv_collision_world_add_rect(world, (MvRect){10, 0, 10, 10}, &id) && id == 131);
    world_count = 0;
    assert(mv_collision_world_rects(world, world_rects, 2, &world_count) == MV_OK);
    assert(world_count == 130 && world_rects[0].id == 2 && world_rects[1].id == 3);
    MvCollisionWorld *walls = mv_collision_world_create();
    assert(walls);
    assert(mv_collision_world_add_rect(walls, (MvRect){10, -10, 1, 20}, &id));
    assert(mv_collision_world_add_rect(walls, (MvRect){20, -10, 1, 20}, &id));
    assert(mv_collision_world_add_rect(walls, (MvRect){10, -10, 1, 20}, &id));
    MvCollisionSweep sweep;
    MvCollisionShape mover = {.kind = MV_COLLISION_RECT, .width = 2, .height = 2};
    assert(mv_collision_world_sweep(walls, mover, origin, 100, 0, &sweep) == 1);
    assert(sweep.hit && sweep.id == 1 && fabs(sweep.fraction - .09) < 1e-12);
    assert(sweep.normal_x == -1 && sweep.normal_y == 0);
    assert(mv_collision_world_sweep(walls, mover, origin, 2, 0, &sweep) == 1);
    assert(!sweep.hit && sweep.fraction == 1);
    assert(mv_collision_world_sweep(walls, mover, (MvCollisionTransform){9, 0, 0, 1}, -2, 0, &sweep) == 1);
    assert(!sweep.hit);
    assert(mv_collision_world_sweep(walls, mover, (MvCollisionTransform){9, 0, 0, 1}, 2, 0, &sweep) == 1);
    assert(sweep.hit && sweep.fraction == 0 && sweep.normal_x == -1);
    assert(mv_collision_world_sweep(walls, mover, origin, 100, 5, &sweep) == 1);
    assert(sweep.hit && sweep.id == 1 && fabs(sweep.fraction - .09) < 1e-12);
    assert(mv_collision_world_sweep(walls, mover, (MvCollisionTransform){0, 11, 0, 1}, 100, 0, &sweep) == 1);
    assert(!sweep.hit); /* The rectangles only touch along an edge. */
    sweep.fraction = 123;
    assert(mv_collision_world_sweep(walls, mover, (MvCollisionTransform){10, 0, 0, 1}, 1, 0, &sweep) == -1);
    assert(sweep.fraction == 123);
    assert(mv_collision_world_sweep(walls, circle, origin, 100, 0, &sweep) == 1);
    assert(sweep.hit && sweep.id == 1 && fabs(sweep.fraction - .09) < 1e-12);
    assert(sweep.normal_x == -1 && sweep.normal_y == 0);
    assert(mv_collision_world_sweep(walls, circle, (MvCollisionTransform){9, 0, 0, 1}, 1, 0, &sweep) == 1);
    assert(sweep.hit && sweep.fraction == 0);
    assert(mv_collision_world_sweep(walls, circle, (MvCollisionTransform){9, 0, 0, 1}, -1, 0, &sweep) == 1);
    assert(!sweep.hit);
    assert(mv_collision_world_sweep(walls, circle, (MvCollisionTransform){0, 11, 0, 1}, 100, 0, &sweep) == 1);
    assert(!sweep.hit);
    assert(mv_collision_world_sweep(walls, circle, (MvCollisionTransform){0, 10.5, 0, 1}, 100, 0, &sweep) == 1);
    assert(sweep.hit && fabs(sweep.fraction - (10 - sqrt(.75)) / 100) < 1e-12);
    assert(sweep.normal_x < 0 && sweep.normal_y > 0);
    sweep.fraction = 123;
    assert(mv_collision_world_sweep(walls, circle, (MvCollisionTransform){0, 10.5, 0, 1},
                                    1e100, 0, &sweep) == -1);
    assert(sweep.fraction == 123);
    assert(mv_collision_world_sweep(walls, mover, origin, NAN, 0, &sweep) == -1);
    assert(mv_collision_world_sweep(walls, mover, (MvCollisionTransform){0, 0, 45, 1}, 100, 0, &sweep) == 1);
    assert(sweep.hit && sweep.fraction < .09);
    MvCollisionTransform corner_move = {0, 10.5, 0, 1};
    assert(mv_collision_world_move(walls, circle, &corner_move, 100, 0, &sweep) == 1);
    assert(sweep.hit && sweep.normal_x < 0 && sweep.normal_y > 0);
    size_t corner_hit = 0;
    assert(mv_collision_world_query(walls, circle, corner_move, &corner_hit) == 0);
    MvCollisionTransform rotated = {0, 0, 45, 1};
    assert(mv_collision_world_move(walls, mover, &rotated, 100, 0, &sweep) == 1);
    assert(sweep.hit && rotated.x < 9);
    MvCollisionTransform moving = {0, 0, 0, 1};
    assert(mv_collision_world_move(walls, circle, &moving, 100, 0, &sweep) == 1);
    assert(sweep.hit && moving.x == 9 && moving.y == 0);
    assert(mv_collision_world_move(walls, circle, &moving, 1, 0, &sweep) == 1);
    assert(sweep.hit && moving.x == 9);
    assert(mv_collision_world_move(walls, circle, &moving, 0, 1, &sweep) == 1);
    assert(!sweep.hit && moving.y == 1);
    assert(mv_collision_world_move(walls, circle, &moving, -1, -1, &sweep) == 1);
    assert(!sweep.hit && moving.x == 8 && moving.y == 0);
    assert(mv_collision_world_move(walls, circle, &moving, 0, 0, &sweep) == 1);
    assert(!sweep.hit && moving.x == 8 && moving.y == 0);
    moving.x = 10;
    sweep.fraction = 123;
    assert(mv_collision_world_move(walls, circle, &moving, 1, 0, &sweep) == -1);
    assert(moving.x == 10 && sweep.fraction == 123);
    mv_collision_world_destroy(walls);
    mv_collision_world_destroy(world);
    mv_collision_world_destroy(NULL);
    return 0;
}
