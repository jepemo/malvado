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
#include "composition.h"
#include "process.h"
#include "malvado/process_graphics.h"
#undef NDEBUG
#include <assert.h>

static int calls[32];
static size_t used;
static MvResult start_ok(MvContextComposition *s) { (void)s; calls[used++] = 1; return MV_OK; }
static MvResult start_fail(MvContextComposition *s) { (void)s; calls[used++] = 3; return MV_OUT_OF_MEMORY; }
static void stop_one(MvContextComposition *s) { (void)s; calls[used++] = 5; }
static void stop_two(MvContextComposition *s) { (void)s; calls[used++] = 4; }

static MvStepResult finish(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_DONE;
}

static void release_visual(void *data)
{
    ++*(int *)data;
}

static void check_visual_retirement(void)
{
    MvContext *ctx = mv_process_graphics_context_create(60, 5);
    MvProcessId id;
    MvProcessRef ref;
    int releases = 0;
    MvCollisionShape shape = {.kind = MV_COLLISION_CIRCLE, .radius = 2};
    assert(ctx && mv_process_spawn(ctx, 0, 0, finish, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    assert(malvado_process_visual_set(ctx, ref, shape, &releases, release_visual) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK && releases == 1);
    mv_context_destroy(ctx);
    assert(releases == 1);
}

int main(void)
{
    const MvModule a = {.id=MV_MODULE_GRAPHICS, .start=start_ok, .stop=stop_one};
    const MvModule b = {.id=MV_MODULE_PRESENTATION, .requires=MV_MODULE_GRAPHICS, .start=start_ok, .stop=stop_two};
    const MvModule fail = {.id=MV_MODULE_PRESENTATION, .requires=MV_MODULE_GRAPHICS, .start=start_fail, .stop=stop_two};
    MvContextComposition state = {0};
    const MvModule *bad_order[] = {&b, &a};
    assert(malvado_composition_start(&state, bad_order, 2) == MV_INVALID_ARGUMENT && used == 0);
    const MvModule *missing[] = {&b};
    assert(malvado_composition_start(&state, missing, 1) == MV_INVALID_ARGUMENT && used == 0);
    const MvModule *null_entry[] = {&a, NULL};
    const MvModule *duplicate[] = {&a, &a};
    assert(malvado_composition_start(&state, NULL, 1) == MV_INVALID_ARGUMENT && used == 0);
    assert(malvado_composition_start(&state, null_entry, 2) == MV_INVALID_ARGUMENT && used == 0);
    assert(malvado_composition_start(&state, duplicate, 2) == MV_INVALID_ARGUMENT && used == 0);
    const MvModule *partial[] = {&a, &fail};
    assert(malvado_composition_start(&state, partial, 2) == MV_OUT_OF_MEMORY);
    assert(used == 3 && calls[0] == 1 && calls[1] == 3 && calls[2] == 5);
    malvado_composition_stop(&state);
    assert(used == 3);
    used = 0;
    const MvModule *success[] = {&a, &b};
    assert(malvado_composition_start(&state, success, 2) == MV_OK);
    assert(malvado_composition_start(&state, success, 2) == MV_BUSY);
    malvado_composition_stop(&state);
    assert(used == 4 && calls[2] == 4 && calls[3] == 5);
    check_visual_retirement();
    return 0;
}
