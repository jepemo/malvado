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
#include "malvado/malvado.h"
#include <assert.h>
#include <float.h>
#include <math.h>

static MvStepResult step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)id;
    (void)user;
    return MV_STEP_YIELD;
}

static void destroy(void *user)
{
    ++*(int *)user;
}

int main(void)
{
    MvContext *ctx = mv_context_create(60, 4);
    MvContext *other = mv_context_create(60, 4);
    assert(ctx && other);
    MvProcessId id;
    MvProcessRef ref;
    assert(mv_process_spawn(ctx, 0, 0, step, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    double alpha = -1;
    MvColor tint = {1, 2, 3, 4};
    MvBlend blend = MV_BLEND_MULTIPLY;
    assert(mv_process_alpha(ctx, ref, &alpha) == MV_OK && alpha == 1);
    assert(mv_process_tint(ctx, ref, &tint) == MV_OK && tint.r == 255 && tint.g == 255 && tint.b == 255 && tint.a == 255);
    assert(mv_process_blend(ctx, ref, &blend) == MV_OK && blend == MV_BLEND_ALPHA);
    assert(mv_process_set_alpha(ctx, ref, .25) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){1,2,3,4}) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_MULTIPLY) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(mv_process_alpha(ctx, ref, &alpha) == MV_OK && alpha == .25);
    alpha = -1;
    tint = (MvColor){5, 6, 7, 8};
    blend = MV_BLEND_ADD;
    assert(mv_process_alpha(other, ref, &alpha) == MV_INVALID_ARGUMENT && alpha == -1);
    assert(mv_process_tint(other, ref, &tint) == MV_INVALID_ARGUMENT &&
           tint.r == 5 && tint.g == 6 && tint.b == 7 && tint.a == 8);
    assert(mv_process_blend(other, ref, &blend) == MV_INVALID_ARGUMENT && blend == MV_BLEND_ADD);
    assert(mv_process_blend(ctx, ref, &blend) == MV_OK && blend == MV_BLEND_MULTIPLY);
    assert(mv_process_tint(ctx, ref, &tint) == MV_OK && tint.r == 1 && tint.g == 2 && tint.b == 3 && tint.a == 4);
    assert(mv_process_blend(ctx, ref, &blend) == MV_OK && blend == MV_BLEND_MULTIPLY);
    assert(mv_process_set_alpha(ctx, ref, NAN) == MV_INVALID_ARGUMENT);
    assert(mv_process_set_alpha(ctx, ref, -.1) == MV_INVALID_ARGUMENT);
    assert(mv_process_set_alpha(ctx, ref, 1.1) == MV_INVALID_ARGUMENT);
    assert(mv_process_set_blend(ctx, ref, (MvBlend)99) == MV_INVALID_ARGUMENT);
    assert(mv_process_alpha(ctx, ref, &alpha) == MV_OK && alpha == .25);
    MvResult (*getters[])(MvContext *, MvProcessRef, double *) = {mv_process_angle, mv_process_scale};
    MvResult (*setters[])(MvContext *, MvProcessRef, double) = {mv_process_set_angle, mv_process_set_scale};
    for (unsigned i = 0; i < 2; ++i) {
        double out = -123;
        assert(getters[i](ctx, ref, &out) == MV_OK && out == (i ? 1 : 0));
        assert(getters[i](ctx, ref, NULL) == MV_INVALID_ARGUMENT);
        assert(getters[i](NULL, ref, &out) == MV_INVALID_ARGUMENT);
        assert(getters[i](other, ref, &out) == MV_INVALID_ARGUMENT);
        assert(setters[i](other, ref, 2) == MV_INVALID_ARGUMENT);
        assert(setters[i](NULL, ref, 2) == MV_INVALID_ARGUMENT);
        double values[] = {-DBL_MAX, DBL_MAX, -360.5, 0, .25};
        for (unsigned j = 0; j < 5; ++j) {
            assert(setters[i](ctx, ref, values[j]) == MV_OK);
            assert(mv_process_tick(ctx) == MV_OK);
            assert(getters[i](ctx, ref, &out) == MV_OK && out == values[j]);
        }
        double invalid[] = {NAN, INFINITY, -INFINITY};
        for (unsigned j = 0; j < 3; ++j) {
            assert(setters[i](ctx, ref, invalid[j]) == MV_INVALID_ARGUMENT);
            assert(getters[i](ctx, ref, &out) == MV_OK && out == .25);
        }
    }
    int killed;
    assert(mv_process_kill(ctx, ref, &killed) == MV_OK && killed);
    alpha = 123;
    assert(mv_process_alpha(ctx, ref, &alpha) == MV_NOT_FOUND && alpha == 123);
    assert(mv_process_tint(ctx, ref, NULL) == MV_INVALID_ARGUMENT);
    tint = (MvColor){5, 6, 7, 8};
    assert(mv_process_tint(ctx, ref, &tint) == MV_NOT_FOUND &&
           tint.r == 5 && tint.g == 6 && tint.b == 7 && tint.a == 8);
    assert(mv_process_blend(ctx, ref, &blend) == MV_NOT_FOUND && blend == MV_BLEND_MULTIPLY);
    for (unsigned i = 0; i < 2; ++i) {
        double out = 123;
        assert(getters[i](ctx, ref, &out) == MV_NOT_FOUND && out == 123);
        assert(setters[i](ctx, ref, 0) == MV_NOT_FOUND);
    }
    int releases = 0;
    MvProcessId spawned = 123;
    MvProcessVisual visual = {.alpha = INFINITY, .tint = {9, 8, 7, 6}, .blend = MV_BLEND_ADD};
    assert(mv_process_spawn_related_with_visual(ctx, 0, 0, 0, step, destroy, &releases,
           visual, &spawned) == MV_INVALID_ARGUMENT && spawned == 123 && releases == 0);
    visual.alpha = .75;
    assert(mv_process_spawn_related_with_visual(ctx, 0, 0, 0, step, destroy, &releases,
           visual, &spawned) == MV_OK);
    assert(mv_process_ref_create(ctx, spawned, &ref) == MV_OK);
    assert(mv_process_alpha(ctx, ref, &alpha) == MV_OK && alpha == .75);
    assert(mv_process_tint(ctx, ref, &tint) == MV_OK && tint.a == 6);
    assert(mv_process_blend(ctx, ref, &blend) == MV_OK && blend == MV_BLEND_ADD);
    mv_context_destroy(other);
    mv_context_destroy(ctx);
    assert(releases == 1);
    return 0;
}
