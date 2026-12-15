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
#include <limits.h>
#include <stdlib.h>
#include "malvado/collision.h"

static int fail_allocation;

void malvado_test_world_counters(MvCollisionWorld *world, size_t high_id, uint64_t revision);
uint64_t malvado_test_world_revision(const MvCollisionWorld *world);

void *test_collision_malloc(size_t size)
{
    return fail_allocation ? NULL : malloc(size);
}

void *test_collision_calloc(size_t count, size_t size)
{
    return fail_allocation ? NULL : calloc(count, size);
}

void *test_collision_realloc(void *ptr, size_t size)
{
    return fail_allocation ? NULL : realloc(ptr, size);
}

int
main(void)
{
    fail_allocation = 1;
    assert(!mv_collision_world_create());
    fail_allocation = 0;
    MvCollisionWorld *world = mv_collision_world_create();
    assert(world);
    size_t id = 99;
    fail_allocation = 1;
    assert(!mv_collision_world_add_rect(world, (MvRect){0, 0, 4, 4}, &id));
    assert(id == 99);
    fail_allocation = 0;
    for (int i = 0; i < 16; ++i)
        assert(mv_collision_world_add_rect(world, (MvRect){i * 10, 0, 4, 4}, &id));
    fail_allocation = 1;
    id = 99;
    assert(!mv_collision_world_add_rect(world, (MvRect){-10, 0, 4, 4}, &id));
    assert(id == 99);
    MvCollisionShape shape = {.kind = MV_COLLISION_CIRCLE, .radius = 1};
    assert(mv_collision_world_query(world, shape, (MvCollisionTransform){1, 1, 0, 1}, &id) == 1);
    assert(id == 1);
    size_t total = 99;
    MvCollisionWorldRect entry = {.id = 99};
    assert(mv_collision_world_rects(world, &entry, 1, &total) == MV_OUT_OF_MEMORY);
    assert(entry.id == 99 && total == 99);
    assert(mv_collision_world_overlap_all(world, shape, (MvCollisionTransform){1, 1, 0, 1},
                                          &id, 1, &total) == MV_OUT_OF_MEMORY);
    assert(id == 1 && total == 99);
    assert(mv_collision_world_rects(world, NULL, 0, &total) == MV_OK && total == 16);
    assert(malvado_test_world_revision(world) == 16);
    fail_allocation = 0;
    assert(mv_collision_world_add_rect(world, (MvRect){-10, 0, 4, 4}, &id));
    assert(id == 17);
    malvado_test_world_counters(world, INT_MAX - 1, 100);
    MvRect rect = {-20, 0, 4, 4};
    assert(mv_collision_world_add_rect(world, rect, &id) && id == INT_MAX);
    assert(mv_collision_world_remove_rect(world, id) == 1);
    assert(malvado_test_world_revision(world) == 102);
    assert(!mv_collision_world_add_rect(world, rect, &id) && id == INT_MAX);
    assert(mv_collision_world_update_rect(world, 17, (MvRect){-11, 0, 4, 4}) == 1);
    assert(malvado_test_world_revision(world) == 103);
    malvado_test_world_counters(world, INT_MAX, UINT64_MAX);
    assert(mv_collision_world_update_rect(world, 17, (MvRect){-11, 0, 4, 4}) == 1);
    assert(mv_collision_world_update_rect(world, 17, rect) == -1);
    assert(mv_collision_world_remove_rect(world, 17) == -1);
    assert(malvado_test_world_revision(world) == UINT64_MAX);
    assert(mv_collision_world_get_rect(world, 17, &rect) == 1 && rect.x == -11);
    mv_collision_world_destroy(world);
    return 0;
}
