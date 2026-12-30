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
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "malvado/malvado.h"
#include "malvado/platform.h"
#include "runner/runtime.h"
#include "core/process_manager.h"

enum Failure { NONE, CONTEXT, LUA_STATE, BOOTSTRAP, WINDOW };
static enum Failure failure;
static int contexts_created, contexts_destroyed, states_created, states_closed;
static int windows_opened, windows_closed;
static int options_window_attempts;
static int game_window_attempts;
static int resizable_window_attempts;
static int last_resizable;

MvResult test_process_spawn_prepared(MvContext *ctx, MvProcessId creator, MvProcessId owner,
                                    int64_t priority, MvProcessStep step, MvProcessDestroy destroy,
                                    void *user, MvProcessId *id, MvProcessPrepare prepare, void *draft)
{
    return malvado_process_spawn_prepared(ctx, creator, owner, priority, step, destroy, user,
                                          id, prepare, draft);
}

MvContext *test_context_create(double rate, unsigned steps, const char *directory)
{
    if (failure == CONTEXT) return NULL;
    MvContext *ctx = mv_context_create_with_game_dir(rate, steps, directory);
    if (ctx) contexts_created++;
    return ctx;
}

void test_context_destroy(MvContext *ctx)
{
    if (ctx) contexts_destroyed++;
    mv_context_destroy(ctx);
}

lua_State *test_lua_newstate(void)
{
    if (failure == LUA_STATE) return NULL;
    lua_State *L = luaL_newstate();
    if (L) states_created++;
    return L;
}

void test_lua_openlibs(lua_State *L, int load, int preload)
{
    if (failure == BOOTSTRAP) {
        luaL_error(L, "injected bootstrap failure");
        return;
    }
    luaL_openselectedlibs(L, load, preload);
}

void test_lua_close(lua_State *L)
{
    if (L) states_closed++;
    lua_close(L);
}

int test_window_open(int width, int height, const char *title)
{
    if (failure == WINDOW) return 0;
    int opened = mv_window_open(width, height, title);
    if (opened) windows_opened++;
    return opened;
}

int test_window_open_options(const MvWindowOptions *options)
{
    options_window_attempts++;
    last_resizable = 1;
    if (failure == WINDOW) return 0;
    int opened = mv_window_open_options(options);
    if (opened) windows_opened++;
    return opened;
}

int test_window_open_game(const MvWindowOptions *options, const MvGameResolution *game)
{
    game_window_attempts++;
    last_resizable = 1;
    if (failure == WINDOW) return 0;
    int opened = mv_window_open_game(options, game);
    if (opened) windows_opened++;
    return opened;
}

int test_window_open_options_resizable(const MvWindowOptions *options, int resizable)
{
    resizable_window_attempts++;
    last_resizable = resizable;
    if (failure == WINDOW) return 0;
    int opened = mv_window_open_options_resizable(options, resizable);
    if (opened) windows_opened++;
    return opened;
}

int test_window_open_game_resizable(const MvWindowOptions *options,
                                    const MvGameResolution *game, int resizable)
{
    resizable_window_attempts++;
    last_resizable = resizable;
    if (failure == WINDOW) return 0;
    int opened = mv_window_open_game_resizable(options, game, resizable);
    if (opened) windows_opened++;
    return opened;
}

void test_window_close(void)
{
    windows_closed++;
    mv_window_close();
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    char *headless[] = {"malvado-run", "--headless", argv[1]};
    char *windowed[] = {"malvado-run", argv[1]};
    for (int i = CONTEXT; i <= WINDOW; i++) {
        contexts_created = contexts_destroyed = states_created = states_closed = 0;
        windows_opened = windows_closed = 0;
        failure = (enum Failure)i;
        assert(malvado_run(i == WINDOW ? 2 : 3, i == WINDOW ? windowed : headless) == 1);
        assert(contexts_created == (i == CONTEXT ? 0 : 1));
        assert(states_created == (i >= BOOTSTRAP ? 1 : 0));
        assert(contexts_created == contexts_destroyed);
        assert(states_created == states_closed);
        assert(windows_opened == 0 && windows_closed == 0);
        assert(malvado_debug_context() == NULL);
        failure = NONE;
        assert(malvado_run(3, headless) == 0);
        assert(contexts_created == contexts_destroyed);
        assert(states_created == states_closed);
    }
    char *caught_options[] = {"malvado-run", argv[2]};
    failure = WINDOW;
    options_window_attempts = game_window_attempts = 0;
    assert(malvado_run(2, caught_options) == 1);
    assert(options_window_attempts == 1 && game_window_attempts == 0);
    assert(contexts_created == contexts_destroyed && states_created == states_closed);
    failure = NONE;
    assert(malvado_run(3, headless) == 0);
    assert(contexts_created == contexts_destroyed && states_created == states_closed);

    static const char *const startup_resizable_packets[] = {"v1", "v1;z=0", "v1;z=1"};
    static const int expected_resizable[] = {1, 0, 1};
    for (size_t i = 0; i < sizeof(startup_resizable_packets) /
                            sizeof(startup_resizable_packets[0]); ++i) {
        char startup[64];
        char *args[] = {"malvado-run", startup, argv[2]};
        snprintf(startup, sizeof(startup), "--project-startup=%s",
                 startup_resizable_packets[i]);
        resizable_window_attempts = options_window_attempts = 0;
        failure = WINDOW;
        assert(malvado_run(3, args) == 1);
        assert(last_resizable == expected_resizable[i]);
        assert(options_window_attempts + resizable_window_attempts == 1);
    }
    {
        char *override[] = {"malvado-run", "--project-startup=v1;z=0", argv[3]};
        options_window_attempts = resizable_window_attempts = 0;
        failure = WINDOW;
        assert(malvado_run(3, override) == 1);
        assert(last_resizable == 1);
        assert(options_window_attempts + resizable_window_attempts == 1);
    }

#ifndef __ANDROID__
    char *caught_game[] = {"malvado-run", "--project-startup=v1;q=80,60,i", argv[2]};
    failure = WINDOW;
    game_window_attempts = 0;
    options_window_attempts = 0;
    assert(malvado_run(3, caught_game) == 1);
    assert(game_window_attempts == 1 && options_window_attempts == 0);
    assert(contexts_created == contexts_destroyed && states_created == states_closed);
    failure = NONE;
    assert(malvado_run(3, headless) == 0);
    assert(contexts_created == contexts_destroyed && states_created == states_closed);
#endif

    static const char *const invalid_resolution_packets[] = {
        "v1;q=4294967616,200,i", "v1;q=+320,200,i", "v1;q=-320,200,i",
        "v1;q= 320,200,i", "v1;q=320,200 ,i", "v1;q=320,200,i ",
        "v1;q=320;200;i", "v1;q=320,200,integer", "v1;q=00000,200,i"
    };
    for (size_t i = 0; i < sizeof(invalid_resolution_packets) / sizeof(invalid_resolution_packets[0]); ++i) {
        char startup[128];
        char *invalid[] = {"malvado-run", startup, argv[1]};
        snprintf(startup, sizeof(startup), "--project-startup=%s", invalid_resolution_packets[i]);
        unsigned contexts_before = contexts_created, states_before = states_created;
        assert(malvado_run(3, invalid) == 2);
        assert(contexts_created == contexts_before || contexts_created == contexts_before + 1);
        assert(contexts_created == contexts_destroyed);
        assert(states_created == states_before && windows_opened == windows_closed);
    }
    return 0;
}
