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
#include "malvado/camera.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int fail_alloc, allocations;

void *test_camera_malloc(size_t size)
{
    void *ptr = fail_alloc ? NULL : malloc(size);
    if (ptr) ++allocations;
    return ptr;
}

void test_camera_free(void *ptr)
{
    if (ptr) --allocations;
    free(ptr);
}

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}
int main(void)
{
    MvContext *ctx = mv_context_create(60, 4), *other = mv_context_create(60, 4);
    assert(ctx && other);
    MvCameraRef main, second, selection;
    assert(mv_camera_main(ctx, &main) == MV_OK && main.id == 1);
    MvCamera value, out;
    assert(mv_camera_get(ctx, main, &value) == MV_OK && value.x == 0 && value.y == 0 && value.zoom == 1);
    assert(mv_camera_init(&value, 10, 20, NULL));
    assert(mv_camera_set_zoom(&value, 2));
    assert(mv_camera_create(ctx, value, &second) == MV_OK && second.id == 2);
    assert(mv_camera_get(ctx, second, &out) == MV_OK && out.x == 10 && out.zoom == 2);
    value.x = 30;
    assert(mv_camera_get(ctx, second, &out) == MV_OK && out.x == 10);
    assert(mv_camera_put(ctx, main, value) == MV_OK);
    MvCamera legacy = {0};
    assert(mv_camera_put(ctx, main, legacy) == MV_OK);
    assert(mv_camera_get(ctx, main, &out) == MV_OK && out.zoom == 1);
    assert(mv_camera_put(ctx, main, value) == MV_OK);
    MvProcessId id;
    MvProcessRef process;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &process) == MV_OK);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_OK && selection.id == 1);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_OK && out.x == 30);
    assert(mv_process_camera_set(ctx, process, &second) == MV_OK);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_OK && out.x == 10);
    MvCamera before = out;
    MvCameraRef saved = selection;
    value.x = NAN;
    assert(mv_camera_put(ctx, second, value) == MV_INVALID_ARGUMENT);
    assert(mv_camera_create(ctx, value, &selection) == MV_INVALID_ARGUMENT);
    assert(memcmp(&saved, &selection, sizeof(saved)) == 0);
    assert(mv_camera_get(other, second, &out) == MV_INVALID_ARGUMENT);
    assert(mv_camera_put(other, second, before) == MV_INVALID_ARGUMENT);
    assert(mv_camera_close(other, second) == MV_INVALID_ARGUMENT);
    assert(mv_camera_get(ctx, second, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_camera_main(NULL, &selection) == MV_INVALID_ARGUMENT);
    assert(mv_camera_main(ctx, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_camera_create(ctx, before, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_camera_get(ctx, process, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_camera_resolve(ctx, process, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_camera_get(other, process, &selection) == MV_INVALID_ARGUMENT);
    MvCameraRef foreign;
    assert(mv_camera_main(other, &foreign) == MV_OK);
    MvCamera other_main;
    assert(mv_camera_get(other, foreign, &other_main) == MV_OK && other_main.x == 0);
    assert(mv_process_camera_set(ctx, process, &foreign) == MV_INVALID_ARGUMENT);
    assert(memcmp(&before, &out, sizeof(out)) == 0);
    assert(mv_camera_close(ctx, main) == MV_INVALID_ARGUMENT);
    assert(mv_camera_close(ctx, second) == MV_OK);
    assert(mv_camera_close(ctx, second) == MV_OK);
    assert(mv_camera_get(ctx, second, &out) == MV_NOT_FOUND);
    assert(mv_camera_put(ctx, second, before) == MV_NOT_FOUND);
    MvCameraRef unissued = second;
    ++unissued.id;
    assert(mv_camera_close(ctx, unissued) == MV_NOT_FOUND);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_OK && selection.id == second.id);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_NOT_FOUND);
    assert(mv_process_camera_set(ctx, process, &second) == MV_NOT_FOUND);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_OK && selection.id == second.id);
    MvCameraRef screen = {0};
    assert(mv_process_camera_set(ctx, process, &screen) == MV_OK);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_OK && !selection.id);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_OK && out.x == 0);
    assert(mv_process_camera_set(ctx, process, NULL) == MV_OK);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_OK && out.x == 30);

    MvCameraViewport region = {2, 3, 5, 6}, clip = {0};
    int present;
    float x, y;
    assert(allocations == 0);
    fail_alloc = 1;
    assert(mv_process_camera_set(ctx, process, &main) == MV_OK);
    assert(mv_process_camera_set(ctx, process, &screen) == MV_OUT_OF_MEMORY);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_OK && selection.id == main.id);
    assert(mv_process_region_set(ctx, process, &region) == MV_OUT_OF_MEMORY);
    assert(mv_process_region_get(ctx, process, &clip, &present) == MV_OK && !present && !clip.width);
    assert(mv_process_scroll_set(ctx, process, -0.0f, 0) == MV_OUT_OF_MEMORY);
    assert(mv_process_scroll_get(ctx, process, &x, &y) == MV_OK && x == 0 && !signbit(x));
    fail_alloc = 0;
    assert(mv_process_scroll_set(ctx, process, -0.0f, 0) == MV_OK && allocations == 1);
    fail_alloc = 1;
    assert(mv_process_region_set(ctx, process, &region) == MV_OK);
    assert(mv_process_camera_set(ctx, process, &screen) == MV_OK);
    assert(mv_process_view_clip(ctx, process, NULL, 100, 100, &clip) == MV_OK);
    assert(clip.x == region.x && clip.y == region.y && clip.width == region.width && clip.height == region.height);
    assert(mv_process_region_set(ctx, process, NULL) == MV_OK);
    assert(mv_process_camera_set(ctx, process, NULL) == MV_OK && allocations == 1);
    assert(mv_process_scroll_get(ctx, process, &x, &y) == MV_OK && x == 0 && signbit(x) && y == 0 && !signbit(y));
    assert(mv_process_scroll_set(ctx, process, 0, 0) == MV_OK && allocations == 0);
    fail_alloc = 0;

    value = before;
    for (unsigned i = 0; i < 500; ++i) {
        MvCameraRef next;
        assert(mv_camera_create(ctx, value, &next) == MV_OK && next.id > second.id);
        if (i % 2 == 0) assert(mv_camera_close(ctx, next) == MV_OK);
        second = next;
    }
    int killed;
    assert(mv_process_region_set(ctx, process, &region) == MV_OK);
    int before_retire = allocations;
    assert(mv_process_kill(ctx, process, &killed) == MV_OK && killed);
    assert(mv_process_camera_set(ctx, process, NULL) == MV_NOT_FOUND);
    assert(mv_process_camera_get(ctx, process, &selection) == MV_NOT_FOUND);
    assert(mv_process_camera_resolve(ctx, process, &out) == MV_NOT_FOUND);
    assert(mv_process_tick(ctx) == MV_OK && allocations == before_retire - 1);
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &process) == MV_OK);
    assert(mv_process_camera_set(ctx, process, &screen) == MV_OK);
    mv_context_destroy(other);
    mv_context_destroy(ctx);
    assert(allocations == 0);
    return 0;
}
