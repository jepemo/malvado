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
#include <math.h>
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
