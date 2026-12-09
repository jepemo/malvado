/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \\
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
#include <stdlib.h>

#include "malvado/malvado.h"
#if defined(MALVADO_CONTEXT_ALLOCATION_GRAPHICS)
#include "malvado/process_graphics.h"
#elif defined(MALVADO_CONTEXT_ALLOCATION_SCHEDULER)
#include "malvado/process.h"
#endif

static int fail_manager_allocation;
static int fail_assets_allocation;
static int fail_game_info_allocation;
static size_t context_allocations;
static size_t context_allocation_calls;
static void *context_pointers[8];

void *
test_context_malloc(size_t size)
{
    if (fail_assets_allocation && context_allocation_calls == 1) {
        fail_assets_allocation = 0;
        return NULL;
    }
    if (fail_game_info_allocation && context_allocation_calls == 2) {
        fail_game_info_allocation = 0;
        return NULL;
    }
    void *ptr = malloc(size);
    if (ptr) {
        ++context_allocation_calls;
        assert(context_allocations < sizeof(context_pointers) / sizeof(context_pointers[0]));
        context_pointers[context_allocations++] = ptr;
    }
    return ptr;
}

void
test_context_free(void *ptr)
{
    if (ptr) {
        for (size_t i = 0; i < context_allocations; ++i) {
            if (context_pointers[i] == ptr) {
                context_pointers[i] = context_pointers[--context_allocations];
                break;
            }
        }
    }
    free(ptr);
}

void *
test_process_calloc(size_t count, size_t size)
{
    if (fail_manager_allocation) {
        fail_manager_allocation = 0;
        return NULL;
    }
    return calloc(count, size);
}

static MvContext *
create_context(void)
{
#if defined(MALVADO_CONTEXT_ALLOCATION_GRAPHICS)
    return mv_process_graphics_context_create_with_game_dir(60, 5, ".");
#elif defined(MALVADO_CONTEXT_ALLOCATION_SCHEDULER)
    return mv_process_context_create_with_game_dir(60, 5, ".");
#else
    return mv_context_create_with_game_dir(60, 5, ".");
#endif
}

static MvContext *
create_context_with_info(const MvGameInfo *info)
{
#if defined(MALVADO_CONTEXT_ALLOCATION_GRAPHICS)
    return mv_process_graphics_context_create_with_game_dir_and_info(60, 5, ".", info);
#elif defined(MALVADO_CONTEXT_ALLOCATION_SCHEDULER)
    return mv_process_context_create_with_game_dir_and_info(60, 5, ".", info);
#else
    return mv_context_create_with_game_dir_and_info(60, 5, ".", info);
#endif
}

int
main(void)
{
    assert(getenv("MALVADO_ASSETS_DIR"));
    fail_assets_allocation = 1;
    assert(!create_context());
    assert(!fail_assets_allocation);
    assert(context_allocation_calls == 1);
    assert(context_allocations == 0);

    context_allocation_calls = 0;
    fail_manager_allocation = 1;
    assert(!create_context());
    assert(!fail_manager_allocation);
    assert(context_allocation_calls == 2);
    assert(context_allocations == 0);

    context_allocation_calls = 0;
    MvGameInfo info = {"test", "1", "test.id"};
    fail_game_info_allocation = 1;
    assert(!create_context_with_info(&info));
    assert(!fail_game_info_allocation);
    assert(context_allocations == 0);

    context_allocation_calls = 0;
    MvContext *with_info = create_context_with_info(&info);
    assert(with_info);
    MvGameInfo copied = {0};
    size_t before_query = context_allocation_calls;
    assert(mv_game_info(with_info, &copied) == MV_OK);
    assert(context_allocation_calls == before_query);
    assert(copied.name && copied.version && copied.id);
    mv_context_destroy(with_info);
    assert(context_allocations == 0);

    MvContext *ctx = create_context();
    assert(ctx);
    mv_context_destroy(ctx);
    assert(context_allocations == 0);
    return 0;
}
