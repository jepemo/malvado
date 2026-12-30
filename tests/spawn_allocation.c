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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "malvado/platform.h"
#include "runner/runtime.h"
#include "core/process_manager.h"

static size_t allocation_count, fail_at;
static int armed, succeeded, fail_native;
static int graphics_budget = -1, spawn_graphics_budget = -1;
static int arm_after_graphics;

MvResult test_process_spawn_prepared(MvContext *ctx, MvProcessId creator, MvProcessId owner,
                                    int64_t priority, MvProcessStep step, MvProcessDestroy destroy,
                                    void *user, MvProcessId *id, MvProcessPrepare prepare, void *draft)
{
    if (fail_native) return MV_OUT_OF_MEMORY;
    MvProcessId next;
    assert(mv_process_next_id(ctx, &next) == MV_OK);
    MvResult result = malvado_process_spawn_prepared(ctx, creator, owner, priority, step, destroy,
                                                     user, id, prepare, draft);
    if (result != MV_OK) {
        MvProcessStatus status;
        assert(mv_process_status(ctx, next, &status) == MV_NOT_FOUND);
        MvProcessId after;
        assert(mv_process_next_id(ctx, &after) == MV_OK && after == next);
    }
    return result;
}

static int fail_graphics(void)
{
    return graphics_budget >= 0 && graphics_budget-- == 0;
}

static void *after_graphics_allocation(void *ptr)
{
    if (ptr && arm_after_graphics) {
        arm_after_graphics = 0;
        allocation_count = 0;
        armed = 1;
    }
    return ptr;
}

void *test_graphics_calloc(size_t count, size_t size)
{
    return fail_graphics() ? NULL : after_graphics_allocation(calloc(count, size));
}

void *test_graphics_realloc(void *ptr, size_t size)
{
    return fail_graphics() ? NULL : after_graphics_allocation(realloc(ptr, size));
}

static void *
allocate(void *user, void *ptr, size_t old_size, size_t new_size)
{
    (void)user;
    if (!new_size) {
        free(ptr);
        return NULL;
    }
    if (armed && (!ptr || new_size > old_size) && allocation_count++ >= fail_at)
        return NULL;
    return realloc(ptr, new_size);
}

static int
arm(lua_State *L)
{
    (void)L;
    allocation_count = 0;
    armed = 1;
    graphics_budget = spawn_graphics_budget;
    return 0;
}

static int
disarm(lua_State *L)
{
    int was_armed = armed;
    armed = 0;
    arm_after_graphics = 0;
    fail_native = 0;
    graphics_budget = -1;
    lua_pushboolean(L, was_armed);
    return 1;
}

static int
report(lua_State *L)
{
    succeeded = lua_toboolean(L, 1);
    return 0;
}

static int
arm_graphics(lua_State *L)
{
    (void)L;
    graphics_budget = 0;
    return 0;
}

static int
arm_lua_after_graphics(lua_State *L)
{
    (void)L;
    arm_after_graphics = 1;
    return 0;
}

lua_State *test_lua_newstate(void) { return lua_newstate(allocate, NULL, 0); }
void test_lua_openlibs(lua_State *L, int load, int preload)
{
    luaL_openselectedlibs(L, load, preload);
    lua_pushcfunction(L, arm); lua_setglobal(L, "test_arm");
    lua_pushcfunction(L, disarm); lua_setglobal(L, "test_disarm");
    lua_pushcfunction(L, report); lua_setglobal(L, "test_report");
    lua_pushcfunction(L, arm_graphics); lua_setglobal(L, "test_arm_graphics");
    lua_pushcfunction(L, arm_lua_after_graphics); lua_setglobal(L, "test_arm_lua_after_graphics");
}
void test_lua_close(lua_State *L) { lua_close(L); }
MvContext *test_context_create(double rate, unsigned steps, const char *directory) { return mv_context_create_with_game_dir(rate, steps, directory); }
void test_context_destroy(MvContext *ctx) { mv_context_destroy(ctx); }
int test_window_open(int w, int h, const char *title) { return mv_window_open(w, h, title); }
int test_window_open_options(const MvWindowOptions *options) { return mv_window_open_options(options); }
int test_window_open_game(const MvWindowOptions *options, const MvGameResolution *game) { return mv_window_open_game(options, game); }
int test_window_open_options_resizable(const MvWindowOptions *options, int resizable)
{
    return mv_window_open_options_resizable(options, resizable);
}
int test_window_open_game_resizable(const MvWindowOptions *options,
                                    const MvGameResolution *game, int resizable)
{
    return mv_window_open_game_resizable(options, game, resizable);
}
void test_window_close(void) { mv_window_close(); }

int
main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    char *args[] = {"malvado-run", "--headless", argv[1]};
    if (argc == 3 && strcmp(argv[2], "noalloc") == 0) {
        fail_at = 0;
        armed = succeeded = fail_native = 0;
        assert(malvado_run(3, args) == 0);
        assert(succeeded && !armed);
        return 0;
    }
    assert(argc == 2);
    for (fail_at = 0; fail_at < 256; fail_at++) {
        armed = succeeded = 0;
        assert(malvado_run(3, args) == 0);
        assert(!armed);
        if (succeeded) break;
    }
    assert(fail_at > 0 && fail_at < 256);
    printf("tested %zu Lua allocation failures\n", fail_at);
    fail_at = SIZE_MAX;
    fail_native = 1;
    succeeded = 1;
    assert(malvado_run(3, args) == 0);
    assert(!succeeded && !fail_native && !armed);
    for (spawn_graphics_budget = 0; spawn_graphics_budget < 3; ++spawn_graphics_budget) {
        succeeded = 1;
        assert(malvado_run(3, args) == 0);
        assert(!succeeded && !armed);
    }
    return 0;
}
