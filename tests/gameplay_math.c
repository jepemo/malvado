/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \\
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_\|_||_|_| \_/ \_||_|\____|\___/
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
#include "malvado/malvado.h"
#include "malvado/collision.h"
#include <assert.h>
#include <float.h>
#include <math.h>

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

int main(void)
{
    double v = -999, x = -999, y = -999;
    assert(mv_lerp(2, 6, .25, &v) == MV_OK && v == 3);
    assert(mv_lerp(2, 6, 2, &v) == MV_OK && v == 10);
    assert(mv_lerp(1, 1e-20, 1, &v) == MV_OK && v == 1e-20);
    assert(mv_lerp(-0.0, 1, 0, &v) == MV_OK && v == 0 && signbit(v));
    assert(mv_inverse_lerp(10, 0, 5, &v) == MV_OK && v == .5);
    assert(mv_clamp(3, 5, 5, &v) == MV_OK && v == 5);
    assert(mv_wrap(-1.25, 0, 3, &v) == MV_OK && v == 1.75);
    assert(mv_wrap(5, -2.5, 2.5, &v) == MV_OK && v == 0);
    assert(mv_wrap(0x1p54, 1, 4, &v) == MV_OK && v == 1);
    assert(mv_wrap(-0x1p54, 1, 4, &v) == MV_OK && v == 2);
    assert(mv_wrap(.3, .1, .3, &v) == MV_OK && v == .1);
    assert(mv_remap(15, 10, 20, 100, 0, &v) == MV_OK && v == 50);
    assert(mv_remap(1, 0, 1, 1, 1e-20, &v) == MV_OK && v == 1e-20);
    assert(mv_remap(1, 1, 0, -0.0, 1, &v) == MV_OK && v == 0 && signbit(v));
    assert(mv_remap(DBL_MAX, 0, DBL_MIN, 0, DBL_MIN, &v) == MV_OK && v == DBL_MAX);
    assert(mv_approach(1, 8, 2, &v) == MV_OK && v == 3);
    assert(mv_normalize_angle(-720.0, &v) == MV_OK && v == 0 && !signbit(v));
    assert(mv_normalize_angle(DBL_MAX, &v) == MV_OK && v >= 0 && v < 360);
    assert(mv_angle_difference(0, 180, &v) == MV_OK && v == 180);
    assert(mv_angle_difference(0, -180, &v) == MV_OK && v == 180);
    assert(mv_angle_difference(-1e-14, 180, &v) == MV_OK && v > -180 && v < -179);
    assert(mv_angle_difference(10, 350, &v) == MV_OK && v == -20);
    assert(mv_angle_difference(0, -DBL_MIN, &v) == MV_OK && v == -DBL_MIN);
    assert(mv_lerp_angle(350, 10, .5, &v) == MV_OK && v == 0);
    assert(mv_lerp_angle(350, 10, 1, &v) == MV_OK && v == 10);
    assert(mv_lerp_angle(90, 180, DBL_MAX, &v) == MV_OK && v >= 0 && v < 360);
    assert(mv_angle_towards(350, 10, 5, &v) == MV_OK && v == 355);
    assert(mv_angle_towards(0, 180, 1, &v) == MV_OK && v == 1);
    assert(mv_angle_towards(-2e-14, 180, 1, &v) == MV_OK && fabs(v - 359) < 1e-12);
    assert(mv_angle_towards(-1e-14, 180, 1, &v) == MV_OK && fabs(v - 359) < 1e-12);
    assert(mv_angle_towards(721, 90, 1000, &v) == MV_OK && v == 90);
    assert(mv_lerp(DBL_MAX, DBL_MAX / 2, 2, &v) == MV_OK && v == 0);
    assert(mv_lerp(-DBL_MIN, DBL_MIN, DBL_MAX, &v) == MV_OK && isfinite(v) && v > 3);
    assert(mv_remap(DBL_MIN, 0, DBL_MAX, 0, DBL_MAX, &v) == MV_OK && v == DBL_MIN);
    assert(mv_remap(2 * DBL_MIN, 0, DBL_MIN, -DBL_MAX, 0, &v) == MV_OK && v == DBL_MAX);
    assert(mv_wrap(-DBL_MIN, 0, 1, &v) == MV_OK && v == nextafter(1, 0));
    assert(mv_wrap(DBL_MAX / 2, -DBL_MAX, DBL_MAX / 2, &v) == MV_OK && v == -DBL_MAX);
    assert(mv_wrap(DBL_MAX, -DBL_MAX, DBL_MAX / 2, &v) == MV_OK && v == -DBL_MAX / 2);
    assert(mv_displacement(90, DBL_MAX, &x, &y) == MV_OK && x == 0 && y == DBL_MAX);
    assert(mv_distance(-DBL_MAX, 0, DBL_MAX, 0, &v) == MV_OVERFLOW);
    assert(mv_direction(-DBL_MAX, 0, DBL_MAX, 0, &x, &y) == MV_OK && x == 1 && y == 0);
    assert(mv_direction(DBL_MAX, 0, nextafter(DBL_MAX, 0), 0, &x, &y) == MV_OK && x == -1 && y == 0);
    assert(mv_angle_between(0, 0, 0, 0, &v) == MV_OK && v == 0);
    assert(mv_angle_between(0, 0, 0, 1, &v) == MV_OK && v == 90);

    v = 123;
    assert(mv_inverse_lerp(1, 1, 2, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_remap(1, 1, 1, 0, 2, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_clamp(1, 2, 1, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_wrap(1, 2, 2, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_approach(1, 2, -1, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_lerp(NAN, 1, 1, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_lerp(DBL_MAX, -DBL_MAX, 2, &v) == MV_OVERFLOW && v == 123);
    assert(mv_lerp(0, 1, 1, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_direction(0, 0, 1, 1, &v, &v) == MV_INVALID_ARGUMENT && v == 123);
    assert(mv_displacement(0, 1, &v, &v) == MV_INVALID_ARGUMENT && v == 123);

    MvContext *ctx = mv_context_create(60, 4), *other = mv_context_create(60, 4);
    assert(ctx && other);
    MvProcessId id, other_id;
    MvProcessRef ref, foreign, dead;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    assert(mv_process_spawn(other, 0, 0, idle, NULL, NULL, &other_id) == MV_OK);
    assert(mv_process_ref_create(other, other_id, &foreign) == MV_OK);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && x == 0 && y == 0);
    assert(mv_process_set_angle(ctx, ref, 90) == MV_OK);
    assert(mv_process_advance(ctx, ref, 2, NULL) == MV_OK);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && fabs(x) < 1e-14 && y == 2);
    assert(mv_process_move(ctx, ref, 3, -1) == MV_OK);
    double override = 0;
    assert(mv_process_advance(ctx, ref, -2, &override) == MV_OK);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && x == 1 && y == 1);
    assert(mv_process_move_towards(ctx, ref, 5, 1, 2) == MV_OK);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && x == 3 && y == 1);
    assert(mv_process_move_towards(ctx, ref, 5, 1, 2) == MV_OK);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && x == 5 && y == 1);
    assert(mv_process_move_towards(ctx, ref, 3, 1, 0) == MV_OK);
    assert(mv_process_turn(ctx, ref, 450) == MV_OK);
    double angle;
    assert(mv_process_angle(ctx, ref, &angle) == MV_OK && angle == 540);
    double turn_step = 30;
    assert(mv_process_turn_towards(ctx, ref, 5, 0, &turn_step) == MV_OK);
    assert(mv_process_angle(ctx, ref, &angle) == MV_OK && angle == 210);
    assert(mv_process_turn_towards(ctx, ref, 5, 2, NULL) == MV_OK);
    assert(mv_process_angle(ctx, ref, &angle) == MV_OK && angle == 90);
    assert(mv_process_turn_towards(ctx, ref, 5, 1, &turn_step) == MV_OK);
    assert(mv_process_angle(ctx, ref, &angle) == MV_OK && angle == 90);
    assert(mv_process_set_angle(ctx, ref, -2e-14) == MV_OK);
    turn_step = 1;
    assert(mv_process_turn_towards(ctx, ref, 4, 1, &turn_step) == MV_OK);
    assert(mv_process_angle(ctx, ref, &angle) == MV_OK && fabs(angle - 359) < 1e-12);
    assert(mv_process_set_position(ctx, ref, DBL_MAX, DBL_MAX) == MV_OK);
    assert(mv_process_move(ctx, ref, DBL_MAX, 0) == MV_OVERFLOW);
    assert(mv_process_position(ctx, ref, &x, &y) == MV_OK && x == DBL_MAX && y == DBL_MAX);
    assert(mv_process_move(ctx, foreign, 1, 1) == MV_INVALID_ARGUMENT);
    assert(mv_process_move(ctx, ref, NAN, 0) == MV_INVALID_ARGUMENT);
    assert(mv_process_move_towards(ctx, ref, 1, 2, -1) == MV_INVALID_ARGUMENT);
    override = 0;
    assert(mv_process_advance(ctx, ref, DBL_MAX, &override) == MV_OVERFLOW);
    int killed;
    assert(mv_process_kill(ctx, ref, &killed) == MV_OK && killed);
    dead = ref;
    assert(mv_process_turn(ctx, dead, 1) == MV_NOT_FOUND);

    /* A bound collider follows native setters. A fixed collider keeps its own transform. */
    MvProcessId a_id, b_id;
    MvProcessRef a, b;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &a_id) == MV_OK);
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &b_id) == MV_OK);
    assert(mv_process_ref_create(ctx, a_id, &a) == MV_OK && mv_process_ref_create(ctx, b_id, &b) == MV_OK);
    MvCollisionShape circle = {.kind = MV_COLLISION_CIRCLE, .radius = 1, .offset_x = 2};
    assert(mv_process_collider_bind(ctx, a, &circle) == MV_OK);
    assert(mv_process_collider_bind(ctx, b, &circle) == MV_OK);
    assert(mv_process_set_position(ctx, b, 5, 0) == MV_OK);
    assert(mv_process_set_position(ctx, a, 5, 0) == MV_OK);
    int overlap = 0;
    assert(mv_process_collider_test(ctx, a, b, &overlap) == MV_OK && overlap);
    assert(mv_process_set_angle(ctx, a, 90) == MV_OK);
    assert(mv_process_set_position(ctx, b, 3, 2) == MV_OK);
    assert(mv_process_collider_test(ctx, a, b, &overlap) == MV_OK && overlap);
    assert(mv_process_collider_set(ctx, a, circle, (MvCollisionTransform){0, 0, 0, 1}) == MV_OK);
    assert(mv_process_set_position(ctx, a, 100, 100) == MV_OK);
    assert(mv_process_set_angle(ctx, a, 0) == MV_OK);
    assert(mv_process_collider_test(ctx, a, b, &overlap) == MV_OK && !overlap);
    assert(mv_process_set_position(ctx, b, 0, 0) == MV_OK);
    assert(mv_process_collider_test(ctx, a, b, &overlap) == MV_OK && overlap);

    MvCollisionWorld *world = mv_collision_world_create();
    size_t obstacle;
    assert(world && mv_collision_world_add_rect(world, (MvRect){10, -2, 2, 4}, &obstacle));
    size_t hit = 0;
    assert(mv_process_set_position(ctx, b, 0, 0) == MV_OK);
    assert(mv_process_world_query(ctx, b, world, &circle, &hit) == MV_OK && hit == 0);
    assert(mv_process_move(ctx, b, 20, 0) == MV_OK);
    assert(mv_process_position(ctx, b, &x, &y) == MV_OK && x == 20);
    assert(mv_process_set_position(ctx, b, 0, 0) == MV_OK);
    assert(mv_process_world_move(ctx, b, world, &circle, 20, 0, &(MvCollisionSweep){0}) == MV_OK);
    assert(mv_process_position(ctx, b, &x, &y) == MV_OK && x < 10);
    mv_collision_world_destroy(world);
    mv_context_destroy(other);
    mv_context_destroy(ctx);
    return 0;
}
