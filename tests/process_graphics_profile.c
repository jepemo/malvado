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
#include "malvado/animation.h"
#include "malvado/graphic.h"
#include "malvado/process.h"
#include "malvado/process_graphics.h"
#undef NDEBUG
#include <assert.h>

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static MvStepResult done(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_DONE;
}

static void count_destroy(void *data)
{
    ++*(int *)data;
}

static MvProcessRef spawn(MvContext *ctx, MvProcessStep step)
{
    MvProcessId id;
    MvProcessRef ref;
    assert(mv_process_spawn(ctx, 0, 0, step, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    return ref;
}

int main(void)
{
    MvContext *process_only = mv_process_context_create(60, 5);
    assert(process_only);
    MvProcessId process_id;
    assert(mv_process_spawn(process_only, 0, 0, idle, NULL, NULL, &process_id) == MV_OK);
    MvProcessRef process_ref;
    assert(mv_process_ref_create(process_only, process_id, &process_ref) == MV_OK);
    MvGraphic graphic = {0};
    int present = 1;
    assert(mv_process_graphic_get(process_only, process_ref, &graphic, &present) == MV_INVALID_ARGUMENT);
    assert(present == 1);
    mv_context_destroy(process_only);

    MvContext *ctx = mv_process_graphics_context_create(60, 5);
    assert(ctx);
    MvProcessRef process = spawn(ctx, idle), target = spawn(ctx, done);
    graphic = (MvGraphic){0};
    present = 1;
    assert(mv_process_graphic_get(ctx, process, &graphic, &present) == MV_OK);
    assert(!present);
    assert(mv_graphic_circle(2, &graphic.shape));
    assert(mv_process_graphic_set(ctx, process, graphic) == MV_OK);
    assert(mv_process_graphic_set(ctx, target, graphic) == MV_OK);
    int overlap;
    assert(mv_process_collider_test(ctx, process, target, &overlap) == MV_OK && overlap);
    assert(mv_process_set_position(ctx, target, 8, 0) == MV_OK);
    assert(mv_process_collider_test(ctx, process, target, &overlap) == MV_OK && !overlap);
    MvContext *other = mv_process_graphics_context_create(60, 5);
    assert(other);
    MvProcessRef unrelated = spawn(other, idle);
    assert(unrelated.id == process.id);
    assert(mv_process_graphic_get(other, unrelated, &graphic, &present) == MV_OK && !present);
    int destructions = 0;
    MvResource *resource;
    assert(mv_resource_create(ctx, &target, &destructions, count_destroy, &resource) == MV_OK);
    assert(mv_resource_retain(resource) == MV_OK);
    const MvAnimationFrame frames[] = {{1, 1000}, {2, 100000}};
    MvAnimation *animation = mv_animation_create(frames, 2, 0);
    assert(animation);
    assert(mv_process_animation_clock_set(ctx, process, animation, 60) == MV_OK);
    mv_animation_destroy(animation);
    assert(mv_process_tick(ctx) == MV_OK);
    MvAnimationState clock;
    MvAnimationSample sample;
    assert(mv_process_animation_clock_get(ctx, process, &clock, &sample, &present) == MV_OK);
    assert(present && sample.graph_id == 2);
    assert(mv_process_collider_test(ctx, process, target, &overlap) == MV_NOT_FOUND);
    assert(destructions == 0);
    mv_context_destroy(ctx);
    mv_context_destroy(other);
    assert(destructions == 0);
    assert(mv_resource_release(resource) == MV_OK && destructions == 1);
    return 0;
}
