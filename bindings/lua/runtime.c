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

#include "malvado/text.h"
#include "malvado/storage.h"
#include "platform/render_internal.h"
#include "platform/presentation_internal.h"
#include "platform/log_internal.h"
#include <stdint.h>
#include <inttypes.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#include <errno.h>
#endif
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "malvado/platform.h"
#include "malvado/camera.h"
#include "malvado/animation.h"
#include "malvado/collision.h"
#ifdef MALVADO_BUILD_ASSETS
#include "malvado/atlas.h"
#include "malvado/fpg.h"
#include "malvado/asset.h"
#endif
#include "globals.h"
#include "core/camera_internal.h"
#include "core/context_internal.h"
#include "core/game_path.h"
#include "core/process.h"
#include "core/process_manager.h"
#include "core/process_graphics.h"
#include "core/schedule.h"
#include "malvado/malvado.h"
#include "malvado/timing.h"
#include "malvado/graphic.h"
#include "malvado/color.h"
#include "malvado/palette.h"
#include "runner/runtime.h"
#include "json.h"
#include "core/storage_internal.h"

enum { LUA_SIMULATION_HZ = 60, LUA_FADE_MAX_TICKS = 1000000 };

typedef enum {
    PROCESS_RUNNING,
    PROCESS_SLEEPING,
    PROCESS_FROZEN,
    PROCESS_KILLED
} ProcessState;

typedef struct { MvCamera value; MvCameraRef reference; MvProcessRef target; int closed, owned, target_ref; } LuaCamera;

typedef struct {
    lua_Integer id;
    lua_Integer type_id;
    lua_State *thread;
    int thread_ref;
    int self_ref;
    int draw_resources_ref;
    lua_Integer parent_id;
    lua_Integer priority;
    ProcessState state;
    MvCadence cadence;
    uint64_t last_activation_tick;
    double delta;
    int first;
    int legacy_frame;
    int alive;
} Process;
typedef struct {
    lua_State *L;
    MvContext *context;
    int storage_used;
    MvRuntimeId runtime_id;
    Process *items;
    size_t count, capacity;
    int active, headless, started, failed, window, audio;
    int game_live, virtual_resolution;
    lua_Integer default_fps;
    int in_tick, paused, step_requested;
    int width, height, game_width, game_height;
    int resize_pending, resize_committed;
    lua_State *active_thread;
    lua_Integer active_id;
    lua_Integer closing_id;
    lua_State *closing_thread;
    lua_Integer next_process_id;
    lua_Integer next_type_id;
    lua_Integer next_text_id;
    uint32_t debug_override_mask, debug_override_enabled;
    int debug_override;
    LuaCamera main_camera;
    MvDrawState draw;
    MvFadeQueue fade;
} Engine;
static Engine engine;
static MalvadoDebugHook debug_hook;
static void *debug_user;
static MalvadoDebugHook debug_frame_hook;
static void *debug_frame_user;
static MalvadoWatchFrameHook watch_frame_hook;
static void *watch_frame_user;
static MalvadoWatchCloseHook watch_close_hook;
static void *watch_close_user;
static MvStepResult lua_process_step(MvContext *ctx, MvProcessId id, void *user);
static void lua_process_destroy(void *user);
static void update_cameras(lua_State *L);
static uint32_t startup_debug_mask, startup_debug_enabled;
static int startup_debug_override;
static int startup_width, startup_height, startup_fps;
static int startup_has_width, startup_has_height, startup_has_fps;
static MvGameResolution startup_game_resolution;
static int startup_has_game_resolution;
static MvWindowMode startup_window_mode = MV_WINDOW_MODE_WINDOWED;
static int startup_has_window_mode;
static int startup_resizable = 1;
static int startup_has_resizable;
static MvWindowMode startup_cli_window_mode = MV_WINDOW_MODE_WINDOWED;
static int startup_has_cli_window_mode;
static char *startup_title, *startup_name, *startup_assets;
static char *startup_storage_id, *startup_storage_directory;
static void check_arity(lua_State *L, int minimum, int maximum, const char *signature);

static void
clear_startup_manifest(void)
{
    free(startup_title);
    free(startup_name);
    free(startup_assets);
    free(startup_storage_id);
    free(startup_storage_directory);
    startup_title = startup_name = startup_assets = NULL;
    startup_storage_id = startup_storage_directory = NULL;
    startup_width = startup_height = startup_fps = 0;
    startup_has_width = startup_has_height = startup_has_fps = 0;
    startup_game_resolution = (MvGameResolution){0};
    startup_has_game_resolution = 0;
    startup_window_mode = MV_WINDOW_MODE_WINDOWED;
    startup_has_window_mode = 0;
    startup_resizable = 1;
    startup_has_resizable = 0;
    startup_cli_window_mode = MV_WINDOW_MODE_WINDOWED;
    startup_has_cli_window_mode = 0;
}

/* Private loader hook: startup options are applied first; this exact mask patch
 * is applied immediately before the initializer runs. The runner consumes the
 * staged patch into its per-run state at entry, so a failed or no-start run
 * cannot leak it into the next invocation in the same host process. */
int
malvado_lua_debug_override(uint32_t mask, uint32_t enabled)
{
    if ((mask & ~((uint32_t)MV_DEBUG_ALL)) || (enabled & ~mask)) return 0;
    startup_debug_mask = mask;
    startup_debug_enabled = enabled;
    startup_debug_override = 1;
    return 1;
}

/* Consume the staged override into this run. Every malvado_run exit path runs
 * after this, so the statics never outlive the invocation that staged them. */
static void
consume_startup_debug_override(void)
{
    engine.debug_override = startup_debug_override;
    engine.debug_override_mask = startup_debug_mask;
    engine.debug_override_enabled = startup_debug_enabled;
    startup_debug_override = 0;
}

static const char *const diagnostic_levels[] = {"trace", "debug", "info", "warn", "error", "off"};

static int
diagnostic_level_name(const char *name, size_t length, int allow_off)
{
    for (int i = 0; i < (allow_off ? 6 : 5); ++i)
        if (strlen(diagnostic_levels[i]) == length &&
            memcmp(name, diagnostic_levels[i], length) == 0) return i;
    return -1;
}

static int
diagnostic_level(lua_State *L, int index, int allow_off)
{
    luaL_checktype(L, index, LUA_TSTRING);
    size_t length;
    const char *name = lua_tolstring(L, index, &length);
    int level = diagnostic_level_name(name, length, allow_off);
    if (level >= 0) return level;
    luaL_argerror(L, index, allow_off ? "expected trace, debug, info, warn, error, or off" : "expected trace, debug, info, warn, or error");
    return -1;
}

static MvResult
diagnostic_apply_level(MvContext *context, int level, int headless)
{
    MvResult result = mv_diagnostic_set_level(context, (MvDiagnosticLevel)level);
    if (result == MV_OK && !headless)
        malvado_platform_lua_log_level_set(level);
    return result;
}

static int
diagnostic_log(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 3, "expected level and message");
    int level = diagnostic_level(L, 1, 0);
    luaL_checktype(L, 2, LUA_TSTRING);
    size_t length;
    const char *message = lua_tolstring(L, 2, &length);
    MvResult result = mv_diagnostic_log(engine.context, (MvDiagnosticLevel)level,
                                       MV_DIAG_ORIGIN_GAME_LUA, message, length);
    if (result != MV_OK) return luaL_error(L, "diagnostic log failed (%d)", result);
    return 0;
}

static int
diagnostic_set_level(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 1, 2, "expected one log level");
    int level = diagnostic_level(L, 1, 1);
    MvResult result = diagnostic_apply_level(engine.context, level, engine.headless);
    if (result != MV_OK) return luaL_error(L, "set log level failed (%d)", result);
    return 0;
}

static void
diagnostic_push_uint(lua_State *L, uint64_t value)
{
    lua_pushinteger(L, value > (uint64_t)LUA_MAXINTEGER ? LUA_MAXINTEGER : (lua_Integer)value);
}

static int
diagnostic_level_get(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 0, 1, "expected no arguments");
    MvDiagnosticLevel level;
    MvResult result = mv_diagnostic_get_level(engine.context, &level);
    if (result != MV_OK) return luaL_error(L, "get log level failed (%d)", result);
    lua_pushstring(L, diagnostic_levels[level]);
    return 1;
}

static int
diagnostic_stats(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 0, 1, "expected no arguments");
    MvDiagnosticSnapshot core = {.size = sizeof(core), .version = 1};
    MvPlatformDiagnosticSnapshot platform = {.size = sizeof(platform), .version = 1};
    MvResult result = mv_diagnostic_snapshot(engine.context, &core);
    if (result != MV_OK) return luaL_error(L, "diagnostic snapshot failed (%d)", result);
    result = mv_platform_diagnostic_snapshot(&platform);
    if (result != MV_OK) return luaL_error(L, "platform diagnostic snapshot failed (%d)", result);
    lua_createtable(L, 0, 7);
    lua_createtable(L, 0, 3);
    char identity[49];
    (void)snprintf(identity, sizeof(identity), "%016" PRIx64 "%016" PRIx64 "%016" PRIx64,
                   core.runtime.high, core.runtime.low, core.runtime.sequence);
    lua_pushstring(L, identity); lua_setfield(L, -2, "id");
    diagnostic_push_uint(L, core.monotonic_time_ms); lua_setfield(L, -2, "time_ms");
    lua_pushboolean(L, core.timestamp_available != 0); lua_setfield(L, -2, "timestamp_available");
    lua_setfield(L, -2, "runtime");
    lua_createtable(L, 0, 2);
    diagnostic_push_uint(L, core.planned_ticks); lua_setfield(L, -2, "planned");
    diagnostic_push_uint(L, core.actual_ticks); lua_setfield(L, -2, "actual");
    lua_setfield(L, -2, "tick");
    lua_createtable(L, 0, 4);
    diagnostic_push_uint(L, core.live_processes); lua_setfield(L, -2, "total");
    diagnostic_push_uint(L, core.running_processes); lua_setfield(L, -2, "running");
    diagnostic_push_uint(L, core.sleeping_processes); lua_setfield(L, -2, "sleeping");
    diagnostic_push_uint(L, core.frozen_processes); lua_setfield(L, -2, "frozen");
    lua_setfield(L, -2, "processes");
    if (core.callback_active && core.current_process != 0) {
        MvProcessRef reference = {core.runtime, core.current_process};
        MvProcessInfo process;
        if (mv_process_info(engine.context, reference, &process) == MV_OK) {
            lua_createtable(L, 0, 4);
            diagnostic_push_uint(L, process.id); lua_setfield(L, -2, "id");
            diagnostic_push_uint(L, process.parent); lua_setfield(L, -2, "parent");
            diagnostic_push_uint(L, process.type); lua_setfield(L, -2, "type");
            static const char *const statuses[] = {"running", "sleeping", "frozen"};
            if (process.status >= MV_PROCESS_RUNNING && process.status <= MV_PROCESS_FROZEN) {
                lua_pushstring(L, statuses[process.status]); lua_setfield(L, -2, "status");
            }
            lua_setfield(L, -2, "process");
        }
    }
    lua_createtable(L, 0, 5);
    diagnostic_push_uint(L, core.successful_publications); lua_setfield(L, -2, "spawned");
    diagnostic_push_uint(L, core.logical_deaths); lua_setfield(L, -2, "terminated");
    diagnostic_push_uint(L, core.native_callbacks); lua_setfield(L, -2, "native_callbacks");
    diagnostic_push_uint(L, core.planned_ticks); lua_setfield(L, -2, "planned_ticks");
    lua_pushnumber(L, core.dropped_seconds * 1000.0); lua_setfield(L, -2, "dropped_ms");
    lua_setfield(L, -2, "scheduler");
    lua_createtable(L, 0, 1);
    diagnostic_push_uint(L, core.queued_messages); lua_setfield(L, -2, "pending");
    lua_setfield(L, -2, "messages");
    lua_createtable(L, 0, 7);
    diagnostic_push_uint(L, core.owned_resources); lua_setfield(L, -2, "managed");
    if (platform.availability & MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE) {
        lua_createtable(L, 0, 2);
        diagnostic_push_uint(L, platform.textures); lua_setfield(L, -2, "textures");
        diagnostic_push_uint(L, platform.fonts); lua_setfield(L, -2, "fonts");
        lua_setfield(L, -2, "window");
    }
    if (platform.availability & MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE) {
        lua_createtable(L, 0, 3);
        diagnostic_push_uint(L, platform.decoded_sound_samples); lua_setfield(L, -2, "decoded_sound_samples");
        diagnostic_push_uint(L, platform.music_streams); lua_setfield(L, -2, "music_streams");
        diagnostic_push_uint(L, platform.sound_instances); lua_setfield(L, -2, "sound_instances");
        lua_setfield(L, -2, "audio");
    }
    lua_setfield(L, -2, "resources");
    if (platform.availability & MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE) {
        lua_createtable(L, 0, 2);
        diagnostic_push_uint(L, platform.window_end_calls); lua_setfield(L, -2, "frames");
        if (core.availability & MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE) {
            diagnostic_push_uint(L, core.retained_commands); lua_setfield(L, -2, "retained_commands");
        }
        lua_setfield(L, -2, "rendering");
    }
    return 1;
}

static const char *const debug_names[] = {
    "fps", "stats", "colliders", "world", "bounds", "pivots", "process_ids"
};

static int
debug_value(lua_State *L, int index, uint32_t *mask, uint32_t *enabled)
{
    index = lua_absindex(L, index);
    *mask = *enabled = 0;
    if (lua_type(L, index) == LUA_TBOOLEAN) {
        *mask = MV_DEBUG_ALL;
        if (lua_toboolean(L, index)) *enabled = MV_DEBUG_DEFAULT;
        return 0;
    }
    luaL_checktype(L, index, LUA_TTABLE);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        if (lua_type(L, -2) != LUA_TSTRING)
            return luaL_error(L, "debug option names must be strings");
        size_t length;
        const char *key = lua_tolstring(L, -2, &length);
        int found = -1;
        for (size_t i = 0; i < sizeof(debug_names) / sizeof(debug_names[0]); ++i)
            if (strlen(debug_names[i]) == length && memcmp(key, debug_names[i], length) == 0)
                found = (int)i;
        if (found < 0)
            return luaL_error(L, "unknown debug option");
        if (lua_type(L, -1) != LUA_TBOOLEAN)
            return luaL_error(L, "debug options must be booleans");
        uint32_t bit = UINT32_C(1) << found;
        *mask |= bit;
        if (lua_toboolean(L, -1)) *enabled |= bit;
        lua_pop(L, 1);
    }
    return 0;
}

static int
debug_set(lua_State *L)
{
    check_arity(L, 1, 1, "set_debug(options)");
    uint32_t mask, enabled;
    debug_value(L, 1, &mask, &enabled);
    MvResult result = mv_debug_set(engine.context, mask, enabled);
    if (result != MV_OK) return luaL_error(L, "set debug config failed (%d)", result);
    return 0;
}

static int
debug_config(lua_State *L)
{
    check_arity(L, 0, 0, "debug_config()");
    uint32_t enabled;
    MvResult result = mv_debug_config(engine.context, &enabled);
    if (result != MV_OK) return luaL_error(L, "get debug config failed (%d)", result);
    lua_createtable(L, 0, 7);
    for (size_t i = 0; i < sizeof(debug_names) / sizeof(debug_names[0]); ++i) {
        lua_pushboolean(L, (enabled & (UINT32_C(1) << i)) != 0);
        lua_setfield(L, -2, debug_names[i]);
    }
    return 1;
}

typedef struct { lua_Integer id; } LuaProcessHandle;
typedef struct {
    lua_Integer id, parent;
    int reason, collision_invalid, native_sprite;
    MvProcessRef reference;
} LuaSelf;
typedef struct { int x, y, width, height; } LuaRegion;
typedef struct { float x, y; } LuaScroll;
typedef struct {
    MvImage *image;
    MvResource *resource;
    double pivot_x, pivot_y;
    int dynamic_center, reload_metadata;
} LuaImage;
typedef struct {
    MvCollisionShape shape;
    MvColor color;
    int top_left, sprite;
    MvImageRegion region;
    double pivot_x, pivot_y;
} LuaGraphic;
typedef struct { MvAnimation *sequence; MvCollisionShape shape; } LuaAnimation;
typedef struct { MvSound *sound; MvResource *resource; } LuaSound;
typedef struct { MvSound *alias; int slot; } LuaVoice;
typedef struct { MvMusic *music; MvResource *resource; } LuaMusic;
typedef struct { MvFont *font; MvResource *resource; } LuaFont;
typedef struct { MvPalette *value; } LuaPalette;
static LuaPalette *check_palette(lua_State *L, int index);
static const char *read_asset_file(lua_State *L, const char *path,
                                   const char *resolved, size_t *length);
typedef struct { int rows, columns, count, directory; } LuaLegacySheet;
#ifndef _WIN32
typedef struct { char **names; size_t count; } LuaDirectoryEntries;
#endif
#ifdef MALVADO_BUILD_ASSETS
typedef struct { MvAtlas *atlas; MvResource *resource; } LuaAtlas;
typedef struct { MvFpg *fpg; int transparent_zero; } LuaFpg;
typedef struct { MvFpgManifest *manifest; } LuaFpgManifest;
#endif

MvContext *
malvado_debug_context(void)
{
    return engine.context;
}

static MvSignal
core_signal(ProcessState state)
{
    switch (state) {
    case PROCESS_RUNNING: return MV_SIGNAL_WAKEUP;
    case PROCESS_SLEEPING: return MV_SIGNAL_SLEEP;
    case PROCESS_FROZEN: return MV_SIGNAL_FREEZE;
    case PROCESS_KILLED: return MV_SIGNAL_KILL;
    }
    return MV_SIGNAL_KILL;
}

void
malvado_debug_set_hook(MalvadoDebugHook hook, void *user)
{
    debug_hook = hook;
    debug_user = user;
    if (!hook) {
        engine.paused = 0;
        engine.step_requested = 0;
    }
}


void
malvado_debug_set_frame_hook(MalvadoDebugHook hook, void *user)
{
    debug_frame_hook = hook;
    debug_frame_user = user;
}

void
malvado_watch_set_frame_hook(MalvadoWatchFrameHook hook, void *user)
{
    watch_frame_hook = hook;
    watch_frame_user = user;
}

void
malvado_watch_set_close_hook(MalvadoWatchCloseHook hook, void *user)
{
    watch_close_hook = hook;
    watch_close_user = user;
}

/* Slots are compacted at tick boundaries; public IDs are never reused. */
static Process *
find_process_slot(lua_Integer id)
{
    if (id <= 0)
        return NULL;
    for (size_t i = 0; i < engine.count; i++) {
        if (engine.items[i].alive && engine.items[i].id == id)
            return &engine.items[i];
    }
    return NULL;
}

static Process *
find_process(lua_Integer id)
{
    Process *process = find_process_slot(id);
    if (!process || process->state == PROCESS_KILLED)
        return NULL;
    return process;
}

static void
sync_processes(void)
{
    for (size_t i = 0; i < engine.count; ++i) {
        Process *p = &engine.items[i];
        MvProcessStatus status;
        int64_t priority;
        if (!p->alive) continue;
        if (mv_process_status(engine.context, (MvProcessId)p->id, &status) != MV_OK)
            p->state = PROCESS_KILLED;
        else {
            p->state = status == MV_PROCESS_RUNNING ? PROCESS_RUNNING :
                       status == MV_PROCESS_SLEEPING ? PROCESS_SLEEPING : PROCESS_FROZEN;
            if (mv_process_priority(engine.context, (MvProcessId)p->id, &priority) == MV_OK)
                p->priority = priority;
        }
    }
}

int
malvado_debug_snapshot(MalvadoProcessInfo *out, size_t capacity,
                       size_t *total, int64_t *tick)
{
    if (!engine.L || engine.in_tick || !total || !tick || (capacity && !out))
        return 0;
    uint64_t game_ticks;
    if (mv_game_ticks(engine.context, &game_ticks) != MV_OK || game_ticks > INT64_MAX)
        return 0;
    sync_processes();
    size_t count = mv_process_count(engine.context);
    if (count > SIZE_MAX / sizeof(MvProcessInfo)) return 0;
    MvProcessInfo *items = count ? malloc(count * sizeof(*items)) : NULL;
    if (count && !items) return 0;
    if (mv_process_snapshot(engine.context, items, count, total) != MV_OK) {
        free(items);
        return 0;
    }
    static const char *names[] = {"running", "sleeping", "frozen"};
    for (size_t i = 0; i < count && i < capacity; ++i) {
        out[i] = (MalvadoProcessInfo){
            (int64_t)items[i].id, (int64_t)items[i].parent,
            (int64_t)items[i].type, items[i].priority,
            items[i].messages, names[items[i].status]
        };
    }
    free(items);
    *tick = (int64_t)game_ticks;
    return 1;
}

int
malvado_debug_signal(int64_t id, const char *signal)
{
    if (!engine.L || engine.in_tick || !signal)
        return 0;
    ProcessState state;
    if (strcmp(signal, "sleep") == 0)
        state = PROCESS_SLEEPING;
    else if (strcmp(signal, "freeze") == 0)
        state = PROCESS_FROZEN;
    else if (strcmp(signal, "wakeup") == 0)
        state = PROCESS_RUNNING;
    else if (strcmp(signal, "kill") == 0)
        state = PROCESS_KILLED;
    else
        return 0;
    int ok = mv_process_signal(engine.context, (MvProcessId)id, core_signal(state), 0) == MV_OK;
    sync_processes();
    return ok;
}

int
malvado_debug_pause(int paused)
{
    if (!engine.L || engine.in_tick || !debug_hook)
        return 0;
    engine.paused = paused != 0;
    engine.step_requested = 0;
    return 1;
}

int
malvado_debug_step(void)
{
    if (!engine.L || engine.in_tick || !engine.paused || !debug_hook)
        return 0;
    engine.step_requested = 1;
    return 1;
}

typedef struct {
    lua_State *state;
    int reference;
} LuaMessage;

static void
release_lua_message(void *data)
{
    LuaMessage *value = data;
    luaL_unref(value->state, LUA_REGISTRYINDEX, value->reference);
    free(value);
}

static lua_Integer
check_process_id(lua_State *L, int index)
{
    LuaSelf *self = luaL_checkudata(L, index, "malvado.process");
    MvProcessId id;
    if (mv_process_ref_resolve(engine.context, self->reference, &id) != MV_OK)
        luaL_error(L, "process handle belongs to another runtime");
    return (lua_Integer)id;
}

static void
check_arity(lua_State *L, int minimum, int maximum, const char *signature)
{
    int arguments = lua_gettop(L);
    if (arguments < minimum || arguments > maximum)
        luaL_error(L, "expected %s", signature);
}

static const char *
check_string(lua_State *L, int index, size_t *length)
{
    luaL_checktype(L, index, LUA_TSTRING);
    return lua_tolstring(L, index, length);
}

static lua_Number
check_number(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TNUMBER);
    return lua_tonumber(L, index);
}

static lua_Integer
to_integer(lua_State *L, int index, int *valid)
{
    if (lua_type(L, index) == LUA_TNUMBER)
        return lua_tointegerx(L, index, valid);
    *valid = 0;
    return 0;
}

static lua_Integer
check_integer(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TNUMBER);
    return luaL_checkinteger(L, index);
}

static const char *
process_status_name(MvProcessStatus status)
{
    static const char *const names[] = {
        [MV_PROCESS_RUNNING] = "running",
        [MV_PROCESS_SLEEPING] = "sleeping",
        [MV_PROCESS_FROZEN] = "frozen",
    };
    return names[status];
}

/* Context belongs to the scheduled coroutine. A nested user coroutine must
 * not borrow the active process of its caller. */
static void
push_current_process(lua_State *L)
{
    if (!engine.active || L != engine.active_thread)
        luaL_error(L, "operation requires a running process");
    Process *process = find_process(engine.active_id);
    MvProcessStatus status;
    if (!process || mv_process_status(engine.context, (MvProcessId)engine.active_id, &status) != MV_OK)
        luaL_error(L, "current process is no longer alive");
    lua_rawgeti(L, LUA_REGISTRYINDEX, process->self_ref);
}

static lua_Integer
check_optional_process_id(lua_State *L, const char *operation)
{
    int arguments = lua_gettop(L);
    if (arguments == 0)
        push_current_process(L);
    else if (arguments != 1)
        return luaL_error(L, "expected %s() or %s(process)", operation, operation);
    return check_process_id(L, 1);
}

static void sync_process_collider(lua_State *L, LuaSelf *self, int fields);
static void raw_option(lua_State *L, int index, const char *name);

enum {
    GAME_MATH_LERP, GAME_MATH_INVERSE_LERP, GAME_MATH_CLAMP, GAME_MATH_WRAP,
    GAME_MATH_REMAP, GAME_MATH_APPROACH, GAME_MATH_NORMALIZE_ANGLE,
    GAME_MATH_LERP_ANGLE, GAME_MATH_ANGLE_DIFFERENCE, GAME_MATH_ANGLE_TOWARDS,
    GAME_MATH_DISPLACEMENT
};

static int
game_math(lua_State *L)
{
    int op = (int)lua_tointeger(L, lua_upvalueindex(1));
    static const char *const names[] = {"lerp", "inverse_lerp", "clamp", "wrap", "remap",
        "approach", "normalize_angle", "lerp_angle", "angle_difference", "angle_towards", "displacement"};
    int count = op == GAME_MATH_REMAP ? 5 : op == GAME_MATH_DISPLACEMENT ? 2 :
        op == GAME_MATH_NORMALIZE_ANGLE ? 1 : op == GAME_MATH_ANGLE_DIFFERENCE ? 2 : 3;
    check_arity(L, count, count, names[op]);
    double v[5] = {0}, out = 0, dx = 0, dy = 0;
    for (int i = 0; i < count; ++i) {
        if (lua_type(L, i + 1) != LUA_TNUMBER || !isfinite(lua_tonumber(L, i + 1)))
            return luaL_error(L, "%s arguments must be finite numbers", names[op]);
        v[i] = lua_tonumber(L, i + 1);
    }
    MvResult r;
    switch (op) {
    case GAME_MATH_LERP: r = mv_lerp(v[0], v[1], v[2], &out); break;
    case GAME_MATH_INVERSE_LERP: r = mv_inverse_lerp(v[0], v[1], v[2], &out); break;
    case GAME_MATH_CLAMP: r = mv_clamp(v[0], v[1], v[2], &out); break;
    case GAME_MATH_WRAP: r = mv_wrap(v[0], v[1], v[2], &out); break;
    case GAME_MATH_REMAP: r = mv_remap(v[0], v[1], v[2], v[3], v[4], &out); break;
    case GAME_MATH_APPROACH: r = mv_approach(v[0], v[1], v[2], &out); break;
    case GAME_MATH_NORMALIZE_ANGLE: r = mv_normalize_angle(v[0], &out); break;
    case GAME_MATH_LERP_ANGLE: r = mv_lerp_angle(v[0], v[1], v[2], &out); break;
    case GAME_MATH_ANGLE_DIFFERENCE: r = mv_angle_difference(v[0], v[1], &out); break;
    case GAME_MATH_ANGLE_TOWARDS: r = mv_angle_towards(v[0], v[1], v[2], &out); break;
    case GAME_MATH_DISPLACEMENT:
        r = mv_displacement(v[0], v[1], &dx, &dy);
        if (r == MV_OK) { lua_pushnumber(L, dx); lua_pushnumber(L, dy); return 2; }
        break;
    default: return luaL_error(L, "invalid math operation");
    }
    if (r != MV_OK) return luaL_error(L, "%s arguments are invalid", names[op]);
    lua_pushnumber(L, out);
    return 1;
}

enum { MOVE_POSITION = 1, MOVE_ANGLE = 2 };

/* A Lua override can differ from the native transform. Do not silently use
 * the hidden native value when the operation reads or writes that field. */
static void
check_movement_transform(lua_State *L, int handle, int mask)
{
    static const char *const names[] = {"x", "y", "angle"};
    if (lua_getiuservalue(L, handle, 1) != LUA_TTABLE)
        luaL_error(L, "process is no longer alive");
    int fields = lua_gettop(L);
    for (unsigned i = 0; i < 3; ++i) {
        if (!(mask & (i == 2 ? MOVE_ANGLE : MOVE_POSITION))) continue;
        raw_option(L, fields, names[i]);
        if (!lua_isnil(L, -1) &&
            (lua_type(L, -1) != LUA_TNUMBER || !isfinite(lua_tonumber(L, -1))))
            luaL_error(L, "process %s must be a finite number", names[i]);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

static MvProcessRef
movement_reference(lua_State *L, lua_Integer id, int mask)
{
    Process *p = find_process(id);
    if (!p) luaL_error(L, "process is no longer alive");
    LuaSelf *self;
    lua_rawgeti(L, LUA_REGISTRYINDEX, p->self_ref);
    self = luaL_checkudata(L, -1, "malvado.process");
    check_movement_transform(L, -1, mask);
    MvProcessRef ref = self->reference;
    lua_pop(L, 1);
    return ref;
}

static void
movement_sync(lua_State *L, lua_Integer id)
{
    Process *p = find_process(id);
    if (!p) luaL_error(L, "process is no longer alive");
    lua_rawgeti(L, LUA_REGISTRYINDEX, p->self_ref);
    LuaSelf *self = luaL_checkudata(L, -1, "malvado.process");
    lua_getiuservalue(L, -1, 1);
    sync_process_collider(L, self, -1);
    lua_pop(L, 2);
}

static void
check_finite_argument(lua_State *L, int index, const char *what)
{
    if (lua_type(L, index) != LUA_TNUMBER || !isfinite(lua_tonumber(L, index)))
        luaL_error(L, "%s must be a finite number", what);
}

static void
read_point(lua_State *L, int index, double *x, double *y)
{
    LuaSelf *handle = luaL_testudata(L, index, "malvado.process");
    if (handle) {
        (void)check_process_id(L, index);
        if (mv_process_position(engine.context, handle->reference, x, y) != MV_OK)
            luaL_error(L, "target process is no longer alive");
        check_movement_transform(L, index, MOVE_POSITION);
        return;
    }
    luaL_checktype(L, index, LUA_TTABLE);
    raw_option(L, index, "x");
    check_finite_argument(L, -1, "point.x");
    *x = lua_tonumber(L, -1);
    lua_pop(L, 1);
    raw_option(L, index, "y");
    check_finite_argument(L, -1, "point.y");
    *y = lua_tonumber(L, -1);
    lua_pop(L, 1);
}

static int
move_operation(lua_State *L, int op, int force_receiver)
{
    static const char *const names[] = {"advance", "move", "move_towards", "turn", "turn_towards"};
    int total = lua_gettop(L);
    int first_is_handle = luaL_testudata(L, 1, "malvado.process") != NULL;
    int contextual_target = 0;
    if (!force_receiver && op == 2 && total == 2 && first_is_handle &&
        lua_type(L, 2) == LUA_TNUMBER) {
        contextual_target = 1;
    } else if (!force_receiver && op == 4) {
        if ((total == 1 && first_is_handle) ||
            (total == 2 && (lua_type(L, 2) == LUA_TNUMBER ||
                            (lua_isnil(L, 2) && first_is_handle))))
            contextual_target = 1;
    }
    int explicit = force_receiver || (first_is_handle && !contextual_target);
    int first = explicit ? 2 : 1;
    int args = total - first + 1;
    int valid_arity = op == 1 || op == 2 ? args == 2 :
        op == 3 ? args == 1 : (args == 1 || args == 2);
    if (!valid_arity) return luaL_error(L, "invalid arguments to %s", names[op]);
    lua_Integer id;
    if (explicit) id = check_process_id(L, 1);
    else {
        push_current_process(L);
        id = check_process_id(L, -1);
        lua_pop(L, 1);
    }
    int mask = op == 3 ? MOVE_ANGLE : MOVE_POSITION;
    if (op == 4 || (op == 0 && (args == 1 || lua_isnil(L, first + 1))))
        mask |= MOVE_ANGLE;
    MvProcessRef ref = movement_reference(L, id, mask);
    MvResult result;
    if (op == 0) {
        check_finite_argument(L, first, "distance");
        double angle, *angle_ptr = NULL;
        if (args == 2 && !lua_isnil(L, first + 1)) {
            check_finite_argument(L, first + 1, "angle"); angle = lua_tonumber(L, first + 1); angle_ptr = &angle;
        }
        result = mv_process_advance(engine.context, ref, lua_tonumber(L, first), angle_ptr);
    } else if (op == 1) {
        check_finite_argument(L, first, "dx"); check_finite_argument(L, first + 1, "dy");
        result = mv_process_move(engine.context, ref, lua_tonumber(L, first), lua_tonumber(L, first + 1));
    } else if (op == 2) {
        double x, y; read_point(L, first, &x, &y);
        check_finite_argument(L, first + 1, "distance");
        result = mv_process_move_towards(engine.context, ref, x, y, lua_tonumber(L, first + 1));
    } else if (op == 3) {
        check_finite_argument(L, first, "angle");
        result = mv_process_turn(engine.context, ref, lua_tonumber(L, first));
    } else {
        double x, y, maximum, *maximum_ptr = NULL; read_point(L, first, &x, &y);
        if (args == 2 && !lua_isnil(L, first + 1)) {
            check_finite_argument(L, first + 1, "max_angle"); maximum = lua_tonumber(L, first + 1); maximum_ptr = &maximum;
        }
        result = mv_process_turn_towards(engine.context, ref, x, y, maximum_ptr);
    }
    if (result != MV_OK) return luaL_error(L, "%s failed (%d)", names[op], result);
    movement_sync(L, id);
    return 0;
}

static int process_advance(lua_State *L) { return move_operation(L, 0, 0); }
static int process_move(lua_State *L) { return move_operation(L, 1, 0); }
static int process_move_towards(lua_State *L) { return move_operation(L, 2, 0); }
static int process_turn(lua_State *L) { return move_operation(L, 3, 0); }
static int process_turn_towards(lua_State *L) { return move_operation(L, 4, 0); }
static int process_method_advance(lua_State *L) { return move_operation(L, 0, 1); }
static int process_method_move(lua_State *L) { return move_operation(L, 1, 1); }
static int process_method_move_towards(lua_State *L) { return move_operation(L, 2, 1); }
static int process_method_turn(lua_State *L) { return move_operation(L, 3, 1); }
static int process_method_turn_towards(lua_State *L) { return move_operation(L, 4, 1); }

static int
point_query(lua_State *L, int op, int force_receiver)
{
    const char *name = op == 0 ? "distance" : op == 1 ? "angle_between" : "direction";
    int top = lua_gettop(L), index = 1;
    double x1, y1, x2, y2, out, dx, dy;
    if (force_receiver) {
        check_arity(L, 2, 2, "process point query with one target");
        luaL_checkudata(L, 1, "malvado.process");
    }
    if (top == 1) {
        push_current_process(L);
        read_point(L, -1, &x1, &y1);
        lua_pop(L, 1);
    } else if (top == 2) {
        read_point(L, 1, &x1, &y1);
        index = 2;
    } else return luaL_error(L, "expected %s(target) or %s(a, b)", name, name);
    read_point(L, index, &x2, &y2);
    MvResult r = op == 0 ? mv_distance(x1, y1, x2, y2, &out) :
        op == 1 ? mv_angle_between(x1, y1, x2, y2, &out) : mv_direction(x1, y1, x2, y2, &dx, &dy);
    if (r != MV_OK) return luaL_error(L, "%s failed (%d)", name, r);
    if (op == 2) { lua_pushnumber(L, dx); lua_pushnumber(L, dy); return 2; }
    lua_pushnumber(L, out); return 1;
}
static int process_distance(lua_State *L) { return point_query(L, 0, 0); }
static int process_angle_between(lua_State *L) { return point_query(L, 1, 0); }
static int process_direction(lua_State *L) { return point_query(L, 2, 0); }
static int process_method_distance(lua_State *L) { return point_query(L, 0, 1); }
static int process_method_angle_between(lua_State *L) { return point_query(L, 1, 1); }
static int process_method_direction(lua_State *L) { return point_query(L, 2, 1); }

static int
receive_message(lua_State *L)
{
    lua_Integer id = check_optional_process_id(L, "recv");
    MvMessage message;
    MvResult result = mv_process_receive(engine.context, (MvProcessId)id, &message);
    if (result == MV_QUEUE_EMPTY) {
        lua_pushnil(L);
        return 1;
    }
    if (result != MV_OK)
        return luaL_error(L, "process is no longer alive");
    switch (message.type) {
    case MV_MESSAGE_BOOLEAN: lua_pushboolean(L, message.value.boolean); break;
    case MV_MESSAGE_INTEGER: lua_pushinteger(L, message.value.integer); break;
    case MV_MESSAGE_NUMBER: lua_pushnumber(L, message.value.number); break;
    case MV_MESSAGE_BYTES:
        lua_pushlstring(L, message.value.bytes.data ? message.value.bytes.data : "", message.value.bytes.size);
        break;
    case MV_MESSAGE_OPAQUE:
        if (message.value.opaque.destroy != release_lua_message) {
            mv_message_release(&message);
            return luaL_error(L, "unsupported native message");
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, ((LuaMessage *)message.value.opaque.data)->reference);
        break;
    }
    mv_message_release(&message);
    return 1;
}

static int
send_message(lua_State *L)
{
    check_arity(L, 2, 2, "send(process, message)");
    lua_Integer id = check_process_id(L, 1);
    if (lua_isnil(L, 2))
        return luaL_error(L, "message must not be nil");
    MvMessage message = {0};
    switch (lua_type(L, 2)) {
    case LUA_TBOOLEAN:
        message.type = MV_MESSAGE_BOOLEAN;
        message.value.boolean = lua_toboolean(L, 2);
        break;
    case LUA_TNUMBER:
        if (lua_isinteger(L, 2)) {
            message.type = MV_MESSAGE_INTEGER;
            message.value.integer = lua_tointeger(L, 2);
        } else {
            message.type = MV_MESSAGE_NUMBER;
            message.value.number = lua_tonumber(L, 2);
        }
        break;
    case LUA_TSTRING: {
        size_t size;
        const char *value = lua_tolstring(L, 2, &size);
        message.type = MV_MESSAGE_BYTES;
        message.value.bytes.data = (void *)value;
        message.value.bytes.size = size;
        break;
    }
    default: {
        if (!find_process(id))
            return luaL_error(L, "non-primitive messages require a Lua recipient");
        LuaMessage *value = malloc(sizeof(*value));
        if (!value) return luaL_error(L, "out of memory creating message");
        lua_pushvalue(L, 2);
        value->reference = luaL_ref(L, LUA_REGISTRYINDEX);
        value->state = engine.L;
        message.type = MV_MESSAGE_OPAQUE;
        message.value.opaque.data = value;
        message.value.opaque.destroy = release_lua_message;
        break;
    }
    }
    MvResult result = mv_process_send(engine.context, (MvProcessId)id, &message);
    if (result != MV_OK) {
        if (message.type == MV_MESSAGE_OPAQUE) mv_message_release(&message);
        if (result == MV_QUEUE_FULL) return luaL_error(L, "message queue is full");
        if (result == MV_NOT_FOUND) return luaL_error(L, "unknown process id");
        return luaL_error(L, "failed to send message");
    }
    return 0;
}

static ProcessState
parse_signal(lua_State *L, int argument)
{
    size_t length;
    const char *signal = check_string(L, argument, &length);
    if (strlen(signal) != length)
        luaL_error(L, "unknown signal");
    if (strcmp(signal, "kill") == 0)
        return PROCESS_KILLED;
    if (strcmp(signal, "sleep") == 0)
        return PROCESS_SLEEPING;
    if (strcmp(signal, "freeze") == 0)
        return PROCESS_FROZEN;
    if (strcmp(signal, "wakeup") == 0)
        return PROCESS_RUNNING;
    luaL_error(L, "unknown signal: %s", signal);
    return PROCESS_KILLED; /* luaL_error does not return. */
}

static void
validate_options(lua_State *L, int index, const char *first, const char *second)
{
    index = lua_absindex(L, index);
    luaL_checktype(L, index, LUA_TTABLE);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        size_t length = 0;
        const char *name = lua_type(L, -2) == LUA_TSTRING ? lua_tolstring(L, -2, &length) : NULL;
        if (!name || strlen(name) != length ||
            (strcmp(name, first) != 0 && (!second || strcmp(name, second) != 0)))
            luaL_error(L, "unknown process option");
        lua_pop(L, 1);
    }
}

static void
raw_option(lua_State *L, int index, const char *name)
{
    index = lua_absindex(L, index);
    lua_pushstring(L, name);
    lua_rawget(L, index);
}

static int
parse_creation_relation(lua_State *L, int argument)
{
    size_t length;
    const char *relation = check_string(L, argument, &length);
    if (strlen(relation) != length)
        return luaL_error(L, "unknown process relation");
    if (strcmp(relation, "creation") == 0) return 1;
    if (strcmp(relation, "ownership") == 0) return 0;
    return luaL_error(L, "unknown process relation");
}

static int active_in_tree(lua_Integer root, int attached_only);

static int
signal_process(lua_State *L)
{
    check_arity(L, 2, 2, "signal(process, signal)");
    lua_Integer id = check_process_id(L, 1);
    ProcessState state = parse_signal(L, 2);
    if (state == PROCESS_KILLED && luaL_testudata(L, 1, "malvado.process")) {
        MvProcessStatus status;
        if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK) {
            lua_pushboolean(L, 0);
            return 1;
        }
    }
    int self_kill = 0;
    if (state == PROCESS_KILLED && engine.active && L == engine.active_thread) {
        self_kill = active_in_tree(id, 1);
        if (self_kill < 0)
            return luaL_error(L, "cannot inspect process tree");
    }
    if (self_kill && !lua_isyieldable(L))
        return luaL_error(L, "cannot kill the active process in a non-yieldable context");
    if (mv_process_signal(engine.context, (MvProcessId)id, core_signal(state), 0) != MV_OK)
        return luaL_error(L, "unknown process id");
    sync_processes();
    if (self_kill)
        return lua_yield(L, 0);
    if (state == PROCESS_KILLED) {
        lua_pushboolean(L, 1);
        return 1;
    }
    return 0;
}

/* Check the same live ownership tree that the current C signal API uses. */
static int
active_in_tree(lua_Integer root, int attached_only)
{
    size_t total = 0;
    if (mv_process_snapshot(engine.context, NULL, 0, &total) != MV_OK)
        return -1;
    if (total > SIZE_MAX / sizeof(MvProcessInfo))
        return -1;
    MvProcessInfo *items = total ? malloc(total * sizeof(*items)) : NULL;
    if (total && !items)
        return -1;
    size_t count = 0;
    if (mv_process_snapshot(engine.context, items, total, &count) != MV_OK || count > total) {
        free(items);
        return -1;
    }
    MvProcessId id = (MvProcessId)engine.active_id;
    int found = 0;
    for (size_t depth = 0; id && depth < count; ++depth) {
        if (id == (MvProcessId)root) {
            found = 1;
            break;
        }
        MvProcessId parent = 0;
        for (size_t i = 0; i < count; ++i) {
            if (items[i].id == id) {
                parent = (!attached_only || items[i].attached) ? items[i].parent : 0;
                break;
            }
        }
        id = parent;
    }
    free(items);
    return found;
}

static int
active_in_creation_tree(lua_Integer root)
{
    size_t count = mv_process_count(engine.context);
    if (count > SIZE_MAX / sizeof(MvProcessInfo)) return -1;
    MvProcessInfo *all = count ? malloc(count * sizeof(*all)) : NULL;
    MvProcessInfo *targets = count ? malloc(count * sizeof(*targets)) : NULL;
    if (count && (!all || !targets)) {
        free(all);
        free(targets);
        return -1;
    }
    size_t total = 0, target_count = 0;
    MvResult snapshot = mv_process_snapshot(engine.context, all, count, &total);
    MvResult result = mv_process_creation_descendants(engine.context, (MvProcessId)root, 0,
                                                       targets, count, &target_count);
    if (snapshot != MV_OK || result != MV_OK || total > count || target_count > count) {
        free(all);
        free(targets);
        return -1;
    }
    MvProcessId current = (MvProcessId)engine.active_id;
    int found = 0;
    for (size_t depth = 0; current && depth < total; ++depth) {
        if (current == (MvProcessId)root) found = 1;
        for (size_t i = 0; i < target_count && !found; ++i)
            if (targets[i].id == current) found = 1;
        if (found) break;
        MvProcessId owner = 0;
        for (size_t i = 0; i < total; ++i) {
            if (all[i].id == current) {
                if (all[i].attached) owner = all[i].parent;
                break;
            }
        }
        current = owner;
    }
    free(all);
    free(targets);
    return found;
}

static int
signal_tree(lua_State *L)
{
    check_arity(L, 2, 3, "signal_tree(process, signal, options?)");
    lua_Integer id = check_process_id(L, 1);
    ProcessState state = parse_signal(L, 2);
    int creation = 1;
    if (!lua_isnoneornil(L, 3)) {
        validate_options(L, 3, "relation", NULL);
        raw_option(L, 3, "relation");
        if (!lua_isnil(L, -1)) {
            creation = parse_creation_relation(L, -1);
        }
        lua_pop(L, 1);
    }
    int self_kill = 0;
    if (state == PROCESS_KILLED && engine.active && L == engine.active_thread) {
        self_kill = creation ? active_in_creation_tree(id) : active_in_tree(id, 0);
        if (self_kill < 0)
            return luaL_error(L, "cannot inspect process tree");
        if (self_kill && !lua_isyieldable(L))
            return luaL_error(L, "cannot kill the active process in a non-yieldable context");
    }
    MvResult result = creation ?
        mv_process_signal_creation_tree(engine.context, (MvProcessId)id, core_signal(state)) :
        mv_process_signal(engine.context, (MvProcessId)id, core_signal(state), 1);
    if (result == MV_OUT_OF_MEMORY) return luaL_error(L, "out of memory signaling process tree");
    if (result == MV_OVERFLOW) return luaL_error(L, "process tree is too large");
    if (result != MV_OK) return luaL_error(L, "unknown process id");
    sync_processes();
    if (self_kill) return lua_yield(L, 0);
    return 0;
}

static int
kill_tree(lua_State *L)
{
    check_arity(L, 1, 2, "kill_tree(process, options?)");
    lua_settop(L, 2);
    lua_pushliteral(L, "kill");
    lua_insert(L, 2);
    return signal_tree(L);
}

static int
set_priority(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments == 1) {
        push_current_process(L);
        lua_insert(L, 1);
    } else if (arguments != 2) {
        return luaL_error(L, "expected set_priority(priority) or set_priority(process, priority)");
    }
    lua_Integer id = check_process_id(L, 1);
    lua_Integer priority = check_integer(L, 2);
    if (mv_process_set_priority(engine.context, (MvProcessId)id, priority) != MV_OK)
        return luaL_error(L, "unknown process id");
    sync_processes();
    return 0;
}

static int
get_priority(lua_State *L)
{
    check_arity(L, 1, 1, "get_priority(process)");
    lua_Integer id = check_process_id(L, 1);
    int64_t priority;
    if (mv_process_priority(engine.context, (MvProcessId)id, &priority) != MV_OK)
        return luaL_error(L, "unknown process id");
    lua_pushinteger(L, priority);
    return 1;
}

static int
kill_process(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments == 0)
        push_current_process(L);
    else if (arguments != 1)
        return luaL_error(L, "expected kill() or kill(process)");
    lua_pushliteral(L, "kill");
    return signal_process(L);
}

static int
process_alive(lua_State *L)
{
    check_arity(L, 1, 1, "alive(process)");
    lua_Integer id = check_process_id(L, 1);
    MvProcessStatus status;
    lua_pushboolean(L, mv_process_status(engine.context, (MvProcessId)id, &status) == MV_OK);
    return 1;
}

static int
process_status(lua_State *L)
{
    check_arity(L, 1, 1, "status(process)");
    lua_Integer id = check_process_id(L, 1);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)id, &status) == MV_OK)
        lua_pushstring(L, process_status_name(status));
    else
        lua_pushliteral(L, "dead");
    return 1;
}

static void push_process_handle(lua_State *L, const MvProcessInfo *info);

static void
push_owner(lua_State *L, lua_Integer id)
{
    size_t count = mv_process_count(engine.context);
    if (count > SIZE_MAX / sizeof(MvProcessInfo))
        luaL_error(L, "too many processes");
    MvProcessInfo *items = lua_newuserdatauv(L, count * sizeof(*items), 0);
    size_t total;
    if (mv_process_snapshot(engine.context, items, count, &total) != MV_OK)
        luaL_error(L, "failed to inspect processes");
    MvProcessId owner = 0;
    for (size_t i = 0; i < count && i < total; ++i)
        if (items[i].id == (MvProcessId)id) owner = items[i].parent;
    for (size_t i = 0; i < count && i < total; ++i) {
        if (items[i].id == owner) {
            push_process_handle(L, &items[i]);
            lua_remove(L, -2);
            return;
        }
    }
    lua_pop(L, 1);
    lua_pushnil(L);
}

static void
set_process_view(lua_State *L, LuaSelf *self, const char *key, int value)
{
    MvResult result;
    if (!strcmp(key, "region")) {
        LuaRegion *region = luaL_testudata(L, value, "malvado.region");
        MvCameraViewport native = region ? (MvCameraViewport){region->x, region->y, region->width, region->height} : (MvCameraViewport){0};
        result = mv_process_region_set(engine.context, self->reference, region ? &native : NULL);
    } else {
        LuaScroll *scroll = luaL_testudata(L, value, "malvado.scroll");
        result = mv_process_scroll_set(engine.context, self->reference, scroll ? scroll->x : 0, scroll ? scroll->y : 0);
    }
    if (result == MV_OUT_OF_MEMORY) luaL_error(L, "out of memory setting process view");
    if (result != MV_OK) luaL_error(L, "cannot set process visual descriptor");
}

static void
push_process_view(lua_State *L, LuaSelf *self, const char *key)
{
    lua_getiuservalue(L, 1, 1);
    int fields = lua_gettop(L);
    raw_option(L, fields, key);
    if (!strcmp(key, "region")) {
        MvCameraViewport value;
        int present;
        if (mv_process_region_get(engine.context, self->reference, &value, &present) != MV_OK)
            luaL_error(L, "process is no longer alive");
        LuaRegion *old = luaL_testudata(L, -1, "malvado.region");
        if (present && old && old->x == value.x && old->y == value.y && old->width == value.width && old->height == value.height) return;
        lua_pop(L, 1);
        if (!present) lua_pushnil(L);
        else {
            LuaRegion *region = lua_newuserdatauv(L, sizeof(*region), 0);
            *region = (LuaRegion){value.x, value.y, value.width, value.height};
            luaL_setmetatable(L, "malvado.region");
        }
    } else {
        float x, y;
        if (mv_process_scroll_get(engine.context, self->reference, &x, &y) != MV_OK)
            luaL_error(L, "process is no longer alive");
        LuaScroll *old = luaL_testudata(L, -1, "malvado.scroll");
        if ((old && old->x == x && old->y == y) || (lua_isnil(L, -1) && x == 0 && y == 0)) return;
        lua_pop(L, 1);
        if (x == 0 && y == 0) lua_pushnil(L);
        else {
            LuaScroll *scroll = lua_newuserdatauv(L, sizeof(*scroll), 0);
            *scroll = (LuaScroll){x, y};
            luaL_setmetatable(L, "malvado.scroll");
        }
    }
    lua_pushstring(L, key);
    lua_pushvalue(L, -2);
    lua_rawset(L, fields);
}

static void
set_process_camera(lua_State *L, LuaSelf *self, int value)
{
    MvCameraRef screen = {0};
    LuaCamera *camera = luaL_testudata(L, value, "malvado.camera");
    const MvCameraRef *selection = lua_isnil(L, value) ? NULL : camera ? &camera->reference : &screen;
    MvResult result = mv_process_camera_set(engine.context, self->reference, selection);
    if (result == MV_OUT_OF_MEMORY) luaL_error(L, "out of memory setting process view");
    if (result != MV_OK)
        luaL_error(L, "camera must be a live camera, nil, or false");
}

static void
push_selected_camera(lua_State *L, LuaSelf *self)
{
    MvCameraRef selection;
    if (mv_process_camera_get(engine.context, self->reference, &selection) != MV_OK)
        luaL_error(L, "process is no longer alive");
    if (!selection.id) { lua_pushboolean(L, 0); return; }
    if (selection.id == 1) { lua_pushnil(L); return; }
    lua_getiuservalue(L, 1, 1);
    raw_option(L, -1, "camera");
    LuaCamera *stored = luaL_testudata(L, -1, "malvado.camera");
    if (stored && stored->reference.id == selection.id) return;
    lua_pop(L, 1);
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.cameras");
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        LuaCamera *camera = luaL_testudata(L, -1, "malvado.camera");
        if (camera && camera->reference.id == selection.id) {
            lua_pushliteral(L, "camera");
            lua_pushvalue(L, -2);
            lua_rawset(L, -6);
            return;
        }
        lua_pop(L, 1);
    }
    LuaCamera *camera = lua_newuserdatauv(L, sizeof(*camera), 0);
    *camera = (LuaCamera){.reference = selection, .target_ref = LUA_NOREF};
    camera->closed = mv_camera_get(engine.context, selection, &camera->value) != MV_OK;
    luaL_setmetatable(L, "malvado.camera");
    lua_pushvalue(L, -1);
    lua_rawseti(L, -3, (lua_Integer)lua_rawlen(L, -3) + 1);
    lua_pushliteral(L, "camera");
    lua_pushvalue(L, -2);
    lua_rawset(L, -5);
}

/* Native storage owns loaded visual graphs. Metadata-only descriptors retain
 * their existing Lua paths. */
static void manage_image(lua_State *L, LuaImage *image);

typedef struct {
    MvAnimation *animation;
    MvImageGraphic *frames;
    size_t count;
    MvImageGraphic image;
    MvGraphic graphic;
    int primitive, native_sprite, dynamic_center;
} ProcessGraph;

static double
image_pivot_x(const LuaImage *image)
{
    return image->dynamic_center ? mv_image_width(image->image) / 2.0 : image->pivot_x;
}

static double
image_pivot_y(const LuaImage *image)
{
    return image->dynamic_center ? mv_image_height(image->image) / 2.0 : image->pivot_y;
}

/* Leave the frame buffer on the Lua stack until native binding copies it. */
static void
read_process_graph(lua_State *L, int value, ProcessGraph *graph)
{
    value = lua_absindex(L, value);
    LuaAnimation *animation = luaL_testudata(L, value, "malvado.animation");
    if (animation) {
        graph->animation = animation->sequence;
        size_t count = mv_animation_count(graph->animation);
        if (!engine.window || !count) return;
        int base = lua_gettop(L);
        lua_getiuservalue(L, value, 1);
        int graphics = lua_gettop(L);
        MvImageGraphic *frames = lua_newuserdatauv(L, count * sizeof(*frames), 0);
        for (size_t i = 0; i < count; ++i) {
            lua_rawgeti(L, graphics, (lua_Integer)i + 1);
            LuaGraphic *frame = luaL_testudata(L, -1, "malvado.graphic");
            if (!frame || !frame->sprite) { lua_settop(L, base); return; }
            lua_getiuservalue(L, -1, 2);
            LuaImage *image = luaL_testudata(L, -1, "malvado.image");
            if (!image || !image->image) { lua_settop(L, base); return; }
            frames[i] = (MvImageGraphic){image->image, frame->region, frame->pivot_x, frame->pivot_y};
            lua_pop(L, 2);
        }
        lua_remove(L, graphics);
        graph->frames = frames;
        graph->count = count;
        graph->native_sprite = 1;
        return;
    }
    LuaGraphic *graphic = luaL_testudata(L, value, "malvado.graphic");
    if (graphic && graphic->sprite) {
        lua_getiuservalue(L, value, 2);
        LuaImage *image = luaL_testudata(L, -1, "malvado.image");
        if (image && image->image) {
            graph->image = (MvImageGraphic){image->image, graphic->region, graphic->pivot_x, graphic->pivot_y};
            graph->native_sprite = 1;
        }
        lua_pop(L, 1);
    } else if (luaL_testudata(L, value, "malvado.image")) {
        LuaImage *image = lua_touserdata(L, value);
        graph->image = (MvImageGraphic){image->image,
                {0, 0, mv_image_width(image->image), mv_image_height(image->image)},
                image_pivot_x(image), image_pivot_y(image)};
        graph->dynamic_center = image->dynamic_center;
        graph->native_sprite = 1;
    } else if (graphic) {
        graph->graphic = (MvGraphic){graphic->shape, graphic->color};
        graph->primitive = 1;
    }
}

static MvResult
apply_process_graph(MvContext *ctx, MvProcessRef ref, const ProcessGraph *graph, int reset_clock)
{
    if (graph->frames)
        return mv_process_image_animation_bind_owned(ctx, ref, graph->animation,
            graph->frames, graph->count, 60, NULL, NULL);
    MvResult result = graph->native_sprite ?
        (graph->image.image && graph->image.region.x == 0 && graph->image.region.y == 0 &&
         graph->image.region.width == mv_image_width(graph->image.image) &&
         graph->image.region.height == mv_image_height(graph->image.image) ?
            malvado_process_image_set_reloadable(ctx, ref, graph->image, graph->dynamic_center) :
            mv_process_image_set(ctx, ref, graph->image)) :
        graph->primitive ? mv_process_graphic_set(ctx, ref, graph->graphic) :
        mv_process_graphic_clear(ctx, ref);
    if (result != MV_OK) return result;
    if (graph->animation) {
        MvAnimationState state;
        MvAnimationSample sample;
        int present;
        result = mv_process_animation_clock_get(ctx, ref, &state, &sample, &present);
        if (result == MV_OK && (reset_clock || !present))
            result = mv_process_animation_clock_set(ctx, ref, graph->animation, 60);
    } else {
        result = mv_process_animation_clock_clear(ctx, ref);
    }
    return result;
}

static void
set_process_graphic(lua_State *L, LuaSelf *self, int value, int reset_clock)
{
    LuaAnimation *animation = luaL_testudata(L, value, "malvado.animation");
    if (animation && engine.window && !reset_clock && malvado_process_visual_animation_uses(
            engine.context, self->reference, animation->sequence)) {
        self->native_sprite = 1;
        return;
    }
    int base = lua_gettop(L);
    ProcessGraph graph = {0};
    read_process_graph(L, value, &graph);
    MvResult result = apply_process_graph(engine.context, self->reference, &graph, reset_clock);
    lua_settop(L, base);
    if (result == MV_OUT_OF_MEMORY) luaL_error(L, "out of memory setting process graphic");
    if (result != MV_OK) luaL_error(L, "cannot set process graphic");
    self->native_sprite = graph.native_sprite;
}

static int
refresh_process_sprite(lua_State *L, LuaSelf *self, int fields)
{
    MvImageGraphic native;
    int present;
    if (mv_process_image_get(engine.context, self->reference, &native, &present) != MV_OK || !present)
        return 0;
    raw_option(L, fields, "graph");
    LuaAnimation *animation = luaL_testudata(L, -1, "malvado.animation");
    if (animation && malvado_process_visual_animation_uses(engine.context,
            self->reference, animation->sequence)) {
        self->native_sprite = 1;
        lua_pop(L, 1);
        return 1;
    }
    LuaGraphic *old = luaL_testudata(L, -1, "malvado.graphic");
    LuaImage *whole = luaL_testudata(L, -1, "malvado.image");
    int dynamic_center = 0;
    if (whole && malvado_process_image_reload_dynamic(engine.context, self->reference, &dynamic_center) &&
        dynamic_center && whole->dynamic_center) {
        whole->pivot_x = native.pivot_x;
        whole->pivot_y = native.pivot_y;
    }
    int same_image = whole && whole->image == native.image && native.region.x == 0 &&
        native.region.y == 0 && native.region.width == mv_image_width(native.image) &&
        native.region.height == mv_image_height(native.image) &&
        whole->pivot_x == native.pivot_x && whole->pivot_y == native.pivot_y;
    int same = old && old->sprite && old->region.x == native.region.x &&
        old->region.y == native.region.y && old->region.width == native.region.width &&
        old->region.height == native.region.height && old->pivot_x == native.pivot_x &&
        old->pivot_y == native.pivot_y;
    if (same) {
        lua_getiuservalue(L, -1, 2);
        LuaImage *image = luaL_testudata(L, -1, "malvado.image");
        same = image && image->image == native.image;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    self->native_sprite = 1;
    if (same || same_image) return 1;
    LuaGraphic *graphic = lua_newuserdatauv(L, sizeof(*graphic), 2);
    *graphic = (LuaGraphic){.sprite = 1, .region = native.region,
        .pivot_x = native.pivot_x, .pivot_y = native.pivot_y};
    (void)mv_graphic_sprite(native.region.width, native.region.height,
                           native.pivot_x, native.pivot_y, &graphic->shape);
    luaL_setmetatable(L, "malvado.graphic");
    int graph = lua_gettop(L);
    LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
    *image = (LuaImage){0};
    luaL_setmetatable(L, "malvado.image");
    if (!mv_image_retain(native.image)) luaL_error(L, "cannot retain process image");
    image->image = native.image;
    manage_image(L, image);
    lua_setiuservalue(L, graph, 2);
    lua_pushliteral(L, "graph");
    lua_pushvalue(L, graph);
    lua_rawset(L, fields);
    lua_pop(L, 1);
    return 1;
}

static void
refresh_process_graphic(lua_State *L, LuaSelf *self, int fields)
{
    fields = lua_absindex(L, fields);
    if (refresh_process_sprite(L, self, fields)) return;
    MvGraphic native;
    int present;
    if (mv_process_graphic_get(engine.context, self->reference, &native, &present) != MV_OK)
        return;
    raw_option(L, fields, "graph");
    LuaGraphic *old = luaL_testudata(L, -1, "malvado.graphic");
    int primitive = old && !old->sprite;
    if (!present) {
        lua_pop(L, 1);
        if (primitive || self->native_sprite) {
            lua_pushliteral(L, "graph");
            lua_pushnil(L);
            lua_rawset(L, fields);
        }
        self->native_sprite = 0;
        return;
    }
    self->native_sprite = 0;
    int same = primitive && old->shape.kind == native.shape.kind &&
        old->shape.width == native.shape.width &&
        old->shape.height == native.shape.height &&
        old->shape.radius == native.shape.radius &&
        old->shape.offset_x == native.shape.offset_x &&
        old->shape.offset_y == native.shape.offset_y &&
        old->color.r == native.color.r &&
        old->color.g == native.color.g &&
        old->color.b == native.color.b &&
        old->color.a == native.color.a;
    lua_pop(L, 1);
    if (same) return;
    LuaGraphic *graphic = lua_newuserdatauv(L, sizeof(*graphic), 0);
    *graphic = (LuaGraphic){.shape = native.shape, .color = native.color,
        .top_left = native.shape.offset_x != 0 || native.shape.offset_y != 0};
    luaL_setmetatable(L, "malvado.graphic");
    lua_pushliteral(L, "graph");
    lua_pushvalue(L, -2);
    lua_rawset(L, fields);
    lua_pop(L, 1);
}

/* Numeric visual properties live in C. Lua keeps number presentation and invalid
 * visual overrides. Invalid values retain the existing hide/error behavior. */
static void
refresh_process_transform(lua_State *L, LuaSelf *self, int fields)
{
    fields = lua_absindex(L, fields);
    refresh_process_graphic(L, self, fields);
    double x, y;
    if (mv_process_position(engine.context, self->reference, &x, &y) != MV_OK)
        return;
    double angle, scale;
    if (mv_process_angle(engine.context, self->reference, &angle) != MV_OK ||
        mv_process_scale(engine.context, self->reference, &scale) != MV_OK)
        return;
    const char *names[] = {"x", "y", "angle", "size"};
    double values[] = {x, y, angle, scale};
    for (unsigned i = 0; i < 4; ++i) {
        raw_option(L, fields, names[i]);
        int empty = lua_isnil(L, -1);
        int numeric = lua_type(L, -1) == LUA_TNUMBER && isfinite(lua_tonumber(L, -1));
        double fallback = i == 3 ? 1 : 0;
        int matches = (empty && values[i] == fallback) ||
                      (numeric && lua_tonumber(L, -1) == values[i]);
        lua_pop(L, 1);
        if ((empty || numeric) && !matches) {
            lua_pushstring(L, names[i]);
            if (values[i] == 0) lua_pushinteger(L, 0);
            else lua_pushnumber(L, values[i]);
            lua_rawset(L, fields);
        }
    }
}

static void
set_process_property(lua_State *L, LuaSelf *self, const char *name, int value)
{
    int empty = lua_isnil(L, value);
    if (!empty && (lua_type(L, value) != LUA_TNUMBER || !isfinite(lua_tonumber(L, value))))
        return;
    double x, y;
    if (mv_process_position(engine.context, self->reference, &x, &y) != MV_OK)
        luaL_error(L, "process is no longer alive");
    double coordinate = empty ? (!strcmp(name, "size") ? 1 : 0) : lua_tonumber(L, value);
    if (!strcmp(name, "angle")) {
        (void)mv_process_set_angle(engine.context, self->reference, coordinate);
        return;
    }
    if (!strcmp(name, "size")) {
        (void)mv_process_set_scale(engine.context, self->reference, coordinate);
        return;
    }
    if (!strcmp(name, "x")) x = coordinate;
    else y = coordinate;
    if (mv_process_set_position(engine.context, self->reference, x, y) != MV_OK)
        luaL_error(L, "cannot set process position");
}

static MvColor check_color(lua_State *L, int index);
static void push_color(lua_State *L, MvColor color);

static MvBlend
check_process_blend(lua_State *L, int index)
{
    if (lua_isnil(L, index)) return MV_BLEND_ALPHA;
    if (lua_type(L, index) != LUA_TSTRING)
        luaL_error(L, "blend must be 'alpha', 'add', 'multiply', or nil");
    size_t length;
    const char *value = lua_tolstring(L, index, &length);
    if (length == 5 && memcmp(value, "alpha", 5) == 0) return MV_BLEND_ALPHA;
    if (length == 3 && memcmp(value, "add", 3) == 0) return MV_BLEND_ADD;
    if (length == 8 && memcmp(value, "multiply", 8) == 0) return MV_BLEND_MULTIPLY;
    luaL_error(L, "blend must be 'alpha', 'add', 'multiply', or nil");
    return MV_BLEND_ALPHA;
}

/* The shared method table is the __index closure's private upvalue. */
static int
push_process_method(lua_State *L)
{
    lua_pushvalue(L, 2);
    return lua_rawget(L, lua_upvalueindex(1));
}

static int
self_index(lua_State *L)
{
    LuaSelf *self = luaL_checkudata(L, 1, "malvado.process");
    if (engine.context) {
        (void)check_process_id(L, 1);
    } else if (!engine.L || !self->reference.id ||
               self->reference.runtime.high != engine.runtime_id.high ||
               self->reference.runtime.low != engine.runtime_id.low ||
               self->reference.runtime.sequence != engine.runtime_id.sequence) {
        return luaL_error(L, "process handle belongs to another runtime");
    }
    const char *key = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : NULL;
    if (key && strcmp(key, "id") == 0) {
        lua_pushinteger(L, self->id);
        return 1;
    }
    MvProcessStatus current_status;
    if (mv_process_status(engine.context, (MvProcessId)self->id, &current_status) != MV_OK) {
        if (key && strcmp(key, "status") == 0) {
            lua_pushliteral(L, "dead");
            return 1;
        }
        if (key && strcmp(key, "reason") == 0) {
            MvEndReason ended;
            if (mv_process_end_reason(engine.context, (MvProcessId)self->id, &ended))
                self->reason = (int)ended;
            const char *reason = self->reason == 1 ? "returned" :
                                 self->reason == 2 ? "error" : "killed";
            lua_pushstring(L, reason);
            return 1;
        }
        /* Ended handles use the same operation-specific checks as procedures. */
        if (push_process_method(L) != LUA_TNIL)
            return 1;
        return luaL_error(L, "process is no longer alive");
    }
    if (key && strcmp(key, "reason") == 0) {
        lua_pushnil(L);
        return 1;
    }
    if (key && strcmp(key, "creator_id") == 0) {
        if (self->parent) lua_pushinteger(L, self->parent);
        else lua_pushnil(L);
        return 1;
    }
    if (key && strcmp(key, "parent") == 0) {
        push_owner(L, self->id);
        return 1;
    }
    if (key && (!strcmp(key, "region") || !strcmp(key, "scroll"))) {
        push_process_view(L, self, key);
        return 1;
    }
    if (key && !strcmp(key, "camera")) {
        push_selected_camera(L, self);
        return 1;
    }
    if (key && !strcmp(key, "graph")) {
        lua_getiuservalue(L, 1, 1);
        refresh_process_graphic(L, self, -1);
        raw_option(L, -1, "graph");
        return 1;
    }
    if (key && !strcmp(key, "palette")) {
        /* Root a finalizable handle before borrowing the native palette. */
        LuaPalette *handle = lua_newuserdatauv(L, sizeof(*handle), 0);
        handle->value = NULL;
        luaL_setmetatable(L, "malvado.palette");
        MvPalette *palette = NULL;
        MvResult result = mv_process_image_palette_get(engine.context, self->reference, &palette);
        if (result != MV_OK) return luaL_error(L, "cannot read process palette (%d)", result);
        if (!palette) { lua_pop(L, 1); lua_pushnil(L); return 1; }
        result = mv_palette_retain(palette);
        if (result != MV_OK) return luaL_error(L, "cannot retain process palette (%d)", result);
        handle->value = palette;
        return 1;
    }
    if (key && (!strcmp(key, "x") || !strcmp(key, "y") ||
                !strcmp(key, "angle") || !strcmp(key, "size"))) {
        lua_getiuservalue(L, 1, 1);
        refresh_process_transform(L, self, -1);
        raw_option(L, -1, key);
        if (lua_isnil(L, -1)) lua_pushinteger(L, !strcmp(key, "size") ? 1 : 0);
        return 1;
    }
    if (key && !strcmp(key, "alpha")) {
        double value;
        if (mv_process_alpha(engine.context, self->reference, &value) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        lua_pushnumber(L, value);
        return 1;
    }
    if (key && !strcmp(key, "tint")) {
        MvColor value;
        if (mv_process_tint(engine.context, self->reference, &value) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        push_color(L, value);
        return 1;
    }
    if (key && !strcmp(key, "blend")) {
        MvBlend value;
        if (mv_process_blend(engine.context, self->reference, &value) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        lua_pushstring(L, value == MV_BLEND_ADD ? "add" :
                          value == MV_BLEND_MULTIPLY ? "multiply" : "alpha");
        return 1;
    }
    if (key && strcmp(key, "z") == 0) {
        double z;
        if (mv_process_z(engine.context, self->reference, &z) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        /* Keep Lua integer/float readback while its native rendering value
         * matches. The table entry is presentation data, never the sort key. */
        lua_getiuservalue(L, 1, 1);
        raw_option(L, -1, "z");
        if (lua_type(L, -1) == LUA_TNUMBER && lua_tonumber(L, -1) == z)
            return 1;
        if (z == 0) lua_pushinteger(L, 0);
        else lua_pushnumber(L, z);
        return 1;
    }
    if (key && strcmp(key, "priority") == 0) {
        int64_t priority;
        if (mv_process_priority(engine.context, (MvProcessId)self->id, &priority) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        lua_pushinteger(L, priority);
        return 1;
    }
    if (key && strcmp(key, "delta") == 0) {
        Process *process = find_process(self->id);
        if (!process)
            return luaL_error(L, "process is no longer alive");
        lua_pushnumber(L, process->delta);
        return 1;
    }
    if (key && strcmp(key, "status") == 0) {
        lua_pushstring(L, process_status_name(current_status));
        return 1;
    }
    lua_getiuservalue(L, 1, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (key && lua_isnil(L, -1)) {
        int zero = !strcmp(key, "x") || !strcmp(key, "y") || !strcmp(key, "z") ||
                   !strcmp(key, "angle") || !strcmp(key, "fps") ||
                   !strcmp(key, "width") || !strcmp(key, "height");
        if (zero || !strcmp(key, "size")) {
            lua_pop(L, 1);
            lua_pushinteger(L, zero ? 0 : 1);
            return 1;
        }
        lua_pop(L, 1);
        push_process_method(L);
    }
    return 1;
}

static const char *const read_only_process_fields[] = {
    "id", "parent", "creator_id", "priority", "status", "reason", "delta", NULL
};

static int
is_read_only_process_field(const char *key)
{
    for (size_t i = 0; read_only_process_fields[i]; ++i)
        if (strcmp(key, read_only_process_fields[i]) == 0) return 1;
    return 0;
}

static int
valid_process_fps(lua_State *L, int index)
{
    return lua_isinteger(L, index) && lua_tointeger(L, index) >= 0 &&
           lua_tointeger(L, index) <= 60;
}

static int
collider_number(lua_State *L, int fields, const char *name, double fallback, double *out)
{
    raw_option(L, fields, name);
    int valid = lua_isnil(L, -1) || lua_isnumber(L, -1);
    *out = lua_isnil(L, -1) ? fallback : lua_tonumber(L, -1);
    lua_pop(L, 1);
    return valid && isfinite(*out);
}

static int
native_process_transform(lua_State *L, int fields)
{
    const char *names[] = {"x", "y", "angle", "size"};
    for (unsigned i = 0; i < 4; ++i) {
        raw_option(L, fields, names[i]);
        int valid = lua_isnil(L, -1) ||
                    (lua_type(L, -1) == LUA_TNUMBER && isfinite(lua_tonumber(L, -1)));
        lua_pop(L, 1);
        if (!valid) return 0;
    }
    return 1;
}

typedef struct {
    MvCollisionShape shape;
    MvCollisionTransform transform;
    int present, invalid, bound, override, automatic;
} ProcessCollider;

static void
read_process_collider(lua_State *L, int fields, int pending, int legacy,
                      int native_sprite, ProcessCollider *collider)
{
    fields = lua_absindex(L, fields);
    MvCollisionShape shape = {0};
    int present = 0, invalid = 0, bound = 0, override = 0, automatic = 0;
    if (pending) lua_pushvalue(L, pending);
    else raw_option(L, fields, "collider");
    if (lua_isnil(L, -1)) {
        automatic = 1;
        lua_pop(L, 1);
        if (legacy) {
            raw_option(L, fields, "fpg");
            invalid = !lua_isnil(L, -1);
            lua_pop(L, 1);
        }
        raw_option(L, fields, "graph");
        if (!invalid && !lua_isnil(L, -1)) {
            LuaGraphic *graphic = luaL_testudata(L, -1, "malvado.graphic");
            LuaImage *image = luaL_testudata(L, -1, "malvado.image");
            LuaAnimation *animation = luaL_testudata(L, -1, "malvado.animation");
            if (animation) {
                shape = animation->shape;
                present = 1;
                bound = native_sprite;
            } else if (graphic) {
                shape = graphic->shape;
                present = 1;
                bound = !graphic->sprite || native_sprite;
            } else if (image && image->image) {
                int width = mv_image_width(image->image), height = mv_image_height(image->image);
                if (width > 0 && height > 0) {
                    shape = (MvCollisionShape){.kind = MV_COLLISION_RECT, .width = width, .height = height,
                        .offset_x = legacy ? 0 : width / 2.0 - image_pivot_x(image),
                        .offset_y = legacy ? 0 : height / 2.0 - image_pivot_y(image)};
                    present = 1;
                    bound = native_sprite && !legacy;
                } else invalid = 1;
            } else invalid = 1;
        }
    } else if (!(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        MvCollisionShape *explicit_shape = luaL_testudata(L, -1, "malvado.collision_shape");
        if (explicit_shape) {
            shape = *explicit_shape;
            present = 1;
            bound = override = 1;
        } else invalid = 1;
    }
    lua_pop(L, 1);
    MvCollisionTransform transform = {0, 0, 0, 1};
    if (present && (!collider_number(L, fields, "x", 0, &transform.x) ||
                    !collider_number(L, fields, "y", 0, &transform.y) ||
                    !collider_number(L, fields, "angle", 0, &transform.angle) ||
                    !collider_number(L, fields, "size", 1, &transform.scale)))
        invalid = 1;
    /* A Lua-derived image collider can have a different pivot than the native
     * graph. Copy that local shape, but still follow the native transform. */
    if (present && !invalid && !bound && native_process_transform(L, fields)) {
        bound = 1;
        override = 1;
    }
    *collider = (ProcessCollider){shape, transform, present, invalid,
        present && bound && !invalid && native_process_transform(L, fields), override, automatic};
}

/* Invalid geometry disables the collider. Allocation failure leaves it alone. */
static MvResult
apply_process_collider(MvContext *ctx, MvProcessRef ref, const ProcessCollider *collider,
                       int *collision_invalid)
{
    int invalid = collider->invalid;
    MvResult result = MV_OK;
    if (collider->present && !invalid) {
        result = collider->bound ?
            mv_process_collider_bind(ctx, ref, collider->override ? &collider->shape : NULL) :
            mv_process_collider_set(ctx, ref, collider->shape, collider->transform);
        if (result != MV_OK && result != MV_INVALID_ARGUMENT) return result;
        invalid = result == MV_INVALID_ARGUMENT;
    }
    if (!collider->present && !invalid && collider->automatic)
        result = mv_process_collider_bind(ctx, ref, NULL);
    else if (!collider->present || invalid)
        result = mv_process_collider_clear(ctx, ref);
    if (result == MV_OK) *collision_invalid = invalid;
    return result;
}

static void
update_process_collider(lua_State *L, LuaSelf *self, int fields, int key, int value)
{
    fields = lua_absindex(L, fields);
    refresh_process_transform(L, self, fields);
    Process *slot = find_process_slot(self->id);
    ProcessCollider collider;
    read_process_collider(L, fields, value, slot && slot->legacy_frame,
                          self->native_sprite, &collider);

    int has_slot = 0, reserved = 0;
    if (key) {
        lua_pushvalue(L, key);
        has_slot = lua_rawget(L, fields) != LUA_TNIL;
        lua_pop(L, 1);
        /* Reserve only after the Lua reads above, which can raise an error.
         * After the native update, commit or undo with an existing-slot write. */
        if (!has_slot && !lua_isnil(L, value)) {
            lua_pushvalue(L, key);
            lua_pushboolean(L, 0);
            lua_rawset(L, fields);
            reserved = 1;
        }
    }
    MvResult result = apply_process_collider(engine.context, self->reference, &collider,
                                            &self->collision_invalid);
    if (result == MV_OK && (has_slot || reserved)) {
        lua_pushvalue(L, key);
        lua_pushvalue(L, value);
        lua_rawset(L, fields);
    } else if (reserved) {
        lua_pushvalue(L, key);
        lua_pushnil(L);
        lua_rawset(L, fields);
    }
    if (result == MV_OUT_OF_MEMORY) luaL_error(L, "out of memory setting process collider");
    /* Queries can still see a killed process in a Lua slot until cleanup. */
    if (result != MV_OK && (key || result != MV_NOT_FOUND))
        luaL_error(L, "cannot set process collider");
}

static void
sync_process_collider(lua_State *L, LuaSelf *self, int fields)
{
    update_process_collider(L, self, fields, 0, 0);
}

static int
self_newindex(lua_State *L)
{
    LuaSelf *self = luaL_checkudata(L, 1, "malvado.process");
    (void)check_process_id(L, 1);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)self->id, &status) != MV_OK)
        return luaL_error(L, "process is no longer alive");
    const char *key = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : NULL;
    if (key && is_read_only_process_field(key))
        return luaL_error(L, "process field is read-only");
    if (key && strcmp(key, "camera") == 0 && !lua_isnil(L, 3) &&
        !(lua_isboolean(L, 3) && !lua_toboolean(L, 3))) {
        LuaCamera *camera = luaL_testudata(L, 3, "malvado.camera");
        if (!camera || camera->closed)
            return luaL_error(L, "camera must be a live camera, nil, or false");
    }
    if (key && strcmp(key, "scroll") == 0 && !lua_isnil(L, 3) &&
        !luaL_testudata(L, 3, "malvado.scroll"))
        return luaL_error(L, "scroll must be a scroll descriptor or nil");
    if (key && strcmp(key, "region") == 0 && !lua_isnil(L, 3) &&
        !luaL_testudata(L, 3, "malvado.region"))
        return luaL_error(L, "region must be a region descriptor or nil");
    if (key && strcmp(key, "z") == 0 &&
        (lua_type(L, 3) != LUA_TNUMBER || !isfinite(lua_tonumber(L, 3))))
        return luaL_error(L, "z must be a finite number");
    if (key && strcmp(key, "children_attached") == 0 && lua_type(L, 3) != LUA_TBOOLEAN)
        return luaL_error(L, "children_attached must be a boolean");
    if (key && strcmp(key, "fps") == 0 && !valid_process_fps(L, 3))
        return luaL_error(L, "fps must be an integer in 0..60");
    if (key && strcmp(key, "z") == 0) {
        if (mv_process_set_z(engine.context, self->reference, lua_tonumber(L, 3)) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        lua_getiuservalue(L, 1, 1);
        lua_pushliteral(L, "z");
        lua_pushvalue(L, 3);
        lua_rawset(L, -3);
        return 0;
    }
    if (key && !strcmp(key, "palette")) {
        MvPalette *palette = NULL;
        if (!lua_isnil(L, 3)) palette = check_palette(L, 3)->value;
        MvResult result = mv_process_image_palette_set(engine.context, self->reference, palette);
        if (result != MV_OK) return luaL_error(L, "cannot set process palette (%d)", result);
        return 0;
    }
    if (key && (!strcmp(key, "x") || !strcmp(key, "y") ||
                !strcmp(key, "angle") || !strcmp(key, "size")))
        set_process_property(L, self, key, 3);
    if (key && !strcmp(key, "alpha")) {
        double value = 1;
        if (!lua_isnil(L, 3)) {
            if (lua_type(L, 3) != LUA_TNUMBER || !isfinite(lua_tonumber(L, 3)) ||
                lua_tonumber(L, 3) < 0 || lua_tonumber(L, 3) > 1)
                return luaL_error(L, "alpha must be a number in 0..1 or nil");
            value = lua_tonumber(L, 3);
        }
        if (mv_process_set_alpha(engine.context, self->reference, value) != MV_OK)
            return luaL_error(L, "cannot set process alpha");
        return 0;
    }
    if (key && !strcmp(key, "tint")) {
        MvColor color = lua_isnil(L, 3) ? (MvColor){255,255,255,255} : check_color(L, 3);
        if (mv_process_set_tint(engine.context, self->reference, color) != MV_OK)
            return luaL_error(L, "cannot set process tint");
        return 0;
    }
    if (key && !strcmp(key, "blend")) {
        MvBlend blend = check_process_blend(L, 3);
        if (mv_process_set_blend(engine.context, self->reference, blend) != MV_OK)
            return luaL_error(L, "cannot set process blend");
        return 0;
    }
    if (key && !strcmp(key, "camera"))
        set_process_camera(L, self, 3);
    if (key && (!strcmp(key, "region") || !strcmp(key, "scroll")))
        set_process_view(L, self, key, 3);
    lua_getiuservalue(L, 1, 1);
    int graph_changed = 0;
    if (key && !strcmp(key, "graph")) {
        raw_option(L, -1, "graph");
        graph_changed = !lua_rawequal(L, -1, 3);
        lua_pop(L, 1);
        set_process_graphic(L, self, 3, graph_changed);
    }
    if (key && !strcmp(key, "collider")) {
        update_process_collider(L, self, -1, 2, 3);
        return 0;
    }
    lua_pushvalue(L, 2);
    lua_pushvalue(L, 3);
    lua_rawset(L, -3);
    if (key && (!strcmp(key, "x") || !strcmp(key, "y") || !strcmp(key, "angle") ||
                !strcmp(key, "size") || !strcmp(key, "graph") ||
                !strcmp(key, "fpg")))
        sync_process_collider(L, self, -1);
    return 0;
}

/* Copy ordinary Lua tables; share the supported native resource references. */
static void
copy_default(lua_State *L, int source, int copies, unsigned depth)
{
    source = lua_absindex(L, source);
    copies = lua_absindex(L, copies);
    if (depth > 256 || !lua_checkstack(L, 8))
        luaL_error(L, "defaults are too deeply nested");
    int type = lua_type(L, source);
    if (type == LUA_TUSERDATA &&
        (luaL_testudata(L, source, "malvado.collision_shape") ||
         luaL_testudata(L, source, "malvado.graphic") ||
         luaL_testudata(L, source, "malvado.animation") ||
         luaL_testudata(L, source, "malvado.region") ||
         luaL_testudata(L, source, "malvado.scroll") ||
          luaL_testudata(L, source, "malvado.image") ||
          luaL_testudata(L, source, "malvado.palette") ||
         luaL_testudata(L, source, "malvado.camera") ||
         luaL_testudata(L, source, "malvado.collision_world")
#ifdef MALVADO_BUILD_ASSETS
         || luaL_testudata(L, source, "malvado.atlas")
         || luaL_testudata(L, source, "malvado.fpg")
         || luaL_testudata(L, source, "malvado.fpg_manifest")
#endif
         )) {
        lua_pushvalue(L, source);
        return;
    }
    if (type == LUA_TUSERDATA || type == LUA_TLIGHTUSERDATA || type == LUA_TTHREAD)
        luaL_error(L, "defaults cannot contain userdata or threads");
    if (type != LUA_TTABLE) {
        lua_pushvalue(L, source);
        return;
    }
    if (lua_getmetatable(L, source))
        luaL_error(L, "defaults cannot contain metatables");
    lua_pushvalue(L, source);
    lua_rawget(L, copies);
    if (!lua_isnil(L, -1))
        return;
    lua_pop(L, 1);
    lua_newtable(L);
    int result = lua_gettop(L);
    lua_pushvalue(L, source);
    lua_pushvalue(L, result);
    lua_rawset(L, copies);
    lua_pushnil(L);
    while (lua_next(L, source)) {
        copy_default(L, -2, copies, depth + 1);
        copy_default(L, -2, copies, depth + 1);
        lua_rawset(L, result);
        lua_pop(L, 1);
    }
}

typedef struct {
    LuaSelf *self;
    lua_State *thread;
    int self_ref, thread_ref, draw_resources_ref;
    ProcessGraph graph;
    MvPalette *palette;
    ProcessCollider collider;
    MvCollisionTransform transform;
    double z;
    double alpha;
    MvColor tint;
    MvBlend blend;
    MvCameraRef selection;
    MvCameraViewport viewport;
    LuaScroll offset;
    int has_selection, camera_closed;
} SpawnDraft;

static double
spawn_number(lua_State *L, const char *name, double fallback)
{
    raw_option(L, 2, name);
    double value = lua_tonumber(L, -1);
    if (lua_type(L, -1) != LUA_TNUMBER || !isfinite(value)) value = fallback;
    lua_pop(L, 1);
    return value;
}

/* Prepare Lua objects and read all fields before allocating native state. */
static int
prepare_spawn(lua_State *L)
{
    SpawnDraft *draft = lua_touserdata(L, 1);
    draft->self = lua_newuserdatauv(L, sizeof(*draft->self), 1);
    *draft->self = (LuaSelf){0};
    lua_pushvalue(L, 2);
    lua_setiuservalue(L, -2, 1);
    luaL_getmetatable(L, "malvado.process");
    lua_setmetatable(L, -2);
    draft->self_ref = luaL_ref(L, LUA_REGISTRYINDEX);

    draft->thread = lua_newthread(L);
    draft->thread_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    if (!lua_checkstack(draft->thread, 2))
        return luaL_error(L, "cannot prepare process coroutine");
    lua_pushvalue(L, 3);
    lua_xmove(L, draft->thread, 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, draft->self_ref);
    lua_xmove(L, draft->thread, 1);
    lua_newtable(L);
    draft->draw_resources_ref = luaL_ref(L, LUA_REGISTRYINDEX);

    raw_option(L, 2, "graph");
    int graph = lua_gettop(L);
    read_process_graph(L, graph, &draft->graph);
    lua_remove(L, graph);
    if (!draft->graph.frames) lua_pushnil(L);
    raw_option(L, 2, "palette");
    if (!lua_isnil(L, -1)) draft->palette = check_palette(L, -1)->value;
    lua_pop(L, 1);
    read_process_collider(L, 2, 0, 0, draft->graph.native_sprite, &draft->collider);
    draft->transform = (MvCollisionTransform){spawn_number(L, "x", 0), spawn_number(L, "y", 0),
        spawn_number(L, "angle", 0), spawn_number(L, "size", 1)};
    draft->z = spawn_number(L, "z", 0);
    raw_option(L, 2, "alpha");
    if (lua_isnil(L, -1)) draft->alpha = 1;
    else {
        if (lua_type(L, -1) != LUA_TNUMBER || !isfinite(lua_tonumber(L, -1)) ||
            lua_tonumber(L, -1) < 0 || lua_tonumber(L, -1) > 1)
            return luaL_error(L, "alpha must be a number in 0..1");
        draft->alpha = lua_tonumber(L, -1);
    }
    lua_pop(L, 1);
    raw_option(L, 2, "tint");
    draft->tint = lua_isnil(L, -1) ? (MvColor){255,255,255,255} : check_color(L, -1);
    lua_pop(L, 1);
    raw_option(L, 2, "blend");
    draft->blend = check_process_blend(L, -1);
    lua_pop(L, 1);

    /* Finalizers during Lua allocation can close the selected camera. */
    raw_option(L, 2, "camera");
    LuaCamera *camera = luaL_testudata(L, -1, "malvado.camera");
    if (camera) draft->selection = camera->reference;
    draft->has_selection = !lua_isnil(L, -1);
    draft->camera_closed = camera && camera->closed;
    lua_pop(L, 1);
    raw_option(L, 2, "region");
    LuaRegion *region = luaL_testudata(L, -1, "malvado.region");
    if (region) draft->viewport = (MvCameraViewport){region->x, region->y, region->width, region->height};
    lua_pop(L, 1);
    raw_option(L, 2, "scroll");
    LuaScroll *scroll = luaL_testudata(L, -1, "malvado.scroll");
    if (scroll) draft->offset = *scroll;
    lua_pop(L, 1);
    return 1; /* Keep any animation frame buffer rooted until native setup ends. */
}

static MvResult
prepare_native_spawn(MvContext *ctx, MvProcessRef ref, void *data)
{
    SpawnDraft *draft = data;
    MvCollisionTransform t = draft->transform;
    (void)mv_process_set_position(ctx, ref, t.x, t.y);
    (void)mv_process_set_angle(ctx, ref, t.angle);
    (void)mv_process_set_scale(ctx, ref, t.scale);
    (void)mv_process_set_alpha(ctx, ref, draft->alpha);
    (void)mv_process_set_tint(ctx, ref, draft->tint);
    (void)mv_process_set_blend(ctx, ref, draft->blend);
    (void)mv_process_set_z(ctx, ref, draft->z);
    MvResult result = apply_process_graph(ctx, ref, &draft->graph, 1);
    if (result == MV_OK && draft->palette)
        result = mv_process_image_palette_set(ctx, ref, draft->palette);
    if (result == MV_OK)
        result = apply_process_collider(ctx, ref, &draft->collider, &draft->self->collision_invalid);
    if (result != MV_OK)
        malvado_graphics_retire(*malvado_process_graphics_slot(ctx), ref.id);
    return result;
}

static void
discard_spawn(lua_State *L, SpawnDraft *draft)
{
    luaL_unref(L, LUA_REGISTRYINDEX, draft->draw_resources_ref);
    luaL_unref(L, LUA_REGISTRYINDEX, draft->thread_ref);
    luaL_unref(L, LUA_REGISTRYINDEX, draft->self_ref);
}

static int
create_process(lua_State *L)
{
    check_arity(L, 0, 2, "constructor(fields?, options?)");
    lua_settop(L, 2);
    if (!lua_isnil(L, 1)) luaL_checktype(L, 1, LUA_TTABLE);
    if (!lua_isnil(L, 2)) validate_options(L, 2, "attached", NULL);
    int explicit_attachment = 0, attached = 1;
    if (lua_istable(L, 2)) {
        raw_option(L, 2, "attached");
        if (!lua_isnil(L, -1)) {
            luaL_checktype(L, -1, LUA_TBOOLEAN);
            explicit_attachment = 1;
            attached = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);
    }
    lua_newtable(L);
    int copies = lua_gettop(L);
    if (lua_isnil(L, lua_upvalueindex(3)))
        lua_newtable(L);
    else
        copy_default(L, lua_upvalueindex(3), copies, 0);
    int fields = lua_gettop(L);
    if (lua_istable(L, 1)) {
        lua_pushnil(L);
        while (lua_next(L, 1)) {
            lua_pushvalue(L, -2);
            lua_pushvalue(L, -2);
            lua_rawset(L, fields);
            lua_pop(L, 1);
        }
    }
    for (size_t i = 0; read_only_process_fields[i]; ++i) {
        lua_pushstring(L, read_only_process_fields[i]);
        lua_rawget(L, fields);
        if (!lua_isnil(L, -1))
            return luaL_error(L, "process field is read-only: %s", read_only_process_fields[i]);
        lua_pop(L, 1);
    }
    lua_getfield(L, fields, "children_attached");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushvalue(L, lua_upvalueindex(4));
        lua_setfield(L, fields, "children_attached");
    } else {
        luaL_checktype(L, -1, LUA_TBOOLEAN);
        lua_pop(L, 1);
    }
    lua_pushliteral(L, "z");
    lua_rawget(L, fields);
    if (!lua_isnil(L, -1) &&
        (lua_type(L, -1) != LUA_TNUMBER || !isfinite(lua_tonumber(L, -1))))
        return luaL_error(L, "z must be a finite number");
    lua_pop(L, 1);
    lua_pushliteral(L, "camera");
    lua_rawget(L, fields);
    if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        LuaCamera *camera = luaL_testudata(L, -1, "malvado.camera");
        if (!camera || camera->closed)
            return luaL_error(L, "camera must be a live camera, nil, or false");
    }
    lua_pop(L, 1);
    lua_pushliteral(L, "scroll");
    lua_rawget(L, fields);
    if (!lua_isnil(L, -1) && !luaL_testudata(L, -1, "malvado.scroll"))
        return luaL_error(L, "scroll must be a scroll descriptor or nil");
    lua_pop(L, 1);
    lua_pushliteral(L, "region");
    lua_rawget(L, fields);
    if (!lua_isnil(L, -1) && !luaL_testudata(L, -1, "malvado.region"))
        return luaL_error(L, "region must be a region descriptor or nil");
    lua_pop(L, 1);
    lua_pushliteral(L, "fps");
    lua_rawget(L, fields);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushinteger(L, engine.default_fps);
        lua_setfield(L, fields, "fps");
    } else if (!valid_process_fps(L, -1)) {
        return luaL_error(L, "fps must be an integer in 0..60");
    } else {
        lua_pop(L, 1);
    }
    lua_Integer creator = engine.closing_id ? engine.closing_id : engine.active_id;
    if (!creator && explicit_attachment && attached)
        return luaL_error(L, "cannot attach a process without an owner");
    if (engine.closing_id && (!explicit_attachment || attached))
        return luaL_error(L, "a terminating process can only spawn independent processes explicitly");
    if (creator && !explicit_attachment && !engine.closing_id) {
        Process *owner = find_process(creator);
        if (!owner)
            return luaL_error(L, "process creator is no longer alive");
        lua_rawgeti(L, LUA_REGISTRYINDEX, owner->self_ref);
        lua_getiuservalue(L, -1, 1);
        lua_getfield(L, -1, "children_attached");
        attached = lua_toboolean(L, -1);
        lua_pop(L, 3);
    }
    MvProcessId parent = attached ? (MvProcessId)creator : 0;
    if (!lua_checkstack(L, 12))
        return luaL_error(L, "cannot prepare process");
    SpawnDraft draft = {.self_ref = LUA_NOREF, .thread_ref = LUA_NOREF, .draw_resources_ref = LUA_NOREF};
    lua_pushcfunction(L, prepare_spawn);
    lua_pushlightuserdata(L, &draft);
    lua_pushvalue(L, fields);
    lua_pushvalue(L, lua_upvalueindex(1));
    if (lua_pcall(L, 3, 1, 0) != LUA_OK) {
        discard_spawn(L, &draft);
        return lua_error(L);
    }

    /* Finalizers can create processes during preparation, so check capacity now. */
    if (engine.count == engine.capacity) {
        if (engine.capacity > SIZE_MAX / 2 / sizeof(*engine.items)) {
            discard_spawn(L, &draft);
            return luaL_error(L, "too many processes");
        }
        size_t n = engine.capacity ? engine.capacity * 2 : 16;
        Process *items = realloc(engine.items, n * sizeof(*items));
        if (!items) {
            discard_spawn(L, &draft);
            return luaL_error(L, "out of memory creating process");
        }
        engine.items = items;
        engine.capacity = n;
    }
    MvProcessId next_id;
    if (mv_process_next_id(engine.context, &next_id) != MV_OK || next_id > LUA_MAXINTEGER) {
        discard_spawn(L, &draft);
        return luaL_error(L, "process ID space exhausted");
    }
    lua_Integer type_id = lua_tointeger(L, lua_upvalueindex(2));
    LuaProcessHandle *handle = malloc(sizeof(*handle));
    if (!handle) {
        discard_spawn(L, &draft);
        return luaL_error(L, "out of memory creating process");
    }
    MvProcessViewNode *view;
    MvResult view_result = draft.camera_closed ? MV_NOT_FOUND :
        malvado_process_view_prepare(engine.context, draft.has_selection ? &draft.selection : NULL,
            draft.viewport.width ? &draft.viewport : NULL, draft.offset.x, draft.offset.y, &view);
    if (view_result != MV_OK) {
        free(handle);
        discard_spawn(L, &draft);
        if (view_result == MV_OUT_OF_MEMORY)
            return luaL_error(L, "out of memory creating process view");
        return luaL_error(L, "camera must be a live camera, nil, or false");
    }
    MvProcessId core_id;
    MvResult spawn_result = malvado_process_spawn_prepared(engine.context, (MvProcessId)creator, parent,
        0, lua_process_step, lua_process_destroy, handle, &core_id, prepare_native_spawn, &draft);
    if (spawn_result != MV_OK) {
        malvado_process_view_discard(view);
        free(handle);
        discard_spawn(L, &draft);
        if (spawn_result == MV_OUT_OF_MEMORY)
            return luaL_error(L, "out of memory creating process");
        return luaL_error(L, "failed to create process");
    }
    if (draft.palette) {
        lua_pushliteral(L, "palette");
        lua_pushnil(L);
        lua_rawset(L, fields);
    }
    malvado_process_view_install(engine.context, core_id, view);
    handle->id = (lua_Integer)core_id;
    (void)mv_process_set_type(engine.context, core_id, (uint64_t)type_id);
    engine.next_process_id = handle->id;
    draft.self->id = handle->id;
    draft.self->parent = creator;
    draft.self->reference = (MvProcessRef){engine.runtime_id, core_id};
    draft.self->native_sprite = draft.graph.native_sprite;
    engine.items[engine.count++] = (Process) {
        .id = handle->id,
        .type_id = type_id,
        .thread = draft.thread,
        .thread_ref = draft.thread_ref,
        .self_ref = draft.self_ref,
        .draw_resources_ref = draft.draw_resources_ref,
        .parent_id = (lua_Integer)parent,
        .state = PROCESS_RUNNING,
        .first = 1,
        .alive = 1
    };
    lua_rawgeti(L, LUA_REGISTRYINDEX, draft.self_ref);
    return 1;
}

static int
define_process(lua_State *L)
{
    check_arity(L, 1, 2, "process(body, options?)");
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (engine.next_type_id == LUA_MAXINTEGER)
        return luaL_error(L, "process type ID space exhausted");
    if (!lua_isnoneornil(L, 2)) {
        validate_options(L, 2, "defaults", "children_attached");
        raw_option(L, 2, "defaults");
        if (!lua_isnil(L, -1)) luaL_checktype(L, -1, LUA_TTABLE);
        lua_pop(L, 1);
        raw_option(L, 2, "children_attached");
        if (!lua_isnil(L, -1)) luaL_checktype(L, -1, LUA_TBOOLEAN);
        lua_pop(L, 1);
    }
    lua_settop(L, 2);
    lua_pushvalue(L, 1);
    lua_pushinteger(L, ++engine.next_type_id);
    if (lua_istable(L, 2)) {
        raw_option(L, 2, "defaults");
        if (!lua_isnil(L, -1))
            luaL_checktype(L, -1, LUA_TTABLE);
    } else {
        lua_pushnil(L);
    }
    if (lua_istable(L, 2)) {
        raw_option(L, 2, "children_attached");
        if (!lua_isnil(L, -1)) luaL_checktype(L, -1, LUA_TBOOLEAN);
        else { lua_pop(L, 1); lua_pushboolean(L, 1); }
    } else lua_pushboolean(L, 1);
    lua_pushcclosure(L, create_process, 4);
    return 1;
}

static void
push_process_handle(lua_State *L, const MvProcessInfo *info)
{
    Process *process = find_process_slot((lua_Integer)info->id);
    if (process) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, process->self_ref);
        return;
    }
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.process_handles");
    lua_rawgeti(L, -1, (lua_Integer)info->id);
    if (!lua_isnil(L, -1)) {
        lua_remove(L, -2);
        return;
    }
    lua_pop(L, 1);
    LuaSelf *self = lua_newuserdatauv(L, sizeof(*self), 1);
    *self = (LuaSelf){.id = (lua_Integer)info->id, .parent = (lua_Integer)info->creator_id};
    if (mv_process_ref_create(engine.context, info->id, &self->reference) != MV_OK)
        luaL_error(L, "failed to create process identity");
    lua_newtable(L);
    lua_setiuservalue(L, -2, 1);
    luaL_getmetatable(L, "malvado.process");
    lua_setmetatable(L, -2);
    lua_pushvalue(L, -1);
    lua_rawseti(L, -3, (lua_Integer)info->id);
    lua_remove(L, -2);
}

static int
find_by_type(lua_State *L)
{
    check_arity(L, 1, 1, "find(constructor)");
    if (!lua_iscfunction(L, 1) || lua_tocfunction(L, 1) != create_process)
        return luaL_error(L, "expected a process constructor");
    if (!lua_getupvalue(L, 1, 2))
        return luaL_error(L, "invalid process constructor");
    lua_Integer type_id = lua_tointeger(L, -1);
    lua_pop(L, 1);
    size_t count = mv_process_count(engine.context);
    if (count > SIZE_MAX / sizeof(MvProcessInfo))
        return luaL_error(L, "too many processes");
    MvProcessInfo *items = NULL;
    size_t total = 0;
    int captured = 0;
    for (int attempt = 0; attempt < 16 && !captured; ++attempt) {
        if (count > SIZE_MAX / sizeof(*items))
            return luaL_error(L, "too many processes");
        items = lua_newuserdatauv(L, count * sizeof(*items), 0);
        if (mv_process_find(engine.context, (uint64_t)type_id, items, count, &total) != MV_OK)
            return luaL_error(L, "failed to inspect processes");
        if (total > count) {
            lua_pop(L, 1);
            count = total;
        } else {
            captured = 1;
        }
    }
    if (!captured) return luaL_error(L, "process list changed during inspection");
    lua_newtable(L);
    lua_Integer result = 0;
    for (size_t i = 0; i < count && i < total; i++) {
        if (items[i].id <= LUA_MAXINTEGER) {
            push_process_handle(L, &items[i]);
            lua_seti(L, -2, ++result);
        }
    }
    return 1;
}

static int
hierarchy_query(lua_State *L, int direct)
{
    lua_Integer root = check_process_id(L, 1);
    int creation = 0;
    uint64_t type = 0;
    if (!lua_isnoneornil(L, 2)) {
        validate_options(L, 2, "relation", "type");
        raw_option(L, 2, "relation");
        if (!lua_isnil(L, -1)) {
            creation = parse_creation_relation(L, -1);
        }
        lua_pop(L, 1);
        raw_option(L, 2, "type");
        if (!lua_isnil(L, -1)) {
            if (!lua_iscfunction(L, -1) || lua_tocfunction(L, -1) != create_process ||
                !lua_getupvalue(L, -1, 2))
                return luaL_error(L, "expected a process constructor for type");
            type = (uint64_t)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    size_t count = mv_process_count(engine.context);
    if (count > SIZE_MAX / sizeof(MvProcessInfo))
        return luaL_error(L, "too many processes");
    MvProcessInfo *items = NULL;
    size_t total = 0;
    int captured = 0;
    for (int attempt = 0; attempt < 16 && !captured; ++attempt) {
        if (count > SIZE_MAX / sizeof(*items))
            return luaL_error(L, "too many processes");
        items = lua_newuserdatauv(L, count * sizeof(*items), 0);
        MvResult result;
        if (creation && direct)
            result = mv_process_creation_children(engine.context, (MvProcessId)root, type, items, count, &total);
        else if (creation)
            result = mv_process_creation_descendants(engine.context, (MvProcessId)root, type, items, count, &total);
        else if (direct)
            result = mv_process_children(engine.context, (MvProcessId)root, type, items, count, &total);
        else
            result = mv_process_descendants(engine.context, (MvProcessId)root, type, items, count, &total);
        if (result != MV_OK) return luaL_error(L, "invalid process query root");
        if (total > count) {
            lua_pop(L, 1);
            count = total;
        } else {
            captured = 1;
        }
    }
    if (!captured) return luaL_error(L, "process list changed during inspection");
    lua_newtable(L);
    lua_Integer output = 0;
    for (size_t i = 0; i < total && i < count; ++i) {
        push_process_handle(L, &items[i]);
        lua_seti(L, -2, ++output);
    }
    return 1;
}

static int
process_children(lua_State *L)
{
    check_arity(L, 1, 2, "children(process, options?)");
    return hierarchy_query(L, 1);
}

static int
process_descendants(lua_State *L)
{
    check_arity(L, 1, 2, "descendants(process, options?)");
    return hierarchy_query(L, 0);
}

static int
snapshot(lua_State *L)
{
    check_arity(L, 0, 0, "snapshot()");
    sync_processes();
    size_t count = 0, lineage_count = 0;
    MvInspectionHeader header;
    MvResult probe = mv_process_inspection_capture(engine.context, &header, NULL, 0, &count,
                                                   NULL, 0, &lineage_count);
    if (probe != MV_OK && probe != MV_BUFFER_TOO_SMALL)
        return luaL_error(L, "failed to inspect processes");
    MvProcessInfo *items = NULL;
    MvLineageInfo *lineage = NULL;
    size_t *draw_counts = NULL;
    size_t total = 0, lineage_total = 0;
    int captured = 0;
    for (int attempt = 0; attempt < 16 && !captured; ++attempt) {
        if (count > SIZE_MAX / sizeof(*items) || count > SIZE_MAX / sizeof(*draw_counts) ||
            lineage_count > SIZE_MAX / sizeof(*lineage) || !lua_checkstack(L, 8))
            return luaL_error(L, "inspection snapshot is too large");
        items = lua_newuserdatauv(L, count * sizeof(*items), 0);
        lineage = lua_newuserdatauv(L, lineage_count * sizeof(*lineage), 0);
        draw_counts = lua_newuserdatauv(L, count * sizeof(*draw_counts), 0);
        MvResult result = mv_process_inspection_capture(engine.context, &header, items, count, &total,
                                                        lineage, lineage_count, &lineage_total);
        if (result == MV_BUFFER_TOO_SMALL) {
            lua_pop(L, 3);
            count = total;
            lineage_count = lineage_total;
        } else if (result == MV_OK) {
            captured = 1;
        } else {
            return luaL_error(L, "failed to inspect processes");
        }
    }
    if (!captured) return luaL_error(L, "process list changed during inspection");
    if (header.tick > LUA_MAXINTEGER)
        return luaL_error(L, "inspection tick is too large");
    for (size_t i = 0; i < total; ++i) {
        MvProcessRef reference = {header.runtime, items[i].id};
        if (mv_process_draw_count(engine.context, reference, &draw_counts[i]) != MV_OK)
            return luaL_error(L, "process list changed during draw inspection");
    }
    MvRuntimeId runtime_id = header.runtime;
    char runtime_text[49];
    (void)snprintf(runtime_text, sizeof(runtime_text), "%016" PRIx64 "%016" PRIx64 "%016" PRIx64,
                   runtime_id.high, runtime_id.low, runtime_id.sequence);
    lua_newtable(L);
    lua_pushstring(L, runtime_text);
    lua_setfield(L, -2, "runtime");
    lua_pushinteger(L, (lua_Integer)header.tick);
    lua_setfield(L, -2, "tick");
    lua_newtable(L);
    lua_Integer result = 0;
    for (size_t i = 0; i < count && i < total; i++) {
        MvProcessInfo *p = &items[i];
        lua_createtable(L, 0, 8);
        lua_pushinteger(L, (lua_Integer)p->id); lua_setfield(L, -2, "id");
        if (p->parent) {
            lua_pushinteger(L, (lua_Integer)p->parent); lua_setfield(L, -2, "parent");
        }
        if (p->creator_id) {
            lua_pushinteger(L, (lua_Integer)p->creator_id); lua_setfield(L, -2, "creator_id");
        }
        lua_pushboolean(L, p->attached); lua_setfield(L, -2, "attached");
        lua_pushinteger(L, (lua_Integer)p->type); lua_setfield(L, -2, "type");
        lua_pushinteger(L, p->priority); lua_setfield(L, -2, "priority");
        lua_pushstring(L, process_status_name(p->status)); lua_setfield(L, -2, "status");
        lua_pushinteger(L, (lua_Integer)p->messages); lua_setfield(L, -2, "messages");
        lua_pushinteger(L, (lua_Integer)draw_counts[i]); lua_setfield(L, -2, "draw_commands");
        lua_pushboolean(L, p->status != MV_PROCESS_SLEEPING); lua_setfield(L, -2, "visible");
        lua_seti(L, -2, ++result);
    }
    lua_setfield(L, -2, "processes");
    lua_newtable(L);
    for (size_t i = 0; i < lineage_total && i < lineage_count; ++i) {
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, (lua_Integer)lineage[i].id);
        lua_setfield(L, -2, "id");
        if (lineage[i].creator_id) {
            lua_pushinteger(L, (lua_Integer)lineage[i].creator_id);
            lua_setfield(L, -2, "creator_id");
        }
        lua_pushboolean(L, lineage[i].alive);
        lua_setfield(L, -2, "alive");
        lua_seti(L, -2, (lua_Integer)i + 1);
    }
    lua_setfield(L, -2, "lineage");
    return 1;
}

static int
frame(lua_State *L)
{
    check_arity(L, 0, 0, "frame()");
    if (!engine.active || L != engine.active_thread || !lua_isyieldable(L))
        return luaL_error(L, "frame() must be called inside a process");
    Process *process = find_process(engine.active_id);
    if (process && process->legacy_frame) {
        process->legacy_frame = 0;
        lua_rawgeti(L, LUA_REGISTRYINDEX, process->self_ref);
        LuaSelf *self = lua_touserdata(L, -1);
        lua_getiuservalue(L, -1, 1);
        sync_process_collider(L, self, -1);
        lua_pop(L, 2);
    }
    return lua_yield(L, 0);
}

static int
queue_fade(lua_State *L, MvColor color, unsigned ticks)
{
    if (mv_fade_queue_push(&engine.fade, color, ticks) != 1)
        return luaL_error(L, "fade queue is full");
    return 0;
}

static void
advance_fade(void)
{
    (void)mv_fade_queue_step(&engine.fade);
}

/* The same channel keys are used by custom tables and palette values. */
static int
color_channel(lua_State *L, int index)
{
    if (lua_isinteger(L, index)) {
        lua_Integer key = lua_tointeger(L, index);
        return key >= 1 && key <= 4 ? (int)key - 1 : -1;
    }
    if (lua_type(L, index) == LUA_TSTRING) {
        static const char keys[] = "rgba";
        size_t length;
        const char *key = lua_tolstring(L, index, &length);
        const char *match = length == 1 ? memchr(keys, key[0], 4) : NULL;
        if (match) return (int)(match - keys);
    }
    return -1;
}

static int
constant_color_index(lua_State *L)
{
    const MvColor *color = luaL_checkudata(L, 1, "malvado.color");
    if (lua_rawlen(L, 1) != sizeof(*color))
        return luaL_error(L, "invalid palette color");
    int channel = color_channel(L, 2);
    if (channel < 0) return 0;
    unsigned char channels[] = {color->r, color->g, color->b, color->a};
    lua_pushinteger(L, channels[channel]);
    return 1;
}

static int
constant_color_newindex(lua_State *L)
{
    return luaL_error(L, "palette colors are read-only");
}

static MvColor
check_color(lua_State *L, int index)
{
    if (lua_type(L, index) == LUA_TUSERDATA && lua_rawlen(L, index) == sizeof(MvColor)) {
        const MvColor *constant = luaL_testudata(L, index, "malvado.color");
        if (constant) return *constant;
    }
    if (!lua_istable(L, index))
        luaL_error(L, "expected a color table or palette color");
    index = lua_absindex(L, index);
    unsigned char channels[] = {0, 0, 0, 255};
    unsigned present = 0;
    int key_type = LUA_TNONE;
    lua_pushnil(L);
    while (lua_next(L, index)) {
        int channel = color_channel(L, -2);
        if (channel < 0)
            luaL_error(L, "unknown color field");
        int type = lua_type(L, -2);
        if (key_type != LUA_TNONE && key_type != type)
            luaL_error(L, "color cannot mix positional and named fields");
        key_type = type;
        lua_Integer value = lua_tointeger(L, -1);
        if (!lua_isinteger(L, -1) || value < 0 || value > 255)
            luaL_error(L, "color channel %d must be an integer in 0..255", channel + 1);
        channels[channel] = (unsigned char)value;
        present |= 1u << channel;
        lua_pop(L, 1);
    }
    if ((present & 7u) != 7u)
        luaL_error(L, "color requires red, green, and blue channels");
    return (MvColor){channels[0], channels[1], channels[2], channels[3]};
}

static void
push_color(lua_State *L, MvColor color)
{
    lua_createtable(L, 4, 0);
    unsigned char channels[4] = {color.r, color.g, color.b, color.a};
    for (int i = 0; i < 4; ++i) {
        lua_pushinteger(L, channels[i]);
        lua_rawseti(L, -2, i + 1);
    }
}

enum { COLOR_RGB, COLOR_RGBA, COLOR_HSV, COLOR_HSL, COLOR_FROM_HEX,
       COLOR_TO_HEX, COLOR_TO_HSV, COLOR_TO_HSL, COLOR_LERP, COLOR_LIGHTEN,
       COLOR_DARKEN, COLOR_GRAYSCALE, COLOR_WITH_ALPHA };

enum { PALETTE_CREATE, PALETTE_SIZE, PALETTE_GET, PALETTE_SET,
       PALETTE_COLORS, PALETTE_CLONE, PALETTE_FIND, PALETTE_ROTATE };

typedef struct {
    const char *name;
    const char *alias;
    int operation;
    int palette;
} LuaColorOperation;

static const LuaColorOperation color_operations[] = {
    {"rgb", "rgb", COLOR_RGB, 0}, {"rgba", "rgba", COLOR_RGBA, 0},
    {"hsv", "hsv", COLOR_HSV, 0}, {"hsl", "hsl", COLOR_HSL, 0},
    {"color_from_hex", "from_hex", COLOR_FROM_HEX, 0},
    {"color_to_hex", "to_hex", COLOR_TO_HEX, 0},
    {"color_to_hsv", "to_hsv", COLOR_TO_HSV, 0},
    {"color_to_hsl", "to_hsl", COLOR_TO_HSL, 0},
    {"color_lerp", "lerp", COLOR_LERP, 0},
    {"color_lighten", "lighten", COLOR_LIGHTEN, 0},
    {"color_darken", "darken", COLOR_DARKEN, 0},
    {"color_grayscale", "grayscale", COLOR_GRAYSCALE, 0},
    {"color_with_alpha", "with_alpha", COLOR_WITH_ALPHA, 0},
    {"palette_create", "create", PALETTE_CREATE, 1},
    {"palette_size", "size", PALETTE_SIZE, 1},
    {"palette_get", "get", PALETTE_GET, 1},
    {"palette_set", "set", PALETTE_SET, 1},
    {"palette_colors", "colors", PALETTE_COLORS, 1},
    {"palette_clone", "clone", PALETTE_CLONE, 1},
    {"palette_find", "find", PALETTE_FIND, 1},
    {"palette_rotate", "rotate", PALETTE_ROTATE, 1},
};

static lua_Integer
color_integer(lua_State *L, int index, const char *what)
{
    if (lua_type(L, index) != LUA_TNUMBER || !lua_isinteger(L, index))
        luaL_error(L, "%s must be an integer", what);
    return lua_tointeger(L, index);
}

static int
color_operation(lua_State *L)
{
    int op = (int)lua_tointeger(L, lua_upvalueindex(1));
    MvColor color, out;
    double values[3];
    MvResult result = MV_INVALID_ARGUMENT;
    if (op == COLOR_RGB || op == COLOR_RGBA) {
        int n = op == COLOR_RGB ? 3 : 4;
        check_arity(L, n, n, op == COLOR_RGB ? "rgb(r, g, b)" : "rgba(r, g, b, a)");
        uint32_t c[4] = {0, 0, 0, 255};
        for (int i = 0; i < n; ++i) {
            lua_Integer v = color_integer(L, i + 1, "color channel");
            if (v < 0 || v > 255) return luaL_error(L, "color channels must be integers in 0..255");
            c[i] = (uint32_t)v;
        }
        result = op == COLOR_RGB ? mv_color_rgb(c[0], c[1], c[2], &out) : mv_color_rgba(c[0], c[1], c[2], c[3], &out);
    } else if (op == COLOR_HSV || op == COLOR_HSL) {
        check_arity(L, 3, 4, op == COLOR_HSV ? "hsv(hue, saturation, value, alpha?)" : "hsl(hue, saturation, lightness, alpha?)");
        for (int i = 0; i < 3; ++i) { check_finite_argument(L, i + 1, "color component"); values[i] = lua_tonumber(L, i + 1); }
        uint32_t alpha = 255;
        if (lua_gettop(L) == 4 && !lua_isnil(L, 4)) {
            lua_Integer v = color_integer(L, 4, "alpha");
            if (v < 0 || v > 255) return luaL_error(L, "alpha must be an integer in 0..255");
            alpha = (uint32_t)v;
        }
        result = op == COLOR_HSV ? mv_color_hsv(values[0], values[1], values[2], alpha, &out) : mv_color_hsl(values[0], values[1], values[2], alpha, &out);
    } else if (op == COLOR_FROM_HEX) {
        check_arity(L, 1, 1, "color_from_hex(text)");
        size_t length; const char *text = check_string(L, 1, &length);
        result = mv_color_from_hex(text, length, &out);
    } else if (op == COLOR_TO_HEX) {
        check_arity(L, 1, 1, "color_to_hex(color)"); color = check_color(L, 1);
        char text[10]; result = mv_color_to_hex(color, text, sizeof(text));
        if (result == MV_OK) { lua_pushstring(L, text); return 1; }
    } else if (op == COLOR_TO_HSV || op == COLOR_TO_HSL) {
        check_arity(L, 1, 1, "color_to_hsv(color) or color_to_hsl(color)"); color = check_color(L, 1);
        double hue, saturation, third; unsigned char alpha;
        result = op == COLOR_TO_HSV ? mv_color_to_hsv(color, &hue, &saturation, &third, &alpha) : mv_color_to_hsl(color, &hue, &saturation, &third, &alpha);
        if (result == MV_OK) { lua_pushnumber(L, hue); lua_pushnumber(L, saturation); lua_pushnumber(L, third); lua_pushinteger(L, alpha); return 4; }
    } else if (op == COLOR_LERP) {
        check_arity(L, 3, 3, "color_lerp(from, to, amount)"); color = check_color(L, 1); MvColor to = check_color(L, 2);
        check_finite_argument(L, 3, "amount"); result = mv_color_lerp(color, to, lua_tonumber(L, 3), &out);
    } else {
        int count = op == COLOR_GRAYSCALE ? 1 : 2;
        check_arity(L, count, count, "color operation(color, amount?)"); color = check_color(L, 1);
        if (op == COLOR_GRAYSCALE) { out = mv_color_grayscale(color); push_color(L, out); return 1; }
        if (op == COLOR_WITH_ALPHA) { lua_Integer a = color_integer(L, 2, "alpha"); if (a < 0 || a > 255) return luaL_error(L, "alpha must be an integer in 0..255"); result = mv_color_with_alpha(color, (uint32_t)a, &out); }
        else { check_finite_argument(L, 2, "amount"); result = op == COLOR_LIGHTEN ? mv_color_lighten(color, lua_tonumber(L, 2), &out) : mv_color_darken(color, lua_tonumber(L, 2), &out); }
    }
    if (result != MV_OK) return luaL_error(L, "invalid color operation (%d)", result);
    push_color(L, out); return 1;
}

static int
palette_gc(lua_State *L)
{
    LuaPalette *palette = luaL_checkudata(L, 1, "malvado.palette");
    if (palette->value) { (void)mv_palette_release(palette->value); palette->value = NULL; }
    return 0;
}

static int
palette_equal(lua_State *L)
{
    LuaPalette *left = luaL_testudata(L, 1, "malvado.palette");
    LuaPalette *right = luaL_testudata(L, 2, "malvado.palette");
    lua_pushboolean(L, left && right && left->value && left->value == right->value);
    return 1;
}

static LuaPalette *
check_palette(lua_State *L, int index)
{
    LuaPalette *palette = luaL_checkudata(L, index, "malvado.palette");
    if (!palette->value) luaL_error(L, "palette is closed");
    return palette;
}

static void validate_table_keys(lua_State *L, int index,
                                const char *const *names, size_t count);

static int
palette_operation(lua_State *L)
{
    int op = (int)lua_tointeger(L, lua_upvalueindex(1));
    MvResult result = MV_INVALID_ARGUMENT;
    if (op == PALETTE_CREATE) {
        check_arity(L, 1, 1, "palette_create(colors)"); luaL_checktype(L, 1, LUA_TTABLE);
        if (lua_getmetatable(L, 1)) return luaL_error(L, "palette colors cannot have a metatable");
        size_t count = lua_rawlen(L, 1);
        if (!count || count > 256) return luaL_error(L, "palette requires 1..256 colors");
        MvColor colors[256]; int table = lua_absindex(L, 1);
        lua_pushnil(L);
        while (lua_next(L, table)) {
            if (!lua_isinteger(L, -2)) return luaL_error(L, "palette colors must be a dense sequence");
            lua_Integer key = lua_tointeger(L, -2);
            if (key < 1 || key > (lua_Integer)count) return luaL_error(L, "palette colors must be a dense sequence");
            lua_pop(L, 1);
        }
        for (size_t i = 0; i < count; ++i) { lua_rawgeti(L, table, (lua_Integer)i + 1); colors[i] = check_color(L, -1); lua_pop(L, 1); }
        LuaPalette *handle = lua_newuserdatauv(L, sizeof(*handle), 0); handle->value = NULL;
        luaL_setmetatable(L, "malvado.palette");
        result = mv_palette_create(colors, count, &handle->value);
        if (result != MV_OK) return luaL_error(L, "palette creation failed (%d)", result);
        return 1;
    }
    if (op == PALETTE_SIZE) {
        check_arity(L, 1, 1, "palette_size(palette)"); size_t n; result = mv_palette_size(check_palette(L, 1)->value, &n);
        if (result == MV_OK) { lua_pushinteger(L, (lua_Integer)n); return 1; }
    } else if (op == PALETTE_GET) {
        check_arity(L, 2, 2, "palette_get(palette, index)"); LuaPalette *p = check_palette(L, 1); lua_Integer i = color_integer(L, 2, "palette index");
        size_t size; mv_palette_size(p->value, &size); if (i < 0 || (uint64_t)i >= size) return luaL_error(L, "palette index is out of range"); MvColor c; result = mv_palette_get(p->value, (size_t)i, &c); if (result == MV_OK) { push_color(L, c); return 1; }
    } else if (op == PALETTE_SET) {
        check_arity(L, 3, 3, "palette_set(palette, index, color)"); LuaPalette *p = check_palette(L, 1); lua_Integer i = color_integer(L, 2, "palette index"); size_t size; mv_palette_size(p->value, &size); if (i < 0 || (uint64_t)i >= size) return luaL_error(L, "palette index is out of range"); MvColor c = check_color(L, 3); result = mv_palette_set(p->value, (size_t)i, c);
    } else if (op == PALETTE_COLORS) {
        check_arity(L, 1, 1, "palette_colors(palette)"); LuaPalette *p = check_palette(L, 1); size_t n; result = mv_palette_size(p->value, &n); if (result != MV_OK) goto palette_error;
        MvColor colors[256]; result = mv_palette_copy(p->value, colors, n); if (result == MV_OK) { lua_createtable(L, (int)n, 0); for (size_t i = 0; i < n; ++i) { push_color(L, colors[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
    } else if (op == PALETTE_CLONE) {
        check_arity(L, 1, 1, "palette_clone(palette)"); LuaPalette *p = check_palette(L, 1); LuaPalette *copy = lua_newuserdatauv(L, sizeof(*copy), 0); copy->value = NULL; luaL_setmetatable(L, "malvado.palette"); result = mv_palette_clone(p->value, &copy->value); if (result == MV_OK) return 1;
    } else if (op == PALETTE_FIND) {
        check_arity(L, 2, 2, "palette_find(palette, color)"); LuaPalette *p = check_palette(L, 1); MvColor c = check_color(L, 2); size_t index; result = mv_palette_find(p->value, c, &index); if (result == MV_OK) { lua_pushinteger(L, (lua_Integer)index); return 1; } if (result == MV_NOT_FOUND) { lua_pushnil(L); return 1; }
    } else {
        check_arity(L, 2, 2, "palette_rotate(palette, options)"); LuaPalette *p = check_palette(L, 1);
        static const char *const keys[] = {"first", "last", "steps"}; validate_table_keys(L, 2, keys, 3);
        raw_option(L, 2, "first"); lua_Integer first = color_integer(L, -1, "palette first index"); lua_pop(L, 1);
        raw_option(L, 2, "last"); lua_Integer last = color_integer(L, -1, "palette last index"); lua_pop(L, 1);
        lua_Integer steps = 1; raw_option(L, 2, "steps"); if (!lua_isnil(L, -1)) steps = color_integer(L, -1, "rotation steps"); lua_pop(L, 1);
        size_t size; mv_palette_size(p->value, &size);
        if (first < 0 || last < 0 || (uint64_t)first >= size || (uint64_t)last >= size) return luaL_error(L, "palette range is out of bounds");
        result = mv_palette_rotate(p->value, (size_t)first, (size_t)last, (int64_t)steps);
    }
    if (result != MV_OK) { palette_error: return luaL_error(L, "palette operation failed (%d)", result); }
    return 0;
}

/* Options tables accept only documented keys. Report unknown keys clearly. */
static void
validate_table_keys(lua_State *L, int index, const char *const *names, size_t count)
{
    index = lua_absindex(L, index);
    luaL_checktype(L, index, LUA_TTABLE);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        size_t length = 0;
        const char *name = lua_type(L, -2) == LUA_TSTRING ? lua_tolstring(L, -2, &length) : NULL;
        int known = 0;
        if (name && strlen(name) == length)
            for (size_t i = 0; i < count; ++i)
                if (strcmp(name, names[i]) == 0) {
                    known = 1;
                    break;
                }
        if (!known) {
            if (!name)
                luaL_error(L, "option names must be strings");
            lua_pop(L, 1);
            luaL_error(L, "unknown option: %s", name);
        }
        lua_pop(L, 1);
    }
}

static void
check_single_options(lua_State *L, const char *const *keys, size_t count)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    if (lua_gettop(L) != 1)
        luaL_error(L, "expected one options table");
    validate_table_keys(L, 1, keys, count);
}

static unsigned
fade_duration_ticks(lua_State *L, int index)
{
    double duration_ms = 250;
    if (!lua_isnoneornil(L, index)) {
        if (lua_type(L, index) != LUA_TNUMBER)
            luaL_error(L, "fade duration must be a number in milliseconds");
        duration_ms = lua_tonumber(L, index);
    }
    if (!isfinite(duration_ms) || duration_ms < 0 ||
        duration_ms > LUA_FADE_MAX_TICKS * 1000.0 / LUA_SIMULATION_HZ)
        luaL_error(L, "fade duration must be finite, non-negative, and at most 1000000 simulation ticks");

    unsigned ticks = (unsigned)(duration_ms * LUA_SIMULATION_HZ / 1000.0);
    /* Compare in milliseconds so rounding in the scaled value cannot hide
     * a duration just above a tick boundary. */
    if (duration_ms > ticks * 1000.0 / LUA_SIMULATION_HZ)
        ++ticks;
    return ticks;
}

static int
fade_to(lua_State *L)
{
    static const char *const keys[] = {"color", "duration_ms"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "color");
    MvColor color = check_color(L, -1);
    lua_pop(L, 1);
    raw_option(L, 1, "duration_ms");
    return queue_fade(L, color, fade_duration_ticks(L, -1));
}

static int
queue_black_fade(lua_State *L, unsigned ticks)
{
    int opaque = lua_toboolean(L, lua_upvalueindex(1));
    return queue_fade(L, (MvColor){0, 0, 0, opaque ? 255 : 0}, ticks);
}

static int
fade_switch(lua_State *L)
{
    if (lua_gettop(L) > 1)
        return luaL_error(L, "expected at most one fade duration");
    return queue_black_fade(L, fade_duration_ticks(L, 1));
}

static int
legacy_fade_switch(lua_State *L)
{
    lua_Integer ticks = luaL_optinteger(L, 1, 16);
    if (ticks < 0 || ticks > LUA_FADE_MAX_TICKS)
        return luaL_error(L, "invalid fade duration");
    return queue_black_fade(L, (unsigned)ticks);
}

static void
register_fade_switches(lua_State *L, lua_CFunction function)
{
    lua_pushboolean(L, 1);
    lua_pushcclosure(L, function, 1);
    lua_setfield(L, -2, "fade_off");
    lua_pushboolean(L, 0);
    lua_pushcclosure(L, function, 1);
    lua_setfield(L, -2, "fade_on");
}

static int
fade_active(lua_State *L)
{
    if (lua_gettop(L) != 0)
        return luaL_error(L, "expected fade_active()");
    lua_pushboolean(L, mv_fade_queue_active(&engine.fade));
    return 1;
}

static int
fade_color(lua_State *L)
{
    if (lua_gettop(L) != 0)
        return luaL_error(L, "expected fade_color()");
    push_color(L, engine.fade.fade.current);
    return 1;
}

static int
set_color(lua_State *L)
{
    check_arity(L, 1, 1, "set_color(color)");
    MvColor color = check_color(L, 1);
    MvDrawState next = engine.draw;
    if (!mv_draw_state_color(&next, color.r, color.g, color.b, color.a))
        return luaL_error(L, "color must be in 0..255");
    engine.draw = next;
    return 0;
}

static int
drawing_integer(lua_State *L, int options, const char *name)
{
    raw_option(L, options, name);
    int is_integer;
    lua_Integer value = to_integer(L, -1, &is_integer);
    if (!is_integer)
        luaL_error(L, "%s must be an integer", name);
    lua_pop(L, 1);
    if (value < INT_MIN || value > INT_MAX)
        luaL_error(L, "%s is outside the supported integer range", name);
    return (int)value;
}

static int
drawing_flag(lua_State *L, const char *name, int fallback)
{
    raw_option(L, 1, name);
    int value = fallback;
    if (!lua_isnil(L, -1)) {
        if (!lua_isboolean(L, -1))
            luaL_error(L, "%s must be a boolean", name);
        value = lua_toboolean(L, -1);
    }
    lua_pop(L, 1);
    return value;
}

static double
drawing_number(lua_State *L, const char *name)
{
    raw_option(L, 1, name);
    if (lua_type(L, -1) != LUA_TNUMBER)
        luaL_error(L, "%s must be a number", name);
    double value = lua_tonumber(L, -1);
    lua_pop(L, 1);
    return value;
}

static double
drawing_optional_number(lua_State *L, const char *name, double fallback)
{
    raw_option(L, 1, name);
    int absent = lua_isnil(L, -1);
    lua_pop(L, 1);
    return absent ? fallback : drawing_number(L, name);
}

/* Read a list of {x = integer, y = integer} tables. Return the number of points. */
static size_t
drawing_points(lua_State *L, MvDrawPoint points[MV_DRAW_MAX_POINTS])
{
    static const char *const keys[] = {"x", "y"};
    raw_option(L, 1, "points");
    if (!lua_istable(L, -1))
        luaL_error(L, "points must be a list of {x = integer, y = integer} tables");
    int list = lua_absindex(L, -1);
    size_t count = (size_t)lua_rawlen(L, list), fields = 0;
    if (count > MV_DRAW_MAX_POINTS)
        luaL_error(L, "points must have at most %d items", MV_DRAW_MAX_POINTS);
    lua_pushnil(L);
    while (fields <= count && lua_next(L, list)) {
        ++fields;
        lua_pop(L, 1);
    }
    if (fields > count) luaL_error(L, "points must be a list without other fields");
    for (size_t i = 0; i < count; ++i) {
        /* A missing item makes this fail, so the list has no holes. */
        if (lua_rawgeti(L, list, (lua_Integer)i + 1) != LUA_TTABLE)
            luaL_error(L, "point %d must be a table with x and y", (int)i + 1);
        int point = lua_absindex(L, -1);
        validate_table_keys(L, point, keys, 2);
        points[i] = (MvDrawPoint){drawing_integer(L, point, "x"), drawing_integer(L, point, "y")};
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return count;
}

static MvColor
option_color(lua_State *L, MvColor fallback)
{
    raw_option(L, 1, "color");
    MvColor color = lua_isnil(L, -1) ? fallback : check_color(L, -1);
    lua_pop(L, 1);
    return color;
}

static Process *
active_drawing_process(lua_State *L)
{
    if (!engine.active || L != engine.active_thread)
        luaL_error(L, "drawing must be called inside a process");
    Process *process = find_process(engine.active_id);
    if (!process)
        luaL_error(L, "drawing must be called inside a live process");
    return process;
}

static MvProcessRef
drawing_process(lua_State *L)
{
    Process *process = active_drawing_process(L);
    return (MvProcessRef){engine.runtime_id, (MvProcessId)process->id};
}

static int
drawing_result(lua_State *L, MvResult result, const char *geometry_error)
{
    if (result == MV_INVALID_ARGUMENT)
        return luaL_error(L, "%s", geometry_error);
    if (result != MV_OK)
        return luaL_error(L, "cannot append primitive command");
    return 0;
}

static int
draw_rect(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "width", "height", "radius", "filled",
                                       "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    int width = drawing_integer(L, 1, "width");
    int height = drawing_integer(L, 1, "height");
    double radius = drawing_optional_number(L, "radius", 0);
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_rect(engine.context, drawing_process(L),
        x, y, width, height, radius, filled, thickness, color);
    return drawing_result(L, result, "invalid rectangle dimensions, bounds, corner radius or thickness");
}

static int
draw_circle(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "radius", "filled", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    int radius = drawing_integer(L, 1, "radius");
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_circle_styled(engine.context, drawing_process(L),
        x, y, radius, filled, thickness, color);
    return drawing_result(L, result, "invalid circle radius, bounds or thickness");
}

static int
draw_line(lua_State *L)
{
    static const char *const keys[] = {"x1", "y1", "x2", "y2", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x1 = drawing_integer(L, 1, "x1");
    int y1 = drawing_integer(L, 1, "y1");
    int x2 = drawing_integer(L, 1, "x2");
    int y2 = drawing_integer(L, 1, "y2");
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_line(engine.context, drawing_process(L),
        x1, y1, x2, y2, thickness, color);
    return drawing_result(L, result, "thickness is outside the supported positive range");
}

static int
draw_point(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_point(engine.context, drawing_process(L),
        x, y, color);
    return drawing_result(L, result, "point is outside the supported coordinate range");
}

static int
draw_triangle(lua_State *L)
{
    static const char *const keys[] = {"x1", "y1", "x2", "y2", "x3", "y3", "filled", "thickness",
                                       "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x1 = drawing_integer(L, 1, "x1");
    int y1 = drawing_integer(L, 1, "y1");
    int x2 = drawing_integer(L, 1, "x2");
    int y2 = drawing_integer(L, 1, "y2");
    int x3 = drawing_integer(L, 1, "x3");
    int y3 = drawing_integer(L, 1, "y3");
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_triangle(engine.context, drawing_process(L),
        x1, y1, x2, y2, x3, y3, filled, thickness, color);
    return drawing_result(L, result, "invalid triangle: the corners are on one line or too far apart, or the thickness is invalid");
}

static int
draw_ellipse(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "radius_x", "radius_y", "angle", "filled",
                                       "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    int radius_x = drawing_integer(L, 1, "radius_x");
    int radius_y = drawing_integer(L, 1, "radius_y");
    double angle = drawing_optional_number(L, "angle", 0);
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_ellipse(engine.context, drawing_process(L),
        x, y, radius_x, radius_y, angle, filled, thickness, color);
    return drawing_result(L, result, "invalid ellipse radii, bounds, angle or thickness");
}

static int
draw_polygon(lua_State *L)
{
    static const char *const keys[] = {"points", "filled", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    MvDrawPoint points[MV_DRAW_MAX_POINTS];
    size_t count = drawing_points(L, points);
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_polygon(engine.context, drawing_process(L),
        points, count, filled, thickness, color);
    return drawing_result(L, result, "invalid polygon: use 3 to 256 different points, edges that do not touch or cross, and a valid thickness");
}

static int
draw_polyline(lua_State *L)
{
    static const char *const keys[] = {"points", "closed", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    MvDrawPoint points[MV_DRAW_MAX_POINTS];
    size_t count = drawing_points(L, points);
    int closed = drawing_flag(L, "closed", 0);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_polyline(engine.context, drawing_process(L),
        points, count, closed, thickness, color);
    return drawing_result(L, result, "invalid polyline: use 2 to 256 points, at least 3 different points if closed, and a valid thickness");
}

static int
draw_arc(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "radius", "start_angle", "sweep_angle",
                                       "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    int radius = drawing_integer(L, 1, "radius");
    double start = drawing_number(L, "start_angle");
    double sweep = drawing_number(L, "sweep_angle");
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_arc(engine.context, drawing_process(L),
        x, y, radius, start, sweep, thickness, color);
    return drawing_result(L, result, "invalid arc radius, bounds, angle or thickness: sweep_angle must be in -360..360");
}

static int
draw_sector(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "radius", "start_angle", "sweep_angle",
                                       "filled", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x");
    int y = drawing_integer(L, 1, "y");
    int radius = drawing_integer(L, 1, "radius");
    double start = drawing_number(L, "start_angle");
    double sweep = drawing_number(L, "sweep_angle");
    int filled = drawing_flag(L, "filled", 1);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_sector(engine.context, drawing_process(L),
        x, y, radius, start, sweep, filled, thickness, color);
    return drawing_result(L, result, "invalid sector radius, bounds, angle or thickness: sweep_angle must be in -360..360");
}

static int
draw_bezier(lua_State *L)
{
    static const char *const keys[] = {"points", "thickness", "color"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    MvDrawPoint points[MV_DRAW_MAX_POINTS];
    size_t count = drawing_points(L, points);
    double thickness = drawing_optional_number(L, "thickness", 1);
    MvColor color = option_color(L, engine.draw.color);
    MvResult result = mv_process_draw_bezier(engine.context, drawing_process(L),
        points, count, thickness, color);
    return drawing_result(L, result, "invalid Bezier curve: use 3 or 4 points and a valid thickness");
}

static int
refresh_window_size(void)
{
    if (engine.headless)
        return engine.width > 0 && engine.height > 0;
    int width, height;
    if (!engine.window || !mv_window_size(&width, &height))
        return 0;
    engine.width = width;
    engine.height = height;
    if (!engine.virtual_resolution) {
        engine.game_width = width;
        engine.game_height = height;
    }
    return 1;
}

static int
push_window_size(lua_State *L)
{
    if (!engine.started)
        return luaL_error(L, "window size is not available before start");
    if (!refresh_window_size())
        return luaL_error(L, "window is not available");
    lua_pushinteger(L, engine.width);
    lua_pushinteger(L, engine.height);
    return 2;
}

static int
window_size(lua_State *L)
{
    check_arity(L, 0, 0, "window_size()");
    return push_window_size(L);
}

static int
game_size(lua_State *L)
{
    check_arity(L, 0, 0, "game_size()");
    if (!engine.started) return luaL_error(L, "game size is not available before start");
    int width = engine.game_width, height = engine.game_height;
    if (!engine.headless && (!engine.window || !mv_game_size(&width, &height)))
        return luaL_error(L, "game size is not available");
    lua_pushinteger(L, width);
    lua_pushinteger(L, height);
    return 2;
}

static int
window_to_game(lua_State *L)
{
    check_arity(L, 2, 2, "window_to_game(x, y)");
    if (!engine.window || engine.headless) { lua_pushnil(L); return 1; }
    if (lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER)
        return luaL_error(L, "window_to_game coordinates must be numbers");
    double game_x, game_y;
    if (!mv_window_to_game(lua_tonumber(L, 1), lua_tonumber(L, 2), &game_x, &game_y)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, game_x);
    lua_pushnumber(L, game_y);
    return 2;
}

static int
valid_window_dimension(lua_State *L, int index)
{
    return lua_isinteger(L, index) && lua_tointeger(L, index) > 0 &&
           lua_tointeger(L, index) <= INT_MAX;
}

static MvWindowMode
check_window_mode(lua_State *L, int index)
{
    if (lua_type(L, index) != LUA_TSTRING)
        luaL_argerror(L, index, "mode must be a window mode constant");
    size_t length;
    const char *mode = lua_tolstring(L, index, &length);
    if (strlen(mode) != length) luaL_argerror(L, index, "mode contains a zero byte");
    if (strcmp(mode, "windowed") == 0) return MV_WINDOW_MODE_WINDOWED;
    if (strcmp(mode, "borderless") == 0) return MV_WINDOW_MODE_BORDERLESS;
    if (strcmp(mode, "fullscreen") == 0) return MV_WINDOW_MODE_FULLSCREEN;
    luaL_argerror(L, index, "mode must be WINDOW_MODE_WINDOWED, WINDOW_MODE_BORDERLESS, or WINDOW_MODE_FULLSCREEN");
    return MV_WINDOW_MODE_WINDOWED;
}

static int
set_window_mode(lua_State *L)
{
    check_arity(L, 1, 1, "set_mode(mode)");
    if (!engine.game_live || engine.headless || !engine.window)
        return luaL_error(L, "window mode requires a running graphical game");
    MvWindowMode mode = check_window_mode(L, 1);
    if (!mv_window_set_mode(mode)) return luaL_error(L, "could not change window mode");
    return 0;
}

static int
window_mode(lua_State *L)
{
    check_arity(L, 0, 0, "mode()");
    MvWindowMode mode;
    if (!engine.window || !mv_window_mode(&mode)) return luaL_error(L, "window mode is unavailable");
    lua_pushstring(L, mode == MV_WINDOW_MODE_WINDOWED ? "windowed" :
        mode == MV_WINDOW_MODE_BORDERLESS ? "borderless" : "fullscreen");
    return 1;
}

static int
set_window_size(lua_State *L)
{
    check_arity(L, 2, 2, "set_window_size(width, height)");
    if (!engine.game_live)
        return luaL_error(L, "set_window_size() requires a running game");
    if (!valid_window_dimension(L, 1))
        return luaL_argerror(L, 1, "width must be a positive integer in C int range");
    if (!valid_window_dimension(L, 2))
        return luaL_argerror(L, 2, "height must be a positive integer in C int range");
    int width = (int)lua_tointeger(L, 1);
    int height = (int)lua_tointeger(L, 2);
    if (engine.headless) {
        if (width != engine.width || height != engine.height)
            engine.resize_pending = 1;
        engine.width = width;
        engine.height = height;
        if (!engine.virtual_resolution) {
            engine.game_width = width;
            engine.game_height = height;
        }
    } else if (!engine.window || !mv_window_set_size(width, height) || !refresh_window_size()) {
        return luaL_error(L, "could not resize window");
    }
    return 0;
}

static int
window_resized(lua_State *L)
{
    check_arity(L, 0, 0, "window_resized()");
    if (!engine.started)
        return luaL_error(L, "window resize state is not available before start");
    lua_pushboolean(L, engine.headless ? engine.resize_committed : mv_window_resized());
    return 1;
}

static int
window_position(lua_State *L)
{
    check_arity(L, 0, 0, "window_position()");
    int x, y;
    if (!engine.window || !mv_window_position(&x, &y))
        return luaL_error(L, "window position is unavailable");
    lua_pushinteger(L, x); lua_pushinteger(L, y);
    return 2;
}

static int
set_window_position(lua_State *L)
{
    check_arity(L, 2, 2, "set_window_position(x, y)");
    for (int i = 1; i <= 2; ++i)
        if (!lua_isinteger(L, i) || lua_tointeger(L, i) < INT_MIN ||
            lua_tointeger(L, i) > INT_MAX)
            return luaL_argerror(L, i, "coordinate must be a signed C integer");
    if (!engine.window || !mv_window_set_position((int)lua_tointeger(L, 1),
                                                   (int)lua_tointeger(L, 2)))
        return luaL_error(L, "window position request is unsupported or failed");
    return 0;
}

static int
window_center(lua_State *L)
{
    check_arity(L, 0, 0, "window_center()");
    if (!engine.window || !mv_window_center())
        return luaL_error(L, "window centering is unsupported or failed");
    return 0;
}

static int
window_focused(lua_State *L)
{
    check_arity(L, 0, 0, "window_focused()");
    if (!engine.window) return luaL_error(L, "window focus is unavailable");
    int focused = mv_window_focused();
    if (focused < 0) return luaL_error(L, "window focus is unsupported");
    lua_pushboolean(L, focused);
    return 1;
}

static int
window_state(lua_State *L)
{
    check_arity(L, 0, 0, "window_state()");
    MvWindowState state;
    if (!engine.window || !mv_window_state(&state))
        return luaL_error(L, "window state is unavailable");
    lua_pushstring(L, state == MV_WINDOW_STATE_MINIMIZED ? "minimized" :
                      state == MV_WINDOW_STATE_MAXIMIZED ? "maximized" : "normal");
    return 1;
}

#define WINDOW_ACTION(name, native, signature) \
static int name(lua_State *L) { \
    check_arity(L, 0, 0, signature); \
    if (!engine.window || !native()) return luaL_error(L, "window operation is unsupported or failed"); \
    return 0; \
}
WINDOW_ACTION(window_minimize, mv_window_minimize, "window_minimize()")
WINDOW_ACTION(window_maximize, mv_window_maximize, "window_maximize()")
WINDOW_ACTION(window_restore, mv_window_restore, "window_restore()")
#undef WINDOW_ACTION

static int
legacy_screen_dimension(lua_State *L)
{
    int dimension = (int)lua_tointeger(L, lua_upvalueindex(1));
    push_window_size(L);
    lua_pushvalue(L, dimension == 0 ? -2 : -1);
    return 1;
}

static int
set_title(lua_State *L)
{
    check_arity(L, 1, 1, "set_title(title)");
    size_t length;
    const char *title = check_string(L, 1, &length);
    if (strlen(title) != length)
        return luaL_error(L, "title contains a zero byte");
    if (!engine.window || !mv_window_set_title(title))
        return luaL_error(L, "window is not available");
    return 0;
}

static int
clear_screen(lua_State *L)
{
    check_arity(L, 1, 1, "clear_screen(color)");
    MvColor color = check_color(L, 1);
    MvDrawState next = engine.draw;
    /* The background is always opaque; only the RGB channels are used. */
    if (!mv_draw_state_background(&next, color.r, color.g, color.b))
        return luaL_error(L, "color must be in 0..255");
    engine.draw = next;
    return 0;
}

static int
query_key(lua_State *L, int (*query)(MvKey))
{
    check_arity(L, 1, 1, "a key name");
    size_t length;
    const char *s = check_string(L, 1, &length);
    MvKey parsed;
    if (strlen(s) != length || !mv_key_from_name(s, &parsed))
        return luaL_error(L, "unsupported key: %s", s);
    lua_pushboolean(L, !engine.headless && query(parsed));
    return 1;
}

static int
key(lua_State *L)
{
    return query_key(L, mv_key_down);
}
static int
key_pressed(lua_State *L)
{
    return query_key(L, mv_key_pressed);
}
static int
key_released(lua_State *L)
{
    return query_key(L, mv_key_released);
}

static int
mouse_position(lua_State *L)
{
    check_arity(L, 0, 0, "mouse_position()");
    int x = 0, y = 0;
    if (!engine.headless)
        (void)mv_mouse_position(&x, &y);
    lua_pushinteger(L, x);
    lua_pushinteger(L, y);
    return 2;
}

static int
mouse_game_position(lua_State *L)
{
    check_arity(L, 0, 0, "mouse_game_position()");
    double x, y;
    if (engine.headless || !engine.window || !mv_mouse_game_position(&x, &y)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

static int
query_mouse_button(lua_State *L, int (*query)(MvMouseButton))
{
    check_arity(L, 1, 1, "a mouse button name");
    size_t length;
    const char *name = check_string(L, 1, &length);
    MvMouseButton button;
    if (strlen(name) != length || !mv_mouse_button_from_name(name, &button))
        return luaL_error(L, "unsupported mouse button: %s", name);
    lua_pushboolean(L, !engine.headless && query(button));
    return 1;
}

static int
mouse_button(lua_State *L)
{
    return query_mouse_button(L, mv_mouse_down);
}

static int
mouse_pressed(lua_State *L)
{
    return query_mouse_button(L, mv_mouse_pressed);
}

static int
mouse_released(lua_State *L)
{
    return query_mouse_button(L, mv_mouse_released);
}

static int
pad_slot(lua_State *L)
{
    lua_Integer slot = check_integer(L, 1);
    if (slot < 0 || slot > 3)
        luaL_error(L, "controller slot must be in 0..3");
    return (int)slot;
}

static int
pad_connected(lua_State *L)
{
    check_arity(L, 1, 1, "pad_connected(slot)");
    int slot = pad_slot(L);
    lua_pushboolean(L, !engine.headless && mv_pad_connected(slot));
    return 1;
}

static int
query_pad_button(lua_State *L, int (*query)(int, MvPadButton))
{
    check_arity(L, 2, 2, "a controller slot and button");
    int slot = pad_slot(L);
    size_t length;
    const char *name = check_string(L, 2, &length);
    MvPadButton button;
    if (strlen(name) != length || !mv_pad_button_from_name(name, &button))
        return luaL_error(L, "unsupported controller button");
    lua_pushboolean(L, !engine.headless && query(slot, button));
    return 1;
}

static int
pad_button(lua_State *L)
{
    return query_pad_button(L, mv_pad_button_down);
}

static int
pad_pressed(lua_State *L)
{
    return query_pad_button(L, mv_pad_button_pressed);
}

static int
pad_released(lua_State *L)
{
    return query_pad_button(L, mv_pad_button_released);
}

static int
pad_axis(lua_State *L)
{
    check_arity(L, 2, 2, "pad_axis(slot, axis)");
    int slot = pad_slot(L);
    size_t length;
    const char *name = check_string(L, 2, &length);
    MvPadAxis axis;
    if (strlen(name) != length || !mv_pad_axis_from_name(name, &axis))
        return luaL_error(L, "unsupported controller axis");
    lua_pushnumber(L, engine.headless ? 0 : mv_pad_axis(slot, axis));
    return 1;
}

static int
text_input_set_keyboard(lua_State *L)
{
    check_arity(L, 1, 1, "text_input_set_keyboard(visible)");
    luaL_checktype(L, 1, LUA_TBOOLEAN);
    lua_pushboolean(L, !engine.headless && mv_text_input_set_keyboard(lua_toboolean(L, 1)));
    return 1;
}

static int
text_input_next(lua_State *L)
{
    check_arity(L, 0, 0, "text_input_next()");
    uint32_t codepoint;
    if (engine.headless || !mv_text_input_next(&codepoint)) {
        lua_pushnil(L);
        return 1;
    }
    char bytes[4];
    size_t length = mv_utf8_encode(codepoint, bytes);
    if (!length)
        return luaL_error(L, "invalid text input character");
    lua_pushlstring(L, bytes, length);
    return 1;
}

typedef MvResult (*AdoptResource)(MvContext *, const MvProcessRef *, void *, MvResource **);

static MvResult
adopt_image(MvContext *ctx, const MvProcessRef *owner, void *data, MvResource **out)
{
    return mv_resource_adopt_image(ctx, owner, data, out);
}
static MvResult
adopt_font(MvContext *ctx, const MvProcessRef *owner, void *data, MvResource **out)
{
    return mv_resource_adopt_font(ctx, owner, data, out);
}
static MvResult
adopt_sound(MvContext *ctx, const MvProcessRef *owner, void *data, MvResource **out)
{
    return mv_resource_adopt_sound(ctx, owner, data, out);
}
static MvResult
adopt_music(MvContext *ctx, const MvProcessRef *owner, void *data, MvResource **out)
{
    return mv_resource_adopt_music(ctx, owner, data, out);
}

static MvResource *
manage_native_resource(lua_State *L, void *data, MvResourceDestroy destroy, AdoptResource adopt)
{
    MvResource *resource = NULL;
    MvProcessRef owner;
    const MvProcessRef *owner_ref = NULL;
    if (engine.active) {
        if (mv_process_ref_create(engine.context, (MvProcessId)engine.active_id, &owner) != MV_OK) {
            destroy(data);
            luaL_error(L, "could not identify resource owner");
        }
        owner_ref = &owner;
    }
    if (adopt(engine.context, owner_ref, data, &resource) != MV_OK) {
        destroy(data);
        luaL_error(L, "could not manage native resource");
    }
    if (mv_resource_retain(resource) != MV_OK)
        luaL_error(L, "could not retain native resource");
    return resource;
}

static void destroy_managed_sound(void *data) { mv_sound_destroy(data); }
static void destroy_managed_music(void *data) { mv_music_destroy(data); }
static void destroy_managed_font(void *data) { mv_font_destroy(data); }

enum { LUA_VOICE_LIMIT = 32 };

static void
finish_voice(lua_State *L, LuaVoice *voice)
{
    if (voice->alias) {
        mv_sound_stop(voice->alias);
        mv_sound_destroy(voice->alias);
        voice->alias = NULL;
    }
    if (voice->slot) {
        lua_getfield(L, LUA_REGISTRYINDEX, "malvado.playing_voices");
        lua_pushnil(L);
        lua_rawseti(L, -2, voice->slot);
        lua_pop(L, 1);
        voice->slot = 0;
    }
}

static int
voice_finished(const LuaVoice *voice)
{
    return !mv_sound_paused(voice->alias) && !mv_sound_playing(voice->alias);
}

/* The preallocated slots root active and paused voices independently of their
 * creating process. A finished handle can remain in Lua without its alias. */
static int
sweep_voices(lua_State *L)
{
    int free_slot = 0;
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.playing_voices");
    for (int slot = 1; slot <= LUA_VOICE_LIMIT; ++slot) {
        lua_rawgeti(L, -1, slot);
        LuaVoice *voice = luaL_testudata(L, -1, "malvado.voice");
        if (voice && voice_finished(voice)) {
            finish_voice(L, voice);
            voice = NULL;
        }
        if (!voice && !free_slot)
            free_slot = slot;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return free_slot;
}

static int
voice_gc(lua_State *L)
{
    LuaVoice *voice = luaL_checkudata(L, 1, "malvado.voice");
    finish_voice(L, voice);
    return 0;
}

/* Keep a playing or paused stream alive until it stops or the runtime closes. */
static void
pin_audio(lua_State *L, int pinned)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.playing_audio");
    lua_pushvalue(L, 1);
    if (pinned) lua_pushboolean(L, 1);
    else lua_pushnil(L);
    lua_rawset(L, -3);
    lua_pop(L, 1);
}

static void
sweep_audio(lua_State *L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.playing_audio");
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        LuaMusic *music = luaL_testudata(L, -2, "malvado.music");
        if (!music || (!mv_music_paused(music->music) && !mv_music_playing(music->music))) {
            lua_pushvalue(L, -2);
            lua_pushnil(L);
            lua_rawset(L, -5);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

/* Service wall-clock audio even when no simulation tick is due or the debug
 * host pauses process execution. Playback roots are language-owned references. */
static void
maintain_audio(lua_State *L)
{
    if (!engine.audio) return;
    (void)mv_audio_update();
    sweep_voices(L);
    sweep_audio(L);
}

static const char *
check_asset_path(lua_State *L, int index)
{
    size_t length;
    const char *path = check_string(L, index, &length);
    if (!length || strlen(path) != length)
        luaL_argerror(L, index, "invalid asset path");
    return path;
}

/* Lua owns the temporary buffer even when a loader raises an error. */
static const char *
resolve_asset_path(lua_State *L, const char *path)
{
    size_t size;
    if (mv_resolve_asset_path(engine.context, path, NULL, 0, &size) != MV_OK)
        luaL_error(L, "invalid asset path: %s", path);
    char *resolved = lua_newuserdatauv(L, size, 0);
    if (mv_resolve_asset_path(engine.context, path, resolved, size, NULL) != MV_OK)
        luaL_error(L, "could not resolve asset path: %s", path);
    return resolved;
}

static int
set_assets_dir(lua_State *L)
{
    check_arity(L, 0, 1, "set_assets_dir(path?)");
    const char *path = NULL;
    if (!lua_isnoneornil(L, 1)) {
        luaL_checktype(L, 1, LUA_TSTRING);
        path = check_asset_path(L, 1);
    }
    MvResult result = mv_set_assets_dir(engine.context, path);
    if (result == MV_OUT_OF_MEMORY)
        return luaL_error(L, "out of memory setting assets directory");
    if (result != MV_OK)
        return luaL_error(L, "invalid assets directory: %s", path);
    return 0;
}

static int
get_assets_dir(lua_State *L)
{
    check_arity(L, 0, 0, "get_assets_dir()");
    lua_pushstring(L, mv_get_assets_dir(engine.context));
    return 1;
}

static int
asset_read(lua_State *L)
{
    return malvado_asset_read(L, engine.context);
}

static MvStorage *
check_storage(lua_State *L)
{
    MvStorage *storage = mv_context_storage(engine.context);
    if (!storage) luaL_error(L, "persistent storage is unavailable (configure a portable app_id at startup)");
    engine.storage_used = 1;
    return storage;
}

typedef struct { void *value; size_t count; int list; } LuaStorageGuard;

static int
storage_guard_gc(lua_State *L)
{
    LuaStorageGuard *guard = luaL_checkudata(L, 1, "malvado.storage_guard");
    if (guard->value) {
        if (guard->list) mv_storage_list_free(guard->value, guard->count);
        else mv_storage_free(guard->value);
        guard->value = NULL;
    }
    return 0;
}

static LuaStorageGuard *
new_storage_guard(lua_State *L, int list)
{
    if (luaL_newmetatable(L, "malvado.storage_guard")) {
        lua_pushcfunction(L, storage_guard_gc);
        lua_setfield(L, -2, "__gc");
    }
    lua_pop(L, 1);
    LuaStorageGuard *guard = lua_newuserdatauv(L, sizeof(*guard), 0);
    *guard = (LuaStorageGuard){NULL, 0, list};
    luaL_setmetatable(L, "malvado.storage_guard");
    return guard;
}

static const char *
check_storage_path(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TSTRING);
    size_t length;
    const char *path = lua_tolstring(L, index, &length);
    if (memchr(path, '\0', length)) luaL_argerror(L, index, "storage path contains a zero byte");
    return path;
}

static int
storage_dir(lua_State *L)
{
    check_arity(L, 0, 0, "storage_dir()");
    LuaStorageGuard *guard = new_storage_guard(L, 0);
    char *directory = NULL;
    MvStorageStatus status = mv_storage_dir(check_storage(L), &directory);
    if (status != MV_STORAGE_OK) { lua_pop(L, 1); return luaL_error(L, "storage_dir: %s", mv_storage_status_message(status)); }
    guard->value = directory;
    lua_pushstring(L, directory);
    mv_storage_free(directory);
    guard->value = NULL;
    lua_remove(L, -2);
    return 1;
}

static int
storage_read(lua_State *L)
{
    check_arity(L, 1, 2, "storage_read(path, format?)");
    const char *path = check_storage_path(L, 1);
    size_t format_length = 0;
    const char *format = NULL;
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TSTRING);
        format = lua_tolstring(L, 2, &format_length);
        if (memchr(format, '\0', format_length) || format_length != 4 || memcmp(format, "json", 4))
            return luaL_error(L, "storage_read format must be exactly 'json'");
    }
    LuaStorageGuard *guard = new_storage_guard(L, 0);
    uint8_t *bytes = NULL; size_t length = 0;
    MvStorage *storage = check_storage(L);
    MvStorageStatus status = format
        ? malvado_storage_read_bounded(storage, path, MALVADO_JSON_MAX_BYTES, &bytes, &length)
        : mv_storage_read(storage, path, &bytes, &length);
    guard->value = bytes;
    if (status == MV_STORAGE_MISSING) { lua_pop(L, 1); lua_pushnil(L); return 1; }
    if (status != MV_STORAGE_OK) {
        lua_pop(L, 1);
        if (format && status == MV_STORAGE_LIMIT)
            return luaL_error(L, "storage_read '%s': %s (JSON input limit: 4 MiB)",
                              path, mv_storage_status_message(status));
        return luaL_error(L, "storage_read '%s': %s", path, mv_storage_status_message(status));
    }
    if (format) {
        int decode_status = malvado_json_decode_buffer(L, (char *)bytes, length);
        mv_storage_free(bytes);
        guard->value = NULL;
        lua_remove(L, -2);
        if (decode_status == LUA_ERRMEM) return lua_error(L);
        if (decode_status != LUA_OK) return luaL_error(L, "storage_read '%s': %s", path, lua_tostring(L, -1));
        return 1;
    }
    lua_pushlstring(L, (const char *)bytes, length);
    mv_storage_free(bytes);
    guard->value = NULL;
    lua_remove(L, -2);
    return 1;
}

static int
storage_write(lua_State *L)
{
    check_arity(L, 2, 3, "storage_write(path, value, format?)");
    const char *path = check_storage_path(L, 1);
    size_t format_length = 0;
    const char *format = NULL;
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TSTRING);
        format = lua_tolstring(L, 3, &format_length);
        if (memchr(format, '\0', format_length) || format_length != 4 || memcmp(format, "json", 4))
            return luaL_error(L, "storage_write format must be exactly 'json'");
    }
    size_t length;
    const char *bytes;
    if (format) {
        lua_pushcfunction(L, malvado_json_encode);
        lua_pushvalue(L, 2);
        int encode_status = lua_pcall(L, 1, 1, 0);
        if (encode_status == LUA_ERRMEM) return lua_error(L);
        if (encode_status != LUA_OK)
            return luaL_error(L, "storage_write '%s': %s", path, lua_tostring(L, -1));
        bytes = lua_tolstring(L, -1, &length);
    } else {
        luaL_checktype(L, 2, LUA_TSTRING);
        bytes = lua_tolstring(L, 2, &length);
    }
    MvStorageStatus status = mv_storage_write(check_storage(L), path, bytes, length);
    if (status != MV_STORAGE_OK)
        return luaL_error(L, "storage_write '%s': %s", path, mv_storage_status_message(status));
    lua_pushboolean(L, 1);
    return 1;
}

static int
storage_exists(lua_State *L)
{
    check_arity(L, 1, 1, "storage_exists(path)");
    int exists = 0;
    MvStorageStatus status = mv_storage_exists(check_storage(L), check_storage_path(L, 1), &exists);
    if (status == MV_STORAGE_MISSING) exists = 0;
    else if (status != MV_STORAGE_OK) return luaL_error(L, "storage_exists: %s", mv_storage_status_message(status));
    lua_pushboolean(L, exists);
    return 1;
}

static int
storage_delete(lua_State *L)
{
    check_arity(L, 1, 1, "storage_delete(path)");
    MvStorageStatus status = mv_storage_delete(check_storage(L), check_storage_path(L, 1));
    if (status != MV_STORAGE_OK && status != MV_STORAGE_MISSING)
        return luaL_error(L, "storage_delete: %s", mv_storage_status_message(status));
    lua_pushboolean(L, status == MV_STORAGE_OK);
    return 1;
}

static int
storage_mkdir(lua_State *L)
{
    check_arity(L, 1, 1, "storage_mkdir(path)");
    MvStorageStatus status = mv_storage_mkdir(check_storage(L), check_storage_path(L, 1));
    if (status != MV_STORAGE_OK) return luaL_error(L, "storage_mkdir: %s", mv_storage_status_message(status));
    lua_pushboolean(L, 1);
    return 1;
}

static int
storage_list(lua_State *L)
{
    check_arity(L, 0, 1, "storage_list(path?)");
    const char *path = lua_isnoneornil(L, 1) ? NULL : check_storage_path(L, 1);
    LuaStorageGuard *guard = new_storage_guard(L, 1);
    MvStorageEntry *entries = NULL; size_t count = 0;
    MvStorageStatus status = mv_storage_list(check_storage(L), path, &entries, &count);
    guard->value = entries; guard->count = count;
    if (status == MV_STORAGE_MISSING) { lua_pop(L, 1); lua_pushnil(L); return 1; }
    if (status != MV_STORAGE_OK) { lua_pop(L, 1); return luaL_error(L, "storage_list: %s", mv_storage_status_message(status)); }
    lua_createtable(L, (int)count, 0);
    for (size_t i = 0; i < count; ++i) {
        lua_createtable(L, 0, 2);
        lua_pushstring(L, entries[i].name); lua_setfield(L, -2, "name");
        lua_pushstring(L, entries[i].kind == MV_STORAGE_KIND_DIRECTORY ? "directory" : "file"); lua_setfield(L, -2, "kind");
        lua_rawseti(L, -2, (lua_Integer)i + 1);
    }
    mv_storage_list_free(entries, count);
    guard->value = NULL;
    lua_remove(L, -2);
    return 1;
}

static int
sound_gc(lua_State *L)
{
    LuaSound *sound = luaL_checkudata(L, 1, "malvado.sound");
    if (sound->resource) mv_resource_release(sound->resource);
    else mv_sound_destroy(sound->sound);
    sound->resource = NULL;
    sound->sound = NULL;
    return 0;
}

static int
load_sound(lua_State *L)
{
    check_arity(L, 1, 1, "load_sound(path)");
    const char *path = check_asset_path(L, 1);
    if (engine.headless)
        return luaL_error(L, "sound is not available in headless mode");
    if (!engine.audio) {
        if (!mv_audio_open())
            return luaL_error(L, "could not open audio device");
        engine.audio = 1;
    }
    const char *resolved = resolve_asset_path(L, path);
    LuaSound *sound = lua_newuserdatauv(L, sizeof(*sound), 0);
    *sound = (LuaSound){0};
    luaL_setmetatable(L, "malvado.sound");
    sound->sound = mv_sound_load(resolved);
    if (!sound->sound)
        return luaL_error(L, "could not load WAV sound: %s (resolved to %s)", path, resolved);
    MvSound *native = sound->sound;
    sound->sound = NULL;
    sound->resource = manage_native_resource(L, native, destroy_managed_sound, adopt_sound);
    sound->sound = native;
    return 1;
}

static lua_Number
check_volume(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TNUMBER);
    lua_Number volume = lua_tonumber(L, index);
    if (!isfinite(volume) || volume < 0 || volume > 1)
        luaL_error(L, "volume must be in 0..1");
    return volume;
}

static int
play_sound(lua_State *L)
{
    check_arity(L, 1, 2, "play_sound(sound, options?)");
    LuaSound *sound = luaL_checkudata(L, 1, "malvado.sound");
    lua_Number volume = 1;
    if (!lua_isnoneornil(L, 2)) {
        static const char *const keys[] = {"volume"};
        validate_table_keys(L, 2, keys, sizeof(keys) / sizeof(keys[0]));
        raw_option(L, 2, "volume");
        if (!lua_isnil(L, -1))
            volume = check_volume(L, -1);
        lua_pop(L, 1);
    }
    if (!engine.audio || !sound->sound)
        return luaL_error(L, "sound is not available");

    int slot = sweep_voices(L);
    if (!slot) {
        lua_pushnil(L);
        return 1;
    }
    LuaVoice *voice = lua_newuserdatauv(L, sizeof(*voice), 0);
    *voice = (LuaVoice){0};
    luaL_setmetatable(L, "malvado.voice");
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.playing_voices");
    /* A Lua finalizer can start playback while the userdata is allocated. */
    int occupied = lua_rawgeti(L, -1, slot) != LUA_TNIL;
    lua_pop(L, 1);
    if (occupied) slot = sweep_voices(L);
    if (!slot) {
        lua_pushnil(L);
        return 1;
    }

    lua_pushvalue(L, -2);
    lua_rawseti(L, -2, slot);
    lua_pop(L, 1);
    voice->slot = slot;

    voice->alias = mv_sound_clone(sound->sound);
    if (!voice->alias) {
        finish_voice(L, voice);
        return luaL_error(L, "could not create voice for sound");
    }
    if (!mv_sound_set_volume(voice->alias, (float)volume) || !mv_sound_play(voice->alias)) {
        finish_voice(L, voice);
        return luaL_error(L, "could not play sound voice");
    }
    return 1;
}

static int
stop_sound(lua_State *L)
{
    check_arity(L, 1, 1, "stop_sound(voice)");
    LuaVoice *voice = luaL_checkudata(L, 1, "malvado.voice");
    finish_voice(L, voice);
    return 0;
}

static LuaVoice *
check_live_voice(lua_State *L)
{
    LuaVoice *voice = luaL_checkudata(L, 1, "malvado.voice");
    if (voice_finished(voice)) {
        finish_voice(L, voice);
        luaL_error(L, "sound voice has finished");
    }
    return voice;
}

static int
pause_sound(lua_State *L)
{
    check_arity(L, 1, 1, "pause_sound(voice)");
    LuaVoice *voice = check_live_voice(L);
    if (!mv_sound_pause(voice->alias))
        return luaL_error(L, "sound voice is not available");
    return 0;
}

static int
resume_sound(lua_State *L)
{
    check_arity(L, 1, 1, "resume_sound(voice)");
    LuaVoice *voice = check_live_voice(L);
    if (!mv_sound_resume(voice->alias))
        return luaL_error(L, "sound voice is not available");
    return 0;
}

static int
sound_playing(lua_State *L)
{
    check_arity(L, 1, 1, "sound_playing(voice)");
    LuaVoice *voice = luaL_checkudata(L, 1, "malvado.voice");
    int playing = mv_sound_playing(voice->alias);
    if (!playing && !mv_sound_paused(voice->alias))
        finish_voice(L, voice);
    lua_pushboolean(L, playing);
    return 1;
}

static int
sound_volume(lua_State *L)
{
    check_arity(L, 2, 2, "sound_volume(voice, volume)");
    lua_Number volume = check_volume(L, 2);
    LuaVoice *voice = check_live_voice(L);
    if (!mv_sound_set_volume(voice->alias, (float)volume))
        return luaL_error(L, "sound voice is not available");
    return 0;
}

static int
music_gc(lua_State *L)
{
    LuaMusic *music = luaL_checkudata(L, 1, "malvado.music");
    if (music->resource) mv_resource_release(music->resource);
    else mv_music_destroy(music->music);
    music->resource = NULL;
    music->music = NULL;
    return 0;
}

static int
load_music(lua_State *L)
{
    check_arity(L, 1, 2, "load_music(path, options?)");
    const char *path = check_asset_path(L, 1);
    int loop = 0;
    if (!lua_isnoneornil(L, 2)) {
        static const char *const keys[] = {"loop"};
        validate_table_keys(L, 2, keys, sizeof(keys) / sizeof(keys[0]));
        raw_option(L, 2, "loop");
        if (!lua_isnil(L, -1) && !lua_isboolean(L, -1))
            return luaL_error(L, "loop must be a boolean");
        loop = lua_toboolean(L, -1);
        lua_pop(L, 1);
    }
    if (engine.headless)
        return luaL_error(L, "music is not available in headless mode");
    if (!engine.audio) {
        if (!mv_audio_open())
            return luaL_error(L, "could not open audio device");
        engine.audio = 1;
    }
    const char *resolved = resolve_asset_path(L, path);
    LuaMusic *music = lua_newuserdatauv(L, sizeof(*music), 0);
    *music = (LuaMusic){0};
    luaL_setmetatable(L, "malvado.music");
    music->music = mv_music_load(resolved, loop);
    if (!music->music)
        return luaL_error(L, "could not load music: %s (resolved to %s)", path, resolved);
    MvMusic *native = music->music;
    music->music = NULL;
    music->resource = manage_native_resource(L, native, destroy_managed_music, adopt_music);
    music->music = native;
    return 1;
}

static int
music_action(lua_State *L)
{
    check_arity(L, 1, 1, "a music handle");
    LuaMusic *music = luaL_checkudata(L, 1, "malvado.music");
    int action = (int)lua_tointeger(L, lua_upvalueindex(1));
    int ok = 0;
    switch (action) {
    case 0: ok = mv_music_play(music->music); break;
    case 1: ok = mv_music_update(music->music); break;
    case 2: ok = mv_music_stop(music->music); break;
    case 3: ok = mv_music_pause(music->music); break;
    case 4: ok = mv_music_resume(music->music); break;
    }
    if (!ok)
        return luaL_error(L, "music is not available");
    if (action == 0) {
        pin_audio(L, 1);
    } else if (action == 2) {
        pin_audio(L, 0);
    }
    return 0;
}

static int
music_playing(lua_State *L)
{
    check_arity(L, 1, 1, "music_playing(music)");
    LuaMusic *music = luaL_checkudata(L, 1, "malvado.music");
    lua_pushboolean(L, mv_music_playing(music->music));
    return 1;
}

static int
music_volume(lua_State *L)
{
    check_arity(L, 2, 2, "music_volume(music, volume)");
    LuaMusic *music = luaL_checkudata(L, 1, "malvado.music");
    lua_Number volume = check_volume(L, 2);
    if (!mv_music_set_volume(music->music, (float)volume))
        return luaL_error(L, "music is not available");
    return 0;
}

static void
destroy_managed_image(void *data)
{
    mv_image_destroy(data);
}

static void
manage_image(lua_State *L, LuaImage *image)
{
    MvImage *native = image->image;
    image->image = NULL;
    image->resource = manage_native_resource(L, native, destroy_managed_image, adopt_image);
    image->image = native;
}

static int
image_gc(lua_State *L)
{
    LuaImage *image = luaL_checkudata(L, 1, "malvado.image");
    if (image->reload_metadata) malvado_image_reload_complex(image->image, 0);
    image->reload_metadata = 0;
    if (image->resource) mv_resource_release(image->resource);
    else mv_image_destroy(image->image);
    image->resource = NULL;
    image->image = NULL;
    return 0;
}

static int
load_resolved_image(lua_State *L, const char *path, const char *resolved)
{
    if (!engine.window)
        return luaL_error(L, "load_image requires an open window");
    LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
    *image = (LuaImage){0};
    luaL_setmetatable(L, "malvado.image");
    image->image = mv_image_load(resolved);
    if (!image->image)
        return luaL_error(L, "could not load PNG image: %s (resolved to %s)", path, resolved);
    manage_image(L, image);
    return 1;
}

/* Push a handle before native creation, so Lua can always release the image. */
static LuaImage *
new_image_handle(lua_State *L)
{
    LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
    *image = (LuaImage){0};
    luaL_setmetatable(L, "malvado.image");
    return image;
}

static int
decode_mutable_image(lua_State *L, const char *path, const char *resolved,
                     const char *bytes, size_t length)
{
    LuaImage *image = new_image_handle(L);
    MvResult result = mv_image_mutable_from_png((const uint8_t *)bytes, length, &image->image);
    if (result != MV_OK)
        return luaL_error(L, "could not load PNG image: %s (resolved to %s)", path, resolved);
    if (!malvado_image_reload_source(image->image, resolved))
        return luaL_error(L, "could not register PNG source: %s (resolved to %s)", path, resolved);
    manage_image(L, image);
    return 1;
}

static int
boolean_option(lua_State *L, int options, const char *name, int *value)
{
    raw_option(L, options, name);
    int present = !lua_isnil(L, -1);
    if (present && !lua_isboolean(L, -1)) luaL_error(L, "%s must be a boolean", name);
    if (present) *value = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return present;
}

static int
load_image(lua_State *L)
{
    static const char *const keys[] = {"mutable"};
    check_arity(L, 1, 2, "load_image(path, options?)");
    const char *path = check_asset_path(L, 1);
    int editable = 0;
    if (!lua_isnoneornil(L, 2)) {
        validate_table_keys(L, 2, keys, sizeof(keys) / sizeof(keys[0]));
        (void)boolean_option(L, 2, "mutable", &editable);
    }
    const char *resolved = resolve_asset_path(L, path);
    if (!editable) return load_resolved_image(L, path, resolved);
    if (!engine.window) return luaL_error(L, "load_image requires an open window");
    size_t length = 0;
    const char *bytes = read_asset_file(L, path, resolved, &length);
    return decode_mutable_image(L, path, resolved, bytes, length);
}

static int
load_indexed_image(lua_State *L)
{
    check_arity(L, 2, 2, "load_indexed_image(path, source)");
    const char *path = check_asset_path(L, 1);
    LuaPalette *source = check_palette(L, 2);
    if (!engine.window) return luaL_error(L, "load_indexed_image requires an open window");
    const char *resolved = resolve_asset_path(L, path);
    size_t length = 0;
    const char *bytes = read_asset_file(L, path, resolved, &length);
    /* Keep a finalizable handle on the stack before native loading can allocate. */
    LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
    *image = (LuaImage){0};
    luaL_setmetatable(L, "malvado.image");
    char diagnostic[256] = {0};
    MvResult result = mv_image_from_indexed_png((const uint8_t *)bytes, length,
        source->value, &image->image, diagnostic, sizeof(diagnostic));
    if (result != MV_OK)
        return luaL_error(L, "cannot load indexed PNG %s (resolved to %s): %s (%d)",
            path, resolved, diagnostic[0] ? diagnostic : "invalid indexed PNG", result);
    if (!malvado_image_reload_source(image->image, resolved))
        return luaL_error(L, "could not register PNG source: %s (resolved to %s)", path, resolved);
    manage_image(L, image);
    return 1;
}

static int
image_size(lua_State *L)
{
    check_arity(L, 1, 1, "image_size(image)");
    LuaImage *image = luaL_checkudata(L, 1, "malvado.image");
    lua_pushinteger(L, mv_image_width(image->image));
    lua_pushinteger(L, mv_image_height(image->image));
    return 2;
}

static LuaImage *
check_image(lua_State *L, int index)
{
    LuaImage *image = luaL_checkudata(L, index, "malvado.image");
    if (!image->image) luaL_error(L, "image is closed");
    return image;
}

static MvImage *
check_mutable_image(lua_State *L, int index)
{
    MvImage *image = check_image(L, index)->image;
    if (!mv_image_is_mutable(image))
        luaL_error(L, "image is not mutable; use image_clone(image) or load_image(path, {mutable = true})");
    return image;
}

static MvColor
image_color(lua_State *L, int index)
{
    return lua_isnoneornil(L, index) ? (MvColor){0, 0, 0, 0} : check_color(L, index);
}

static MvImageRegion
region_table(lua_State *L, int index)
{
    static const char *const keys[] = {"x", "y", "width", "height"};
    validate_table_keys(L, index, keys, sizeof(keys) / sizeof(keys[0]));
    return (MvImageRegion){
        drawing_integer(L, index, "x"), drawing_integer(L, index, "y"),
        drawing_integer(L, index, "width"), drawing_integer(L, index, "height")
    };
}

/* Read a region table. Nil selects the whole image. */
static MvImageRegion
image_region(lua_State *L, int index, const MvImage *image)
{
    if (lua_isnoneornil(L, index))
        return (MvImageRegion){0, 0, mv_image_width(image), mv_image_height(image)};
    MvImageRegion region = region_table(L, index);
    if (!mv_image_region_valid(image, region, (MvImageTransform){.scale = 1}))
        luaL_error(L, "region must not be empty and must be inside the image");
    return region;
}

static int
image_coordinate(lua_State *L, int index, int size, const char *name)
{
    lua_Integer value = color_integer(L, index, name);
    if (value < 0 || value >= size)
        luaL_error(L, "%s must be in 0..%d", name, size - 1);
    return (int)value;
}

static void
check_image_result(lua_State *L, const char *name, MvResult result)
{
    if (result == MV_OK) return;
    const char *reason = result == MV_BUSY ? "a frame is being drawn" :
        result == MV_OUT_OF_MEMORY ? "out of memory" :
        result == MV_IO_ERROR ? "the graphics device cannot hold the image, or the backend or PNG encoder failed" : "invalid image operation";
    luaL_error(L, "%s: %s", name, reason);
}

static void
check_new_image_size(lua_State *L, lua_Integer width, lua_Integer height)
{
    if (width < 1 || width > 8192 || height < 1 || height > 8192)
        luaL_error(L, "image dimensions must be in 1..8192");
}

static int
image_create(lua_State *L)
{
    check_arity(L, 2, 3, "image_create(width, height, color?)");
    lua_Integer width = color_integer(L, 1, "image width");
    lua_Integer height = color_integer(L, 2, "image height");
    check_new_image_size(L, width, height);
    MvColor color = image_color(L, 3);
    if (!engine.window) return luaL_error(L, "image_create requires an open window");
    LuaImage *image = new_image_handle(L);
    check_image_result(L, "image_create", mv_image_create((int)width, (int)height, color, &image->image));
    manage_image(L, image);
    return 1;
}

static int
image_clone(lua_State *L)
{
    check_arity(L, 1, 1, "image_clone(image)");
    MvImage *source = check_image(L, 1)->image;
    check_new_image_size(L, mv_image_width(source), mv_image_height(source));
    LuaImage *image = new_image_handle(L);
    check_image_result(L, "image_clone", mv_image_clone(source, &image->image));
    manage_image(L, image);
    return 1;
}

static int
image_crop(lua_State *L)
{
    check_arity(L, 2, 2, "image_crop(image, region)");
    MvImage *source = check_image(L, 1)->image;
    luaL_checktype(L, 2, LUA_TTABLE);
    MvImageRegion region = image_region(L, 2, source);
    check_new_image_size(L, region.width, region.height);
    LuaImage *image = new_image_handle(L);
    check_image_result(L, "image_crop", mv_image_crop(source, region, &image->image));
    manage_image(L, image);
    return 1;
}

static int
image_is_mutable(lua_State *L)
{
    check_arity(L, 1, 1, "image_is_mutable(image)");
    lua_pushboolean(L, mv_image_is_mutable(check_image(L, 1)->image));
    return 1;
}

static int
image_get_pixel(lua_State *L)
{
    check_arity(L, 3, 3, "image_get_pixel(image, x, y)");
    MvImage *image = check_mutable_image(L, 1);
    int x = image_coordinate(L, 2, mv_image_width(image), "x");
    int y = image_coordinate(L, 3, mv_image_height(image), "y");
    MvColor color;
    check_image_result(L, "image_get_pixel", mv_image_get_pixel(image, x, y, &color));
    push_color(L, color);
    return 1;
}

static int
image_set_pixel(lua_State *L)
{
    check_arity(L, 4, 4, "image_set_pixel(image, x, y, color)");
    MvImage *image = check_mutable_image(L, 1);
    int x = image_coordinate(L, 2, mv_image_width(image), "x");
    int y = image_coordinate(L, 3, mv_image_height(image), "y");
    check_image_result(L, "image_set_pixel", mv_image_set_pixel(image, x, y, check_color(L, 4)));
    return 0;
}

static int
image_clear(lua_State *L)
{
    check_arity(L, 1, 2, "image_clear(image, color?)");
    MvImage *image = check_mutable_image(L, 1);
    check_image_result(L, "image_clear", mv_image_clear(image, image_color(L, 2)));
    return 0;
}

static int
image_fill(lua_State *L)
{
    check_arity(L, 3, 3, "image_fill(image, color, region)");
    MvImage *image = check_mutable_image(L, 1);
    MvColor color = check_color(L, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    check_image_result(L, "image_fill", mv_image_fill(image, image_region(L, 3, image), color));
    return 0;
}

static int
image_get_pixels(lua_State *L)
{
    check_arity(L, 1, 2, "image_get_pixels(image, region?)");
    MvImage *image = check_mutable_image(L, 1);
    MvImageRegion region = image_region(L, 2, image);
    size_t length = (size_t)region.width * (size_t)region.height * 4;
    luaL_Buffer buffer;
    char *bytes = luaL_buffinitsize(L, &buffer, length);
    check_image_result(L, "image_get_pixels", mv_image_get_pixels(image, region, (uint8_t *)bytes, length));
    luaL_pushresultsize(&buffer, length);
    return 1;
}

static int
image_set_pixels(lua_State *L)
{
    check_arity(L, 2, 3, "image_set_pixels(image, pixels, region?)");
    MvImage *image = check_mutable_image(L, 1);
    size_t length;
    const char *pixels = check_string(L, 2, &length);
    MvImageRegion region = image_region(L, 3, image);
    size_t expected = (size_t)region.width * (size_t)region.height * 4;
    if (length != expected)
        return luaL_error(L, "pixels must have exactly %I bytes, got %I",
                          (lua_Integer)expected, (lua_Integer)length);
    check_image_result(L, "image_set_pixels", mv_image_set_pixels(image, region, (const uint8_t *)pixels, length));
    return 0;
}

static int
image_blit(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "source", "blend"};
    check_arity(L, 2, 3, "image_blit(destination, source, options?)");
    MvImage *destination = check_mutable_image(L, 1);
    MvImage *source = check_image(L, 2)->image;
    MvImageBlit blit = {0};
    if (!lua_isnoneornil(L, 3)) {
        validate_table_keys(L, 3, keys, sizeof(keys) / sizeof(keys[0]));
        raw_option(L, 3, "x");
        if (!lua_isnil(L, -1)) blit.x = drawing_integer(L, 3, "x");
        raw_option(L, 3, "y");
        if (!lua_isnil(L, -1)) blit.y = drawing_integer(L, 3, "y");
        raw_option(L, 3, "source");
        blit.source = image_region(L, lua_gettop(L), source);
        raw_option(L, 3, "blend");
        if (!lua_isnil(L, -1)) {
            size_t length;
            const char *blend = check_string(L, -1, &length);
            if (length == 7 && !memcmp(blend, "replace", 7)) blit.mode = MV_IMAGE_BLIT_REPLACE;
            else if (length != 5 || memcmp(blend, "alpha", 5))
                return luaL_error(L, "blend must be 'alpha' or 'replace'");
        }
    }
    check_image_result(L, "image_blit", mv_image_blit(destination, source, &blit));
    return 0;
}

static int
image_bytes_gc(lua_State *L)
{
    uint8_t **bytes = luaL_checkudata(L, 1, "malvado.image_bytes");
    mv_image_bytes_free(*bytes);
    *bytes = NULL;
    return 0;
}

static int
image_encode(lua_State *L)
{
    check_arity(L, 2, 2, "image_encode(image, format)");
    MvImage *image = check_image(L, 1)->image;
    size_t length;
    const char *format = check_string(L, 2, &length);
    if (length != 3 || memcmp(format, "png", 3))
        return luaL_error(L, "image_encode format must be 'png'");
    if (luaL_newmetatable(L, "malvado.image_bytes")) {
        lua_pushcfunction(L, image_bytes_gc);
        lua_setfield(L, -2, "__gc");
    }
    /* Lua frees the native bytes if the string allocation fails. */
    uint8_t **bytes = lua_newuserdatauv(L, sizeof(*bytes), 0);
    *bytes = NULL;
    luaL_setmetatable(L, "malvado.image_bytes");
    check_image_result(L, "image_encode", mv_image_encode(image, MV_IMAGE_FORMAT_PNG, bytes, &length));
    lua_pushlstring(L, (const char *)*bytes, length);
    mv_image_bytes_free(*bytes);
    *bytes = NULL;
    return 1;
}

static int
image_save(lua_State *L)
{
    check_arity(L, 2, 2, "image_save(image, path)");
    MvImage *image = check_image(L, 1)->image;
    size_t length;
    const char *path = check_string(L, 2, &length);
    if (memchr(path, '\0', length)) luaL_argerror(L, 2, "image path contains a zero byte");
    const char *reason = NULL;
    if (mv_image_save(image, path, &reason) != MV_OK)
        return luaL_error(L, "image_save '%s': %s", path, reason);
    lua_pushboolean(L, 1);
    return 1;
}

/* Keep the Lua resource alive until the process clears its native commands. */
static int
submit_image_command(lua_State *L, int owner, LuaImage *image,
                     MvImageRegion region, MvImageTransform transform, int whole, int dynamic_center)
{
    if (!mv_image_region_valid(image->image, region, transform))
        return luaL_error(L, "invalid image region or transform");
    Process *process = active_drawing_process(L);
    MvProcessRef reference = {engine.runtime_id, (MvProcessId)process->id};
    owner = lua_absindex(L, owner);
    lua_rawgeti(L, LUA_REGISTRYINDEX, process->draw_resources_ref);
    lua_Integer slot = (lua_Integer)lua_rawlen(L, -1) + 1;
    lua_pushvalue(L, owner);
    lua_rawseti(L, -2, slot);
    if (malvado_process_draw_image_reloadable(engine.context, reference, image->image,
            region, transform, whole, dynamic_center) != MV_OK) {
        lua_pushnil(L);
        lua_rawseti(L, -2, slot);
        return luaL_error(L, "cannot append image command");
    }
    lua_pop(L, 1);
    return 0;
}

static lua_Number
image_draw_number(lua_State *L, int options, const char *name, int required, float fallback)
{
    raw_option(L, options, name);
    lua_Number value = fallback;
    if (required || !lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER)
            luaL_error(L, "%s must be a number", name);
        value = lua_tonumber(L, -1);
        if (!isfinite(value) || fabs(value) > FLT_MAX)
            luaL_error(L, "%s must be finite and within the supported range", name);
    }
    lua_pop(L, 1);
    return value;
}

static MvImageTransform
image_draw_transform(lua_State *L)
{
    MvImageTransform transform = {
        .x = image_draw_number(L, 1, "x", 1, 0),
        .y = image_draw_number(L, 1, "y", 1, 0),
        .scale = image_draw_number(L, 1, "scale", 0, 1),
        .rotation = image_draw_number(L, 1, "angle", 0, 0)
    };
    if (transform.scale <= 0)
        luaL_error(L, "scale must be positive and within the supported range");
    return transform;
}

static MvImageRegion
image_draw_source(lua_State *L, LuaImage *image)
{
    MvImageRegion region = {0, 0, mv_image_width(image->image), mv_image_height(image->image)};
    raw_option(L, 1, "source");
    if (!lua_isnil(L, -1)) {
        int source = lua_gettop(L);
        if (!lua_istable(L, source))
            luaL_error(L, "source must be a table");
        region = region_table(L, source);
    }
    lua_pop(L, 1);
    return region;
}

static void
image_draw_pivot(lua_State *L, MvImageRegion region, MvImageTransform *transform)
{
    raw_option(L, 1, "pivot");
    if (lua_istable(L, -1)) {
        static const char *const keys[] = {"x", "y"};
        int pivot = lua_gettop(L);
        validate_table_keys(L, pivot, keys, sizeof(keys) / sizeof(keys[0]));
        transform->pivot_x = image_draw_number(L, pivot, "x", 1, 0);
        transform->pivot_y = image_draw_number(L, pivot, "y", 1, 0);
    } else if (!lua_isnil(L, -1)) {
        size_t length = 0;
        const char *pivot = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : NULL;
        if (pivot && length == 6 && memcmp(pivot, "center", length) == 0) {
            transform->pivot_x = region.width / 2.0f;
            transform->pivot_y = region.height / 2.0f;
        } else if (!pivot || length != 8 || memcmp(pivot, "top-left", length) != 0) {
            luaL_error(L, "pivot must be 'top-left', 'center', or a table with x and y");
        }
    }
    lua_pop(L, 1);
}

static int
draw_image(lua_State *L)
{
    static const char *const keys[] = {"image", "x", "y", "source", "pivot", "scale", "angle"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "image");
    LuaImage *image = luaL_testudata(L, -1, "malvado.image");
    if (!image || !image->image)
        return luaL_error(L, "image must be a live MvImage");
    MvImageTransform transform = image_draw_transform(L);
    MvImageRegion region = image_draw_source(L, image);
    image_draw_pivot(L, region, &transform);
    raw_option(L, 1, "source");
    int whole = lua_isnil(L, -1);
    lua_pop(L, 1);
    raw_option(L, 1, "pivot");
    size_t pivot_length = 0;
    const char *pivot = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &pivot_length) : NULL;
    int dynamic_center = pivot && pivot_length == 6 && !memcmp(pivot, "center", 6);
    lua_pop(L, 1);
    return submit_image_command(L, -1, image, region, transform, whole, dynamic_center);
}

#ifndef _WIN32
static int
directory_entries_gc(lua_State *L)
{
    LuaDirectoryEntries *entries = luaL_checkudata(L, 1, "malvado.directory_entries");
    for (size_t i = 0; i < entries->count; ++i)
        free(entries->names[i]);
    free(entries->names);
    entries->names = NULL;
    entries->count = 0;
    return 0;
}

static int
compare_names(const void *left, const void *right)
{
    return strcmp(*(const char *const *)left, *(const char *const *)right);
}

static int
png_name(const char *name)
{
    size_t length = strlen(name);
    return length > 4 && name[length - 4] == '.' &&
           (name[length - 3] == 'p' || name[length - 3] == 'P') &&
           (name[length - 2] == 'n' || name[length - 2] == 'N') &&
           (name[length - 1] == 'g' || name[length - 1] == 'G');
}

static int
legacy_directory(lua_State *L, const char *path)
{
    LuaDirectoryEntries *entries = lua_newuserdatauv(L, sizeof(*entries), 0);
    *entries = (LuaDirectoryEntries){0};
    luaL_setmetatable(L, "malvado.directory_entries");
    entries->names = calloc(4096, sizeof(*entries->names));
    if (!entries->names)
        return luaL_error(L, "out of memory reading graphics directory");
    DIR *directory = opendir(path);
    if (!directory)
        return luaL_error(L, "could not open graphics directory: %s", path);
    int failure = 0;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(directory);
        if (!entry) {
            failure = errno != 0;
            break;
        }
        if (!png_name(entry->d_name))
            continue;
        if (entries->count == 4096) {
            failure = 1;
            break;
        }
        size_t length = strlen(entry->d_name);
        char *name = malloc(length + 1);
        if (!name) {
            failure = 1;
            break;
        }
        memcpy(name, entry->d_name, length + 1);
        entries->names[entries->count++] = name;
    }
    closedir(directory);
    if (failure || entries->count == 0)
        return luaL_error(L, "could not read PNG files from graphics directory: %s", path);
    qsort(entries->names, entries->count, sizeof(*entries->names), compare_names);
    lua_createtable(L, (int)entries->count, 0);
    int images = lua_absindex(L, -1);
    for (size_t i = 0; i < entries->count; ++i) {
        const char *file = lua_pushfstring(L, "%s/%s", path, entries->names[i]);
        LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
        *image = (LuaImage){0};
        luaL_setmetatable(L, "malvado.image");
        image->image = mv_image_load(file);
        if (!image->image)
            return luaL_error(L, "could not load PNG image: %s", file);
        manage_image(L, image);
        lua_seti(L, images, (lua_Integer)i + 1);
        lua_pop(L, 1);
    }
    LuaLegacySheet *sheet = lua_newuserdatauv(L, sizeof(*sheet), 1);
    *sheet = (LuaLegacySheet){0, 0, (int)entries->count, 1};
    luaL_setmetatable(L, "malvado.legacy_sheet");
    lua_pushvalue(L, images);
    lua_setiuservalue(L, -2, 1);
    return 1;
}
#endif

static int
legacy_fpg(lua_State *L)
{
    size_t path_length;
    const char *path = luaL_checklstring(L, 1, &path_length);
    if (path_length == 0 || strlen(path) != path_length)
        return luaL_error(L, "invalid graphics library path");
    size_t kind_length;
    const char *kind = luaL_optlstring(L, 2, "directory", &kind_length);
    if (kind_length == 9 && memcmp(kind, "directory", 9) == 0) {
        if (!engine.window)
            return luaL_error(L, "fpg requires an open window");
#ifdef _WIN32
        return luaL_error(L, "legacy directory graphics are not supported on Windows");
#else
        return legacy_directory(L, resolve_asset_path(L, path));
#endif
    }
    if (kind_length != 5 || memcmp(kind, "image", 5) != 0)
        return luaL_error(L, "legacy fpg supports only image sheets");
    lua_Integer rows = luaL_checkinteger(L, 3);
    lua_Integer columns = luaL_checkinteger(L, 4);
    if (rows < 1 || rows > INT_MAX || columns < 1 || columns > INT_MAX)
        return luaL_error(L, "invalid sheet dimensions");
    load_resolved_image(L, path, resolve_asset_path(L, path));
    LuaImage *image = luaL_checkudata(L, -1, "malvado.image");
    int width = mv_image_width(image->image);
    int height = mv_image_height(image->image);
    if (columns > width || rows > height || width % columns != 0 || height % rows != 0)
        return luaL_error(L, "sheet dimensions must divide the image");
    LuaLegacySheet *sheet = lua_newuserdatauv(L, sizeof(*sheet), 1);
    *sheet = (LuaLegacySheet){(int)rows, (int)columns, 0, 0};
    luaL_setmetatable(L, "malvado.legacy_sheet");
    lua_pushvalue(L, -2);
    lua_setiuservalue(L, -2, 1);
    return 1;
}

static lua_Number
legacy_number(lua_State *L, int table, const char *name, lua_Number fallback)
{
    lua_getfield(L, table, name);
    lua_Number value = lua_isnil(L, -1) ? fallback : luaL_checknumber(L, -1);
    lua_pop(L, 1);
    if (!isfinite(value))
        luaL_error(L, "legacy graphic fields must be finite");
    return value;
}

static int
legacy_frame(lua_State *L)
{
    if (!engine.active || L != engine.active_thread || !lua_isyieldable(L))
        return luaL_error(L, "frame() must be called inside a process");
    Process *process = find_process(engine.active_id);
    if (!process)
        return luaL_error(L, "frame() must be called inside a live process");
    process->legacy_frame = 1;
    int self_ref = process->self_ref;
    lua_settop(L, 0);
    lua_rawgeti(L, LUA_REGISTRYINDEX, self_ref);
    lua_getiuservalue(L, 1, 1);
    sync_process_collider(L, lua_touserdata(L, 1), 2);
    lua_getfield(L, 2, "fpg");
    int x_source = 0, y_source = 0, region_width, region_height;
    int sheet_image = 0;
    if (!lua_isnil(L, 3)) {
        LuaLegacySheet *sheet = luaL_checkudata(L, 3, "malvado.legacy_sheet");
        lua_getfield(L, 2, "fpgIndex");
        lua_Integer index = lua_isnil(L, -1) ? -1 : luaL_checkinteger(L, -1);
        lua_pop(L, 1);
        if (index < 0) {
            lua_pushinteger(L, 0);
            lua_setfield(L, 2, "width");
            lua_pushinteger(L, 0);
            lua_setfield(L, 2, "height");
            lua_settop(L, 0);
            return lua_yield(L, 0);
        }
        if (sheet->directory) {
            lua_Integer frame = index % sheet->count;
            lua_getiuservalue(L, 3, 1);
            lua_geti(L, -1, frame + 1);
            lua_remove(L, -2);
            LuaImage *image = luaL_checkudata(L, -1, "malvado.image");
            region_width = mv_image_width(image->image);
            region_height = mv_image_height(image->image);
        } else {
            int rows = sheet->rows, columns = sheet->columns;
            lua_getiuservalue(L, 3, 1);
            LuaImage *image = luaL_checkudata(L, -1, "malvado.image");
            region_width = mv_image_width(image->image) / columns;
            region_height = mv_image_height(image->image) / rows;
            lua_Integer frame = index % ((lua_Integer)rows * columns);
            x_source = (int)(frame % columns) * region_width;
            y_source = (int)(frame / columns) * region_height;
            sheet_image = 1;
        }
    } else {
        lua_getfield(L, 2, "graph");
        if (lua_isnil(L, -1)) {
            lua_settop(L, 0);
            return lua_yield(L, 0);
        }
        LuaImage *image = luaL_checkudata(L, -1, "malvado.image");
        region_width = mv_image_width(image->image);
        region_height = mv_image_height(image->image);
    }
    lua_Number x = legacy_number(L, 2, "x", 0);
    lua_Number y = legacy_number(L, 2, "y", 0);
    lua_Number angle = legacy_number(L, 2, "angle", 0);
    lua_Number scale = legacy_number(L, 2, "size", 1);
    if (scale <= 0 || scale > FLT_MAX)
        return luaL_error(L, "legacy graphic size must be positive and finite");
    lua_pushnumber(L, sheet_image ? 0 : region_width * scale);
    lua_setfield(L, 2, "width");
    lua_pushnumber(L, sheet_image ? 0 : region_height * scale);
    lua_setfield(L, 2, "height");
    if (fabs(x) > FLT_MAX || fabs(y) > FLT_MAX || fabs(angle) > FLT_MAX)
        return luaL_error(L, "legacy graphic fields are outside the supported range");
    LuaImage *image = luaL_checkudata(L, -1, "malvado.image");
    MvImageRegion region = {x_source, y_source, region_width, region_height};
    MvImageTransform transform = {
        x, y, sheet_image ? 0 : region_width / 2.0f,
        sheet_image ? 0 : region_height / 2.0f, (float)scale, (float)angle
    };
    submit_image_command(L, -1, image, region, transform, 0, 0);
    lua_settop(L, 0);
    return lua_yield(L, 0);
}

#ifdef MALVADO_BUILD_ASSETS
static int
fpg_gc(lua_State *L)
{
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    mv_fpg_destroy(value->fpg);
    value->fpg = NULL;
    return 0;
}

static int
fpg_parse(lua_State *L)
{
    check_arity(L, 1, 1, "fpg.parse(data)");
    size_t length;
    const char *data = check_string(L, 1, &length);
    LuaFpg *value = lua_newuserdatauv(L, sizeof(*value), 2);
    value->fpg = NULL;
    value->transparent_zero = 1;
    luaL_setmetatable(L, "malvado.fpg");
    const char *error = NULL;
    value->fpg = mv_fpg_parse(data, length, &error);
    if (!value->fpg) return luaL_error(L, "%s", error);
    return 1;
}

static int
fpg_manifest_gc(lua_State *L)
{
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    mv_fpg_manifest_destroy(value->manifest);
    value->manifest = NULL;
    return 0;
}

static int
fpg_manifest_parse(lua_State *L)
{
    check_arity(L, 1, 1, "fpg.parse_manifest(json)");
    size_t length;
    const char *json = check_string(L, 1, &length);
    LuaFpgManifest *value = lua_newuserdatauv(L, sizeof(*value), 3);
    value->manifest = NULL;
    luaL_setmetatable(L, "malvado.fpg_manifest");
    const char *error = NULL;
    value->manifest = mv_fpg_manifest_parse(json, length, &error);
    if (!value->manifest) return luaL_error(L, "%s", error);
    return 1;
}

static int
fpg_manifest_count(lua_State *L)
{
    check_arity(L, 1, 1, "manifest_count(manifest)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_pushinteger(L, (lua_Integer)mv_fpg_manifest_count(value->manifest));
    return 1;
}

static int
fpg_manifest_id_at(lua_State *L)
{
    check_arity(L, 2, 2, "manifest_id_at(manifest, index)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_Integer index = check_integer(L, 2);
    MvFpgManifestSprite sprite;
    if (index < 1 || (uint64_t)(index - 1) > SIZE_MAX ||
        !mv_fpg_manifest_at(value->manifest, (size_t)(index - 1), &sprite))
        lua_pushnil(L);
    else lua_pushinteger(L, sprite.id);
    return 1;
}

static int
fpg_manifest_transparent(lua_State *L)
{
    check_arity(L, 1, 1, "manifest_transparent_zero(manifest)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_pushboolean(L, mv_fpg_manifest_transparent_zero(value->manifest));
    return 1;
}

static int
fpg_manifest_palette(lua_State *L)
{
    check_arity(L, 1, 1, "manifest_palette(manifest)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_pushlstring(L, (const char *)mv_fpg_manifest_palette(value->manifest), 768);
    return 1;
}

static int
fpg_manifest_gamma(lua_State *L)
{
    check_arity(L, 1, 1, "manifest_gamma(manifest)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_pushlstring(L, (const char *)mv_fpg_manifest_gamma(value->manifest), 576);
    return 1;
}

static int
fpg_manifest_sprite(lua_State *L)
{
    check_arity(L, 2, 2, "manifest_sprite(manifest, id)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_Integer id = check_integer(L, 2);
    MvFpgManifestSprite sprite;
    if (id < 1 || id > 999 || !mv_fpg_manifest_sprite(value->manifest, (int)id, &sprite)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 7);
    lua_pushinteger(L, sprite.id); lua_setfield(L, -2, "id");
    lua_pushinteger(L, sprite.width); lua_setfield(L, -2, "width");
    lua_pushinteger(L, sprite.height); lua_setfield(L, -2, "height");
    lua_pushinteger(L, (lua_Integer)sprite.point_count); lua_setfield(L, -2, "point_count");
    lua_pushfstring(L, "%d.png", sprite.id); lua_setfield(L, -2, "image");
    lua_pushlstring(L, (const char *)sprite.name, sizeof(sprite.name)); lua_setfield(L, -2, "name_raw");
    lua_pushlstring(L, (const char *)sprite.filename, sizeof(sprite.filename)); lua_setfield(L, -2, "filename_raw");
    return 1;
}

static int
fpg_manifest_point(lua_State *L)
{
    check_arity(L, 3, 3, "manifest_point(manifest, id, index)");
    LuaFpgManifest *value = luaL_checkudata(L, 1, "malvado.fpg_manifest");
    lua_Integer id = check_integer(L, 2), index = check_integer(L, 3);
    MvFpgPoint point;
    if (id < 1 || id > 999 || index < 0 || (uint64_t)index > SIZE_MAX ||
        !mv_fpg_manifest_point(value->manifest, (int)id, (size_t)index, &point)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 3);
    lua_pushinteger(L, point.x); lua_setfield(L, -2, "x");
    lua_pushinteger(L, point.y); lua_setfield(L, -2, "y");
    lua_pushboolean(L, point.defined); lua_setfield(L, -2, "defined");
    return 1;
}

static int
fpg_count(lua_State *L)
{
    check_arity(L, 1, 1, "fpg_count(fpg)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_pushinteger(L, (lua_Integer)mv_fpg_count(value->fpg));
    return 1;
}

static int
fpg_id_at(lua_State *L)
{
    check_arity(L, 2, 2, "fpg_id_at(fpg, index)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer index = check_integer(L, 2);
    MvFpgSprite sprite;
    if (index < 1 || (uint64_t)(index - 1) > SIZE_MAX ||
        !mv_fpg_at(value->fpg, (size_t)(index - 1), &sprite))
        lua_pushnil(L);
    else
        lua_pushinteger(L, sprite.id);
    return 1;
}

static int
fpg_palette(lua_State *L)
{
    check_arity(L, 1, 1, "fpg_palette(fpg)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_pushlstring(L, (const char *)mv_fpg_palette(value->fpg), 768);
    return 1;
}

static int
fpg_gamma(lua_State *L)
{
    check_arity(L, 1, 1, "fpg_gamma(fpg)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_pushlstring(L, (const char *)mv_fpg_gamma(value->fpg), 576);
    return 1;
}

static int
fpg_sprite(lua_State *L)
{
    check_arity(L, 2, 2, "fpg_sprite(fpg, id)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer id = check_integer(L, 2);
    MvFpgSprite sprite;
    if (id < 1 || id > 999 || !mv_fpg_sprite(value->fpg, (int)id, &sprite)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 7);
    lua_pushinteger(L, sprite.id);
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, sprite.width);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, sprite.height);
    lua_setfield(L, -2, "height");
    lua_pushinteger(L, (lua_Integer)sprite.point_count);
    lua_setfield(L, -2, "point_count");
    lua_pushlstring(L, (const char *)sprite.name, sizeof(sprite.name));
    lua_setfield(L, -2, "name_raw");
    lua_pushlstring(L, (const char *)sprite.filename, sizeof(sprite.filename));
    lua_setfield(L, -2, "filename_raw");
    lua_pushlstring(L, (const char *)sprite.pixels, (size_t)sprite.width * sprite.height);
    lua_setfield(L, -2, "pixels");
    return 1;
}

static int
fpg_point(lua_State *L)
{
    check_arity(L, 3, 3, "fpg_point(fpg, id, index)");
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer id = check_integer(L, 2), index = check_integer(L, 3);
    MvFpgPoint point;
    if (id < 1 || id > 999 || index < 0 || (uint64_t)index > SIZE_MAX ||
        !mv_fpg_point(value->fpg, (int)id, (size_t)index, &point)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 3);
    lua_pushinteger(L, point.x);
    lua_setfield(L, -2, "x");
    lua_pushinteger(L, point.y);
    lua_setfield(L, -2, "y");
    lua_pushboolean(L, point.defined);
    lua_setfield(L, -2, "defined");
    return 1;
}

static int
fpg_conversion_transparency(lua_State *L, int index)
{
    if (lua_gettop(L) > index)
        return luaL_error(L, "unexpected arguments after FPG conversion options");
    if (lua_isnoneornil(L, index))
        return 0;
    static const char *const keys[] = {"transparent_zero"};
    validate_table_keys(L, index, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, index, "transparent_zero");
    if (!lua_isnil(L, -1) && !lua_isboolean(L, -1))
        return luaL_error(L, "transparent_zero must be a boolean");
    int transparent_zero = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return transparent_zero;
}

static int
fpg_rgba(lua_State *L)
{
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer id = check_integer(L, 2);
    int transparent_zero = fpg_conversion_transparency(L, 3);
    MvFpgSprite sprite;
    if (id < 1 || id > 999 || !mv_fpg_sprite(value->fpg, (int)id, &sprite)) {
        lua_pushnil(L);
        return 1;
    }
    size_t length = (size_t)sprite.width * (size_t)sprite.height * 4;
    luaL_Buffer buffer;
    char *output = luaL_buffinitsize(L, &buffer, length);
    if (!mv_fpg_copy_rgba(value->fpg, (int)id, transparent_zero, (uint8_t *)output, length))
        return luaL_error(L, "cannot convert FPG sprite");
    luaL_pushresultsize(&buffer, length);
    return 1;
}

static int
fpg_json(lua_State *L)
{
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    int transparent_zero = fpg_conversion_transparency(L, 2);
    size_t length = mv_fpg_json_size(value->fpg, transparent_zero);
    if (!length) return luaL_error(L, "cannot encode FPG metadata");
    luaL_Buffer buffer;
    char *output = luaL_buffinitsize(L, &buffer, length);
    if (!mv_fpg_copy_json(value->fpg, transparent_zero, output, length))
        return luaL_error(L, "cannot encode FPG metadata");
    luaL_pushresultsize(&buffer, length - 1);
    return 1;
}

static int
fpg_png(lua_State *L)
{
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer id = check_integer(L, 2);
    int transparent_zero = fpg_conversion_transparency(L, 3);
    if (id < 1 || id > 999) {
        lua_pushnil(L);
        return 1;
    }
    size_t length = mv_fpg_png_size(value->fpg, (int)id, transparent_zero);
    if (!length) {
        lua_pushnil(L);
        return 1;
    }
    luaL_Buffer buffer;
    char *output = luaL_buffinitsize(L, &buffer, length);
    if (!mv_fpg_copy_png(value->fpg, (int)id, transparent_zero, (uint8_t *)output, length))
        return luaL_error(L, "cannot encode FPG sprite");
    luaL_pushresultsize(&buffer, length);
    return 1;
}

static int
push_fpg_image(lua_State *L, LuaFpg *value, lua_Integer id, int transparent_zero)
{
    MvFpgSprite sprite;
    if (id < 1 || id > 999 || !mv_fpg_sprite(value->fpg, (int)id, &sprite)) {
        lua_pushnil(L);
        return 1;
    }
    if (!engine.window)
        return luaL_error(L, "FPG image requires an open window");
    LuaImage *image = lua_newuserdatauv(L, sizeof(*image), 0);
    *image = (LuaImage){0};
    luaL_setmetatable(L, "malvado.image");
    size_t length = (size_t)sprite.width * (size_t)sprite.height * 4;
    luaL_Buffer buffer;
    char *rgba = luaL_buffinitsize(L, &buffer, length);
    if (!mv_fpg_copy_rgba(value->fpg, (int)id, transparent_zero, (uint8_t *)rgba, length))
        return luaL_error(L, "cannot convert FPG sprite");
    image->image = mv_image_from_rgba(sprite.width, sprite.height, (uint8_t *)rgba, length);
    luaL_pushresultsize(&buffer, length);
    lua_pop(L, 1);
    if (!image->image)
        return luaL_error(L, "could not create FPG image");
    manage_image(L, image);
    return 1;
}

static int
fpg_image(lua_State *L)
{
    LuaFpg *value = luaL_checkudata(L, 1, "malvado.fpg");
    lua_Integer id = check_integer(L, 2);
    int transparent_zero = fpg_conversion_transparency(L, 3);
    return push_fpg_image(L, value, id, transparent_zero);
}

static MvResult
adopt_atlas(MvContext *ctx, const MvProcessRef *owner, void *data, MvResource **out)
{
    return mv_resource_adopt_atlas(ctx, owner, data, out);
}

static void destroy_managed_atlas(void *data) { mv_atlas_destroy(data); }

static int
atlas_gc(lua_State *L)
{
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    if (atlas->resource) mv_resource_release(atlas->resource);
    else mv_atlas_destroy(atlas->atlas);
    lua_getiuservalue(L, 1, 1);
    LuaImage *image = luaL_testudata(L, -1, "malvado.image");
    if (image && image->image) malvado_image_reload_complex(image->image, 0);
    lua_pop(L, 1);
    atlas->resource = NULL;
    atlas->atlas = NULL;
    return 0;
}

static int
parse_atlas_format(lua_State *L, int aseprite)
{
    check_arity(L, 2, 2, "an image and a JSON string");
    LuaImage *image = luaL_checkudata(L, 1, "malvado.image");
    size_t length;
    const char *json = check_string(L, 2, &length);
    LuaAtlas *atlas = lua_newuserdatauv(L, sizeof(*atlas), 3);
    *atlas = (LuaAtlas){0};
    luaL_setmetatable(L, "malvado.atlas");
    const char *error = NULL;
    if (aseprite)
        atlas->atlas = mv_atlas_parse_aseprite(json, length, mv_image_width(image->image),
                                               mv_image_height(image->image), &error);
    else
        atlas->atlas = mv_atlas_parse(json, length, mv_image_width(image->image),
                                      mv_image_height(image->image), &error);
    if (!atlas->atlas)
        return luaL_error(L, "%s", error);
    MvAtlas *native = atlas->atlas;
    atlas->atlas = NULL;
    atlas->resource = manage_native_resource(L, native, destroy_managed_atlas, adopt_atlas);
    atlas->atlas = native;
    lua_pushvalue(L, 1);
    lua_setiuservalue(L, -2, 1);
    malvado_image_reload_complex(image->image, 1);
    return 1;
}

static int
parse_atlas(lua_State *L)
{
    return parse_atlas_format(L, 0);
}

static int
parse_aseprite(lua_State *L)
{
    return parse_atlas_format(L, 1);
}

static int
atlas_pivot_color(lua_State *L)
{
    check_arity(L, 1, 1, "atlas_pivot_color(atlas)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    MvColor color;
    if (!mv_atlas_pivot_color(atlas->atlas, &color)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 4, 0);
    const int channels[] = {color.r, color.g, color.b, color.a};
    for (int i = 0; i < 4; ++i) {
        lua_pushinteger(L, channels[i]);
        lua_seti(L, -2, i + 1);
    }
    return 1;
}

static int
atlas_animation_repeats(lua_State *L)
{
    check_arity(L, 2, 2, "atlas_animation_repeats(atlas, name)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    size_t length;
    const char *name = check_string(L, 2, &length);
    if (strlen(name) != length)
        return luaL_error(L, "invalid animation name");
    unsigned repeats;
    if (mv_atlas_animation_repeats(atlas->atlas, name, &repeats))
        lua_pushinteger(L, repeats);
    else
        lua_pushnil(L);
    return 1;
}

static int
atlas_animation_color(lua_State *L)
{
    check_arity(L, 2, 2, "atlas_animation_color(atlas, name)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    size_t length;
    const char *name = check_string(L, 2, &length);
    if (strlen(name) != length)
        return luaL_error(L, "invalid animation name");
    MvColor color;
    if (!mv_atlas_animation_color(atlas->atlas, name, &color)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 4, 0);
    const int channels[] = {color.r, color.g, color.b, color.a};
    for (int i = 0; i < 4; ++i) {
        lua_pushinteger(L, channels[i]);
        lua_seti(L, -2, i + 1);
    }
    return 1;
}

static double
check_animation_time(lua_State *L, int index, const char *message)
{
    double elapsed = check_number(L, index);
    if (!isfinite(elapsed) || elapsed < 0 || elapsed > 1e12)
        luaL_error(L, "%s", message);
    return elapsed;
}

static int
atlas_animation_frame(lua_State *L)
{
    check_arity(L, 3, 4, "atlas_animation_frame(atlas, name, elapsed_ms, options?)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    size_t length;
    const char *name = check_string(L, 2, &length);
    if (strlen(name) != length)
        return luaL_error(L, "invalid animation name");
    double elapsed = check_animation_time(L, 3, "invalid animation time in milliseconds");
    int loop = 1;
    if (!lua_isnoneornil(L, 4)) {
        validate_options(L, 4, "loop", NULL);
        raw_option(L, 4, "loop");
        if (!lua_isnil(L, -1)) {
            if (!lua_isboolean(L, -1)) return luaL_error(L, "loop must be a boolean");
            loop = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);
    }
    int id;
    /* Imported frame and cycle boundaries are whole milliseconds. */
    if (!mv_atlas_animation_frame(atlas->atlas, name, (uint64_t)elapsed, loop, &id))
        return luaL_error(L, "unknown animation");
    lua_pushinteger(L, id);
    return 1;
}

static int
find_atlas_sprite_name(lua_State *L, LuaAtlas *atlas, int index, MvAtlasSprite *sprite)
{
    luaL_checktype(L, index, LUA_TSTRING);
    size_t length;
    const char *name = lua_tolstring(L, index, &length);
    if (strlen(name) != length)
        return luaL_error(L, "invalid sprite name");
    return mv_atlas_find_name(atlas->atlas, name, sprite);
}

static int
check_sprite_id(lua_State *L, int index, const char *range_error)
{
    lua_Integer id = check_integer(L, index);
    if (id <= 0 || id > INT_MAX)
        return luaL_error(L, "%s", range_error);
    return (int)id;
}

static int
atlas_sprite_id(lua_State *L)
{
    check_arity(L, 2, 2, "atlas_sprite_id(atlas, name)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    MvAtlasSprite sprite;
    if (find_atlas_sprite_name(L, atlas, 2, &sprite))
        lua_pushinteger(L, sprite.id);
    else
        lua_pushnil(L);
    return 1;
}

/* Return a snapshot; it does not retain the atlas or expose borrowed pointers. */
static int
atlas_sprite_info(lua_State *L)
{
    check_arity(L, 2, 2, "atlas_sprite_info(atlas, selector)");
    LuaAtlas *atlas = luaL_checkudata(L, 1, "malvado.atlas");
    MvAtlasSprite sprite;
    int found;
    if (lua_type(L, 2) == LUA_TSTRING) {
        found = find_atlas_sprite_name(L, atlas, 2, &sprite);
    } else {
        int id = check_sprite_id(L, 2, "sprite id must be a positive integer in range");
        found = mv_atlas_find(atlas->atlas, id, &sprite);
    }
    if (!found) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 12);
    lua_pushstring(L, sprite.name);
    lua_setfield(L, -2, "name");
    const char *names[] = {"id", "x", "y", "width", "height", "pivot_x", "pivot_y",
                           "source_width", "source_height", "trim_x", "trim_y"};
    const int values[] = {sprite.id, sprite.region.x, sprite.region.y,
                          sprite.region.width, sprite.region.height, sprite.pivot_x,
                          sprite.pivot_y, sprite.source_width, sprite.source_height,
                          sprite.trim_x, sprite.trim_y};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        lua_pushinteger(L, values[i]);
        lua_setfield(L, -2, names[i]);
    }
    return 1;
}

static int
draw_sprite(lua_State *L)
{
    static const char *const keys[] = {"atlas", "id", "x", "y", "scale", "angle"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "atlas");
    int owner = lua_gettop(L);
    LuaAtlas *atlas = luaL_testudata(L, owner, "malvado.atlas");
    if (!atlas || !atlas->atlas)
        return luaL_error(L, "atlas must be a live MvAtlas");
    int id = drawing_integer(L, 1, "id");
    MvAtlasSprite sprite;
    if (id <= 0 || !mv_atlas_find(atlas->atlas, id, &sprite))
        return luaL_error(L, "unknown sprite id");
    MvImageTransform transform = image_draw_transform(L);
    transform.pivot_x = (float)sprite.pivot_x;
    transform.pivot_y = (float)sprite.pivot_y;
    lua_getiuservalue(L, owner, 1);
    LuaImage *image = luaL_testudata(L, -1, "malvado.image");
    if (!image || !image->image)
        return luaL_error(L, "atlas has no visual image");
    return submit_image_command(L, owner, image, sprite.region, transform, 0, 0);
}
#endif

#ifdef MALVADO_BUILD_ASSETS
typedef struct { MvAssetSource *source; } LuaAssetSource;
static int
asset_source_gc(lua_State *L)
{
    LuaAssetSource *value = luaL_checkudata(L, 1, "malvado.asset_source");
    mv_asset_source_destroy(value->source);
    value->source = NULL;
    return 0;
}
static const char *
read_asset_file(lua_State *L, const char *path, const char *resolved, size_t *length)
{
    LuaAssetSource *value = lua_newuserdatauv(L, sizeof(*value), 0);
    value->source = NULL;
    if (luaL_newmetatable(L, "malvado.asset_source")) {
        lua_pushcfunction(L, asset_source_gc);
        lua_setfield(L, -2, "__gc");
    }
    lua_setmetatable(L, -2);
    const char *error = NULL;
    value->source = mv_asset_source_open(resolved, &error);
    if (!value->source) luaL_error(L, "%s: %s (resolved to %s)", error, path, resolved);
    return mv_asset_source_data(value->source, length);
}
#else
/* Read a bounded source without keeping a FILE open across Lua allocations. */
static const char *
read_asset_file(lua_State *L, const char *path, const char *resolved, size_t *length)
{
    FILE *file = fopen(resolved, "rb");
    if (!file)
        luaL_error(L, "cannot open asset: %s (resolved to %s)", path, resolved);
    int seek_ok = fseek(file, 0, SEEK_END) == 0;
    long size = seek_ok ? ftell(file) : -1;
    int closed = fclose(file);
    if (size < 0 || size > 64 * 1024 * 1024 || closed != 0)
        luaL_error(L, "cannot read asset (maximum 64 MiB): %s (resolved to %s)", path, resolved);
    char *bytes = lua_newuserdatauv(L, (size_t)size + 1, 0);
    file = fopen(resolved, "rb");
    if (!file)
        luaL_error(L, "cannot reopen asset: %s (resolved to %s)", path, resolved);
    size_t count = fread(bytes, 1, (size_t)size, file);
    int extra = fgetc(file);
    int failed = ferror(file);
    closed = fclose(file);
    if (count != (size_t)size || extra != EOF || failed || closed != 0)
        luaL_error(L, "cannot read asset or source changed: %s (resolved to %s)", path, resolved);
    bytes[count] = '\0';
    *length = count;
    return bytes;
}

#endif
#ifdef MALVADO_BUILD_ASSETS
typedef struct { MvAssetMetadata metadata; } LuaAssetMetadata;
static int
asset_metadata_gc(lua_State *L)
{
    LuaAssetMetadata *value = luaL_checkudata(L, 1, "malvado.asset_metadata");
    mv_asset_metadata_destroy(&value->metadata);
    return 0;
}

static MvAssetMetadata *
parse_asset_metadata(lua_State *L, MvAssetSource *source, MvAssetFormat format,
                     const char *path, const char *resolved)
{
    LuaAssetMetadata *value = lua_newuserdatauv(L, sizeof(*value), 0);
    value->metadata = (MvAssetMetadata){0};
    if (luaL_newmetatable(L, "malvado.asset_metadata")) {
        lua_pushcfunction(L, asset_metadata_gc);
        lua_setfield(L, -2, "__gc");
    }
    lua_setmetatable(L, -2);
    const char *error = NULL;
    if (!mv_asset_metadata_parse(source, format, &value->metadata, &error))
        luaL_error(L, "%s (resolved to %s): %s", path, resolved, error);
    return &value->metadata;
}

static void
push_asset_image(lua_State *L, const MvAssetSource *source, const char *image)
{
    size_t size = mv_asset_source_image_path_size(source, image);
    if (!size) luaL_error(L, "invalid asset image path");
    char *path = lua_newuserdatauv(L, size, 0);
    if (!mv_asset_source_image_path(source, image, path, size))
        luaL_error(L, "cannot resolve asset image path");
    (void)load_resolved_image(L, image, path);
    lua_remove(L, -2);
}

static int
load_asset_atlas(lua_State *L, MvAssetSource *source, const char *path, MvAssetMetadata *metadata)
{
    LuaAtlas *atlas = lua_newuserdatauv(L, sizeof(*atlas), 3);
    *atlas = (LuaAtlas){0};
    luaL_setmetatable(L, "malvado.atlas");
    int index = lua_gettop(L);
    atlas->atlas = metadata->atlas;
    metadata->atlas = NULL;
    if (engine.window) {
        push_asset_image(L, source, mv_atlas_image(atlas->atlas));
        LuaImage *image = lua_touserdata(L, -1);
        if (!mv_atlas_validate_image(atlas->atlas, mv_image_width(image->image), mv_image_height(image->image)))
            return luaL_error(L, "%s: invalid atlas: image dimensions do not match metadata", path);
        lua_setiuservalue(L, index, 1);
        malvado_image_reload_complex(image->image, 1);
    }
    MvAtlas *native = atlas->atlas;
    atlas->atlas = NULL;
    atlas->resource = manage_native_resource(L, native, destroy_managed_atlas, adopt_atlas);
    atlas->atlas = native;
    return 1;
}

static int
load_asset_library(lua_State *L, MvAssetSource *source, const char *path,
                   MvAssetMetadata *metadata, int transparent)
{
    MvAssetFormat format = metadata->format;
    if (format == MV_ASSET_FPG) {
        LuaFpg *value = lua_newuserdatauv(L, sizeof(*value), 2);
        *value = (LuaFpg){0};
        luaL_setmetatable(L, "malvado.fpg");
        value->fpg = metadata->fpg;
        metadata->fpg = NULL;
    } else {
        LuaFpgManifest *value = lua_newuserdatauv(L, sizeof(*value), 3);
        *value = (LuaFpgManifest){0};
        luaL_setmetatable(L, "malvado.fpg_manifest");
        value->manifest = metadata->manifest;
        metadata->manifest = NULL;
    }
    int library = lua_gettop(L);
    lua_newtable(L);
    int images = lua_gettop(L);
    if (format == MV_ASSET_FPG) {
        LuaFpg *fpg = lua_touserdata(L, library);
        fpg->transparent_zero = transparent;
        if (engine.window) {
            for (size_t i = 0; i < mv_fpg_count(fpg->fpg); ++i) {
                MvFpgSprite sprite;
                (void)mv_fpg_at(fpg->fpg, i, &sprite);
                push_fpg_image(L, fpg, sprite.id, transparent);
                lua_rawseti(L, images, sprite.id);
            }
        }
        lua_setiuservalue(L, library, 1);
    } else {
        LuaFpgManifest *manifest = lua_touserdata(L, library);
        if (engine.window) {
            for (size_t i = 0; i < mv_fpg_manifest_count(manifest->manifest); ++i) {
                MvFpgManifestSprite sprite;
                (void)mv_fpg_manifest_at(manifest->manifest, i, &sprite);
                char name[32];
                (void)snprintf(name, sizeof(name), "%d.png", sprite.id);
                push_asset_image(L, source, name);
                LuaImage *image = lua_touserdata(L, -1);
                if (mv_image_width(image->image) != sprite.width ||
                    mv_image_height(image->image) != sprite.height)
                    return luaL_error(L, "converted FPG image dimensions do not match: %d", sprite.id);
                if (malvado_image_reload_tracking_enabled()) {
                    malvado_image_reload_complex(image->image, 1);
                    image->reload_metadata = 1;
                }
                lua_rawseti(L, images, sprite.id);
            }
        }
        lua_setiuservalue(L, library, 2);
        lua_pushstring(L, path);
        lua_setiuservalue(L, library, 1);
    }
    return 1;
}
#endif

static int
load_asset(lua_State *L)
{
    check_arity(L, 1, 2, "load_asset(path, options?)");
    const char *path = check_asset_path(L, 1);
    const char *requested = NULL;
    int transparent = 1, has_transparent = 0, has_pivot = 0, centered = 0;
    int editable = 0, has_mutable = 0;
    if (!lua_isnoneornil(L, 2)) {
        static const char *const keys[] = {"format", "transparent_zero", "pivot", "mutable"};
        validate_table_keys(L, 2, keys, sizeof(keys) / sizeof(keys[0]));
        has_mutable = boolean_option(L, 2, "mutable", &editable);
        raw_option(L, 2, "format");
        if (!lua_isnil(L, -1)) {
            size_t length;
            requested = check_string(L, -1, &length);
            if (strlen(requested) != length ||
                (strcmp(requested, "png") && strcmp(requested, "fpg") &&
                 strcmp(requested, "atlas") && strcmp(requested, "aseprite") &&
                 strcmp(requested, "fpg-manifest")))
                return luaL_error(L, "unknown asset format");
        }
        /* Keep the option value rooted until loading completes. */
        raw_option(L, 2, "pivot");
        if (!lua_isnil(L, -1)) {
            size_t length;
            const char *pivot = check_string(L, -1, &length);
            if (strlen(pivot) != length || (strcmp(pivot, "center") && strcmp(pivot, "top-left")))
                return luaL_error(L, "PNG pivot must be center or top-left");
            has_pivot = 1;
            centered = !strcmp(pivot, "center");
        }
        lua_pop(L, 1);
        raw_option(L, 2, "transparent_zero");
        if (!lua_isnil(L, -1)) {
            if (!lua_isboolean(L, -1))
                return luaL_error(L, "transparent_zero must be a boolean");
            transparent = lua_toboolean(L, -1);
            has_transparent = 1;
        }
        lua_pop(L, 1);
    }
    size_t length;
    const char *resolved = resolve_asset_path(L, path);
    const char *bytes = read_asset_file(L, path, resolved, &length);
#ifdef MALVADO_BUILD_ASSETS
    MvAssetSource *source = ((LuaAssetSource *)lua_touserdata(L, -1))->source;
    int png = mv_asset_source_format(source) == MV_ASSET_PNG;
#else
    int png = length >= 8 && !memcmp(bytes, "\x89PNG\r\n\x1a\n", 8);
#endif
    if ((requested && !strcmp(requested, "png")) || (!requested && png)) {
        if (has_transparent)
            return luaL_error(L, "transparent_zero is only valid for FPG assets");
        if (!editable) (void)load_resolved_image(L, path, resolved);
        else if (engine.window) (void)decode_mutable_image(L, path, resolved, bytes, length);
        else return luaL_error(L, "load_asset requires an open window");
        if (centered) {
            LuaImage *image = lua_touserdata(L, -1);
            image->pivot_x = mv_image_width(image->image) / 2.0;
            image->pivot_y = mv_image_height(image->image) / 2.0;
            image->dynamic_center = 1;
        }
        return 1;
    }
    if (has_pivot) return luaL_error(L, "pivot option is only valid for PNG assets");
    if (has_mutable) return luaL_error(L, "mutable option is only valid for PNG assets");
#ifdef MALVADO_BUILD_ASSETS
    MvAssetFormat format = mv_asset_source_format(source);
    if (requested) {
        if (!strcmp(requested, "fpg")) format = MV_ASSET_FPG;
        else if (!strcmp(requested, "atlas")) format = MV_ASSET_ATLAS;
        else if (!strcmp(requested, "aseprite")) format = MV_ASSET_ASEPRITE;
        else format = MV_ASSET_FPG_MANIFEST;
    }
    if (has_transparent && format != MV_ASSET_FPG)
        return luaL_error(L, "transparent_zero is only valid for FPG assets");
    MvAssetMetadata *metadata = parse_asset_metadata(L, source, format, path, resolved);
    if (metadata->atlas)
        return load_asset_atlas(L, source, resolved, metadata);
    return load_asset_library(L, source, resolved, metadata, transparent);
#else
    (void)transparent;
    return luaL_error(L, "asset format requires asset support (only PNG is available)");
#endif
}


/* Font descriptor: a table with a "size" integer in 1..1024 and, for fonts
 * loaded with load_font, a "resource" userdata that owns the native font. */
typedef struct {
    lua_Integer size;
    MvFont *custom;
} FontDescriptor;

static FontDescriptor
check_font_descriptor(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TTABLE);
    index = lua_absindex(L, index);
    FontDescriptor descriptor = {0, NULL};
    raw_option(L, index, "size");
    int is_integer;
    descriptor.size = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer || descriptor.size < 1 || descriptor.size > 1024)
        luaL_error(L, "font size must be an integer in 1..1024");
    raw_option(L, index, "resource");
    if (!lua_isnil(L, -1)) {
        LuaFont *font = luaL_testudata(L, -1, "malvado.font");
        if (!font || !font->font) {
            lua_pop(L, 1);
            luaL_error(L, "invalid font resource");
        }
        descriptor.custom = font->font;
    }
    lua_pop(L, 1);
    return descriptor;
}

static int
check_text_alignment(lua_State *L, int index)
{
    size_t length;
    const char *value = check_string(L, index, &length);
    if (length == 4 && strcmp(value, "left") == 0) return MV_TEXT_ALIGN_LEFT;
    if (length == 6 && strcmp(value, "center") == 0) return MV_TEXT_ALIGN_CENTER;
    if (length == 5 && strcmp(value, "right") == 0) return MV_TEXT_ALIGN_RIGHT;
    return luaL_error(L, "alignment must be left, center, or right");
}

/* Immediate text follows the process command lifetime. */
static int
text(lua_State *L)
{
    static const char *const keys[] = {"text", "x", "y", "size", "color", "align", "font"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int is_integer;
    raw_option(L, 1, "text");
    size_t text_length;
    const char *s = check_string(L, -1, &text_length);
    if (strlen(s) != text_length)
        return luaL_error(L, "text contains a zero byte");
    /* Keep the text value rooted on the stack until drawing copies it. */
    raw_option(L, 1, "x");
    lua_Integer x = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer) return luaL_error(L, "x must be an integer");
    raw_option(L, 1, "y");
    lua_Integer y = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer) return luaL_error(L, "y must be an integer");
    raw_option(L, 1, "align");
    int alignment = lua_isnil(L, -1) ? MV_TEXT_ALIGN_LEFT : check_text_alignment(L, -1);
    lua_pop(L, 1);
    raw_option(L, 1, "font");
    int has_font = !lua_isnil(L, -1);
    FontDescriptor descriptor = {20, NULL};
    if (has_font)
        descriptor = check_font_descriptor(L, -1);
    lua_pop(L, 1);
    lua_Integer size = descriptor.size;
    raw_option(L, 1, "size");
    if (!lua_isnil(L, -1)) {
        size = to_integer(L, -1, &is_integer);
        if (!is_integer) {
            lua_pop(L, 1);
            return luaL_error(L, "size must be an integer");
        }
    }
    lua_pop(L, 1);
    if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX ||
        size < INT_MIN || size > INT_MAX)
        return luaL_error(L, "text coordinate or size is outside the supported range");
    if (has_font && (size < 1 || size > 1024))
        return luaL_error(L, "size must be an integer in 1..1024");
    MvColor color = {255, 255, 255, 255};
    raw_option(L, 1, "color");
    if (!lua_isnil(L, -1))
        color = check_color(L, -1);
    lua_pop(L, 1);
    if (!engine.active)
        return luaL_error(L, "draw_text must be called inside a process");

    Process *process = find_process(engine.active_id);
    if (!process || L != engine.active_thread)
        return luaL_error(L, "draw_text must be called inside a live process");
    MvProcessRef reference = {engine.runtime_id, (MvProcessId)process->id};
    MvResult result = descriptor.custom ?
        mv_process_draw_text_font(engine.context, reference, s, (int)x, (int)y,
            (int)size, alignment, color, descriptor.custom) :
        mv_process_draw_text_aligned(engine.context, reference, s, (int)x, (int)y,
            (int)size, alignment, color);
    if (result != MV_OK)
        return luaL_error(L, "cannot append text command");
    lua_pop(L, 1);
    return 0;
}
/* The Lua state owns text objects and fonts until they are deleted or closed. */
static int
font_gc(lua_State *L)
{
    LuaFont *font = luaL_checkudata(L, 1, "malvado.font");
    if (font->resource) mv_resource_release(font->resource);
    else mv_font_destroy(font->font);
    font->resource = NULL;
    font->font = NULL;
    return 0;
}

static int
load_font(lua_State *L)
{
    static const char *const keys[] = {"path", "size", "extra_glyphs"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "path");
    const char *path = check_asset_path(L, -1);
    raw_option(L, 1, "size");
    int is_integer;
    lua_Integer size = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer || size < 1 || size > 1024)
        return luaL_error(L, "font size must be an integer in 1..1024");
    uint32_t glyphs[1024];
    size_t count = 0;
    for (uint32_t codepoint = 32; codepoint <= 126; ++codepoint)
        glyphs[count++] = codepoint;
    for (uint32_t codepoint = 160; codepoint <= 255; ++codepoint)
        glyphs[count++] = codepoint;
    raw_option(L, 1, "extra_glyphs");
    if (!lua_isnil(L, -1)) {
        size_t extra_length;
        const char *extra = check_string(L, -1, &extra_length);
        for (size_t offset = 0; offset < extra_length;) {
            uint32_t codepoint;
            size_t bytes = mv_utf8_decode(extra + offset, extra_length - offset, &codepoint);
            if (!bytes || codepoint == 0) {
                lua_pop(L, 1);
                return luaL_error(L, "invalid UTF-8 in font glyph list");
            }
            offset += bytes;
            size_t i = 0;
            while (i < count && glyphs[i] != codepoint) ++i;
            if (i == count) {
                if (count == sizeof(glyphs) / sizeof(glyphs[0])) {
                    lua_pop(L, 1);
                    return luaL_error(L, "too many font glyphs");
                }
                glyphs[count++] = codepoint;
            }
        }
    }
    lua_pop(L, 1);
    if (!engine.window)
        return luaL_error(L, "load_font requires an open window");
    const char *resolved = resolve_asset_path(L, path);
    LuaFont *font = lua_newuserdatauv(L, sizeof(*font), 0);
    *font = (LuaFont){0};
    luaL_setmetatable(L, "malvado.font");
    font->font = mv_font_load_codepoints(resolved, (int)size, glyphs, count);
    if (!font->font)
        return luaL_error(L, "could not load TTF or OTF font: %s (resolved to %s)", path, resolved);
    MvFont *native = font->font;
    font->font = NULL;
    font->resource = manage_native_resource(L, native, destroy_managed_font, adopt_font);
    font->font = native;
    lua_createtable(L, 0, 2);
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "resource");
    lua_pushinteger(L, size);
    lua_setfield(L, -2, "size");
    return 1;
}

static int
font(lua_State *L)
{
    static const char *const keys[] = {"size"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "size");
    int is_integer;
    lua_Integer size = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer || size < 1 || size > 1024)
        return luaL_error(L, "font size must be an integer in 1..1024");
    lua_createtable(L, 0, 1);
    lua_pushinteger(L, size);
    lua_setfield(L, -2, "size");
    return 1;
}

static int
write_text(lua_State *L)
{
    static const char *const keys[] = {"font", "text", "x", "y", "align", "color", "size"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    raw_option(L, 1, "font");
    luaL_checktype(L, -1, LUA_TTABLE);
    FontDescriptor descriptor = check_font_descriptor(L, -1);
    lua_pop(L, 1);
    raw_option(L, 1, "text");
    size_t text_length;
    const char *text = check_string(L, -1, &text_length);
    if (strlen(text) != text_length)
        return luaL_error(L, "text contains a zero byte");
    /* Keep the text value rooted on the stack until creation copies it. */
    int is_integer;
    raw_option(L, 1, "x");
    lua_Integer x = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer) return luaL_error(L, "x must be an integer");
    raw_option(L, 1, "y");
    lua_Integer y = to_integer(L, -1, &is_integer);
    lua_pop(L, 1);
    if (!is_integer) return luaL_error(L, "y must be an integer");
    if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX)
        return luaL_error(L, "text coordinate is outside the supported range");
    raw_option(L, 1, "align");
    int alignment = lua_isnil(L, -1) ? MV_TEXT_ALIGN_LEFT : check_text_alignment(L, -1);
    lua_pop(L, 1);
    MvColor color = {255, 255, 255, 255};
    raw_option(L, 1, "color");
    if (!lua_isnil(L, -1))
        color = check_color(L, -1);
    lua_pop(L, 1);
    /* Without an override, use the font descriptor's default size. */
    lua_Integer size = descriptor.size;
    raw_option(L, 1, "size");
    if (!lua_isnil(L, -1)) {
        size = to_integer(L, -1, &is_integer);
        if (!is_integer) {
            lua_pop(L, 1);
            return luaL_error(L, "size must be an integer");
        }
    }
    lua_pop(L, 1);
    if (size < 1 || size > 1024)
        return luaL_error(L, "font size must be an integer in 1..1024");
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    lua_createtable(L, 0, 5);
    MvProcessRef owner;
    if (engine.active && mv_process_ref_create(engine.context,
            (MvProcessId)engine.active_id, &owner) != MV_OK)
        return luaL_error(L, "invalid text owner");
    uint64_t native_id;
    if (mv_text_entry_create(engine.context, engine.active ? &owner : NULL,
            text, (int)x, (int)y, alignment, &native_id) != MV_OK)
        return luaL_error(L, "cannot create text");
    lua_pushinteger(L, (lua_Integer)native_id);
    lua_setfield(L, -2, "id");
    raw_option(L, 1, "font");
    lua_setfield(L, -2, "font");
    lua_pushinteger(L, engine.active ? engine.active_id : 0);
    lua_setfield(L, -2, "owner");
    lua_pushinteger(L, size);
    lua_setfield(L, -2, "size");
    /* Styles copy colors so later table mutation cannot change live texts. */
    push_color(L, color);
    lua_setfield(L, -2, "color");
    lua_Integer id = (lua_Integer)native_id;
    engine.next_text_id = id;
    lua_seti(L, -2, id);
    lua_pop(L, 2);
    lua_pushinteger(L, id);
    return 1;
}

static void
release_text_value(lua_State *L)
{
    lua_getfield(L, -1, "id");
    (void)mv_text_entry_remove(engine.context, (uint64_t)lua_tointeger(L, -1));
    lua_pop(L, 1);
}

static int
delete_text(lua_State *L)
{
    check_arity(L, 1, 1, "delete_text(id)");
    lua_Integer id = check_integer(L, 1);
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    lua_geti(L, -1, id);
    if (lua_isnil(L, -1))
        return luaL_error(L, "unknown text id");
    if (mv_text_entry_remove(engine.context, (uint64_t)id) != MV_OK)
        return luaL_error(L, "unknown text id");
    lua_pop(L, 1);
    lua_pushnil(L);
    lua_seti(L, -2, id);
    return 0;
}

/* Measure text in pixels without drawing it. text_size(font, text) measures
 * arbitrary text with a font descriptor. text_size(id) measures a persistent
 * text with its effective size, font and current content. Empty text
 * measures (0, 0); multiline text splits on '\n' in the native backend. */
static int
text_size(lua_State *L)
{
    const char *text;
    FontDescriptor descriptor;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        check_arity(L, 1, 1, "text_size(id)");
        lua_Integer id = check_integer(L, 1);
        lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
        lua_geti(L, -1, id);
        if (lua_isnil(L, -1))
            return luaL_error(L, "unknown text id");
        int x, y, alignment;
        if (mv_text_entry_read(engine.context, (uint64_t)id,
                &text, &x, &y, &alignment) != MV_OK)
            return luaL_error(L, "unknown text id");
        lua_getfield(L, -1, "font");
        descriptor = check_font_descriptor(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, -1, "size");
        int is_integer;
        descriptor.size = to_integer(L, -1, &is_integer);
        lua_pop(L, 3);
        if (!is_integer || descriptor.size < 1 || descriptor.size > 1024)
            return luaL_error(L, "invalid text style");
    } else {
        check_arity(L, 2, 2, "text_size(font, text)");
        descriptor = check_font_descriptor(L, 1);
        size_t text_length;
        text = check_string(L, 2, &text_length);
        if (strlen(text) != text_length)
            return luaL_error(L, "text contains a zero byte");
    }
    int width, height;
    if (descriptor.custom) {
        width = mv_font_text_width(descriptor.custom, text, (int)descriptor.size);
        height = mv_font_text_height(descriptor.custom, text, (int)descriptor.size);
    } else {
        width = mv_window_text_width(text, (int)descriptor.size);
        height = mv_window_text_height(text, (int)descriptor.size);
    }
    lua_pushinteger(L, width);
    lua_pushinteger(L, height);
    return 2;
}

static int
change_text(lua_State *L)
{
    check_arity(L, 2, 2, "change_text(id, options)");
    static const char *const keys[] = {"text", "x", "y", "align", "size", "color", "font"};
    lua_Integer id = check_integer(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    validate_table_keys(L, 2, keys, sizeof(keys) / sizeof(keys[0]));
    /* Validate every option before applying any change. */
    int has_text = 0, has_x = 0, has_y = 0;
    int has_size = 0, has_color = 0, has_font = 0;
    int is_integer;
    const char *text = NULL;
    raw_option(L, 2, "text");
    if (!lua_isnil(L, -1)) {
        size_t text_length;
        text = check_string(L, -1, &text_length);
        if (strlen(text) != text_length)
            return luaL_error(L, "text contains a zero byte");
        has_text = 1;
    }
    /* The text value stays rooted on the stack until the native update. */
    int text_slot = lua_gettop(L);
    lua_Integer x = 0, y = 0;
    raw_option(L, 2, "x");
    if (!lua_isnil(L, -1)) {
        x = to_integer(L, -1, &is_integer);
        if (!is_integer)
            return luaL_error(L, "x must be an integer");
        has_x = 1;
    }
    lua_pop(L, 1);
    raw_option(L, 2, "y");
    if (!lua_isnil(L, -1)) {
        y = to_integer(L, -1, &is_integer);
        if (!is_integer)
            return luaL_error(L, "y must be an integer");
        has_y = 1;
    }
    lua_pop(L, 1);
    if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX)
        return luaL_error(L, "text coordinate is outside the supported range");
    raw_option(L, 2, "align");
    int has_align = !lua_isnil(L, -1);
    int alignment = has_align ? check_text_alignment(L, -1) : MV_TEXT_ALIGN_LEFT;
    lua_pop(L, 1);
    lua_Integer size = 0;
    raw_option(L, 2, "size");
    if (!lua_isnil(L, -1)) {
        size = to_integer(L, -1, &is_integer);
        if (!is_integer || size < 1 || size > 1024)
            return luaL_error(L, "font size must be an integer in 1..1024");
        has_size = 1;
    }
    lua_pop(L, 1);
    MvColor color = {0, 0, 0, 0};
    raw_option(L, 2, "color");
    if (!lua_isnil(L, -1)) {
        color = check_color(L, -1);
        has_color = 1;
    }
    lua_pop(L, 1);
    raw_option(L, 2, "font");
    if (!lua_isnil(L, -1)) {
        (void)check_font_descriptor(L, -1);
        /* The descriptor stays rooted on the stack until the entry keeps it. */
        has_font = 1;
    }
    int font_slot = lua_gettop(L);
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    lua_geti(L, -1, id);
    if (lua_isnil(L, -1))
        return luaL_error(L, "unknown text id");
    int entry_slot = lua_gettop(L);
    const char *previous;
    int old_x, old_y, old_alignment;
    if (mv_text_entry_read(engine.context, (uint64_t)id, &previous,
            &old_x, &old_y, &old_alignment) != MV_OK)
        return luaL_error(L, "unknown text id");
    if (mv_text_entry_update(engine.context, (uint64_t)id,
            has_text ? text : previous,
            has_x ? (int)x : old_x, has_y ? (int)y : old_y,
            has_align ? alignment : old_alignment) != MV_OK)
        return luaL_error(L, "cannot update text");
    if (has_font) {
        lua_pushvalue(L, font_slot);
        lua_setfield(L, entry_slot, "font");
    }
    if (has_size) {
        lua_pushinteger(L, size);
        lua_setfield(L, entry_slot, "size");
    }
    if (has_color) {
        /* Styles copy colors so later table mutation cannot change live texts. */
        push_color(L, color);
        lua_setfield(L, entry_slot, "color");
    }
    return 0;
}

static void
render_texts(lua_State *L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    for (lua_Integer id = 1; id <= engine.next_text_id; ++id) {
        lua_geti(L, -1, id);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            continue;
        }
        const char *text;
        int x, y, alignment;
        if (mv_text_entry_read(engine.context, (uint64_t)id,
                &text, &x, &y, &alignment) != MV_OK) {
            lua_pop(L, 1);
            continue;
        }
        lua_getfield(L, -1, "font");
        lua_getfield(L, -1, "resource");
        LuaFont *custom = luaL_testudata(L, -1, "malvado.font");
        MvFont *resource = custom ? custom->font : NULL;
        lua_pop(L, 2);
        lua_getfield(L, -1, "size");
        int size = (int)lua_tointeger(L, -1);
        lua_pop(L, 1);
        MvColor color = {255, 255, 255, 255};
        lua_getfield(L, -1, "color");
        if (lua_istable(L, -1)) {
            unsigned char *channels[4] = {&color.r, &color.g, &color.b, &color.a};
            for (int i = 0; i < 4; ++i) {
                lua_rawgeti(L, -1, i + 1);
                *channels[i] = (unsigned char)lua_tointeger(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 2);
        /* The native service reuses unchanged styles without allocation. */
        MvResult result = mv_text_entry_font(engine.context, (uint64_t)id, resource, size, color);
        if (result == MV_INVALID_ARGUMENT)
            (void)mv_text_entry_font_clear(engine.context, (uint64_t)id);
    }
    lua_pop(L, 1);
    (void)mv_window_draw_texts(engine.context);
}

static void
release_process_texts(lua_State *L, lua_Integer owner)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        lua_getfield(L, -1, "owner");
        int owned = lua_tointeger(L, -1) == owner;
        lua_pop(L, 1);
        if (owned) release_text_value(L);
        lua_pop(L, 1);
        if (owned) {
            lua_pushvalue(L, -1);
            lua_pushnil(L);
            lua_rawset(L, -4);
        }
    }
    lua_pop(L, 1);
}

static void
cleanup(Process *p)
{
    if (!p->alive)
        return;
    /* Closing Lua variables may run callbacks which create more processes. */
    lua_State *thread = p->thread;
    int thread_ref = p->thread_ref;
    int self_ref = p->self_ref;
    int draw_resources_ref = p->draw_resources_ref;
    lua_Integer id = p->id;
    p->alive = 0;
    lua_Integer previous_closing_id = engine.closing_id;
    lua_State *previous_closing_thread = engine.closing_thread;
    engine.closing_id = p->id;
    engine.closing_thread = thread;
    int status = lua_closethread(thread, engine.L);
    engine.closing_id = previous_closing_id;
    engine.closing_thread = previous_closing_thread;
    if (status != LUA_OK) {
        const char *message = lua_type(thread, -1) == LUA_TSTRING ?
                              lua_tostring(thread, -1) : "non-string error";
        fprintf(stderr, "Error closing process: %s\n", message);
        engine.failed = 1;
    }
    release_process_texts(engine.L, id);
    lua_rawgeti(engine.L, LUA_REGISTRYINDEX, self_ref);
    lua_pushnil(engine.L);
    lua_setiuservalue(engine.L, -2, 1);
    lua_pop(engine.L, 1);
    luaL_unref(engine.L, LUA_REGISTRYINDEX, thread_ref);
    luaL_unref(engine.L, LUA_REGISTRYINDEX, self_ref);
    luaL_unref(engine.L, LUA_REGISTRYINDEX, draw_resources_ref);
}

static int
lua_process_step_protected(lua_State *L)
{
    MvProcessId id = (MvProcessId)lua_tointeger(L, 1);
    /* The core calls only runnable processes. Synchronize all cached states
     * after the tick and after signals, rather than on every Lua resume. */
    Process *process = find_process((lua_Integer)id);
    if (!process) {
        lua_pushinteger(L, MV_STEP_ERROR);
        return 1;
    }
    int self_ref = process->self_ref;
    lua_rawgeti(L, LUA_REGISTRYINDEX, self_ref);
    lua_getiuservalue(L, -1, 1);
    lua_pushliteral(L, "fps");
    lua_rawget(L, -2);
    lua_Integer fps = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : 0;
    lua_pop(L, 3);
    process = find_process((lua_Integer)id);
    if (!process) {
        lua_pushinteger(L, MV_STEP_ERROR);
        return 1;
    }
    if (!process->first && mv_cadence_step(&process->cadence, (unsigned)fps) == 0) {
        lua_pushinteger(L, MV_STEP_YIELD);
        return 1;
    }
    int ready;
    if (mv_process_wait_ready(engine.context, (MvProcessId)id, &ready) != MV_OK)
        return luaL_error(L, "cannot check process wait");
    if (ready == 0) {
        lua_pushinteger(L, MV_STEP_YIELD);
        return 1;
    }
    lua_State *co = process->thread;
    int draw_resources_ref = process->draw_resources_ref;
    int first = process->first;
    uint64_t tick;
    if (mv_game_ticks(engine.context, &tick) != MV_OK)
        return luaL_error(L, "game clock unavailable");
    process->delta = first ? 0 :
        (tick - process->last_activation_tick) / (double)LUA_SIMULATION_HZ;
    process->last_activation_tick = tick;
    process->first = 0;
    MvProcessRef reference = {engine.runtime_id, (MvProcessId)id};
    if (mv_process_draw_clear(engine.context, reference) != MV_OK)
        return luaL_error(L, "cannot clear process commands");
    lua_newtable(L);
    lua_rawseti(L, LUA_REGISTRYINDEX, draw_resources_ref);
    engine.active = 1;
    engine.active_thread = co;
    engine.active_id = (lua_Integer)id;
    int results = 0;
    int status = lua_resume(co, L, first ? 1 : 0, &results);
    engine.active = 0;
    engine.active_thread = NULL;
    engine.active_id = 0;
    if (status != LUA_YIELD) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, self_ref);
        LuaSelf *self = lua_touserdata(L, -1);
        if (self)
            self->reason = status == LUA_OK ? 1 : 2;
        lua_pop(L, 1);
    }
    if (status != LUA_YIELD && status != LUA_OK) {
        luaL_traceback(L, co, lua_tostring(co, -1), 1);
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
        engine.failed = 1;
        lua_pushinteger(L, MV_STEP_ERROR);
        return 1;
    }
    if (results)
        lua_pop(co, results);
    lua_pushinteger(L, status == LUA_OK ? MV_STEP_DONE : MV_STEP_YIELD);
    return 1;
}

static MvStepResult
lua_process_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)user;
    lua_State *L = engine.L;
    if (!lua_checkstack(L, 2)) {
        fprintf(stderr, "Unable to prepare Lua process callback\n");
        engine.failed = 1;
        return MV_STEP_ERROR;
    }
    /* Keep Lua allocation errors inside a protected call, not across the core. */
    lua_pushcfunction(L, lua_process_step_protected);
    lua_pushinteger(L, (lua_Integer)id);
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
        const char *error = lua_tostring(L, -1);
        fprintf(stderr, "Lua process callback failed: %s\n", error ? error : "unknown error");
        lua_pop(L, 1);
        engine.active = 0;
        engine.active_thread = NULL;
        engine.active_id = 0;
        engine.failed = 1;
        return MV_STEP_ERROR;
    }
    MvStepResult result = (MvStepResult)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return result;
}

static void
lua_process_destroy(void *user)
{
    LuaProcessHandle *handle = user;
    Process *process = find_process_slot(handle->id);
    if (process)
        cleanup(process);
    free(handle);
}

/* Native processes do not have a Lua destructor. Clear their userdata fields
 * after scheduler cleanup without keeping those handles alive. */
static void
invalidate_dead_handles(lua_State *L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.process_handles");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        LuaSelf *self = luaL_testudata(L, -1, "malvado.process");
        MvProcessStatus status;
        if (self && mv_process_status(engine.context, (MvProcessId)self->id, &status) != MV_OK) {
            MvEndReason reason;
            if (mv_process_end_reason(engine.context, (MvProcessId)self->id, &reason))
                self->reason = (int)reason;
            lua_pushnil(L);
            lua_setiuservalue(L, -2, 1);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}


static int
tick(void)
{
    if (engine.headless) {
        engine.resize_committed = engine.resize_pending;
        engine.resize_pending = 0;
    } else if (engine.window) {
        mv_input_tick();
    }
    engine.in_tick = 1;
    MvResult result = mv_process_tick(engine.context);
    invalidate_dead_handles(engine.L);
    maintain_audio(engine.L);
    advance_fade();
    sync_processes();
    update_cameras(engine.L);
    if (result != MV_OK) {
        if (!engine.failed)
            fprintf(stderr, "Error scheduling processes: %d\n", (int)result);
        engine.failed = 1;
    }
    size_t write = 0;
    for (size_t i = 0; i < engine.count; i++) {
        if (!engine.items[i].alive)
            continue;
        MvProcessStatus parent_status;
        if (engine.items[i].parent_id &&
            mv_process_status(engine.context, (MvProcessId)engine.items[i].parent_id, &parent_status) != MV_OK)
            engine.items[i].parent_id = 0;
        if (write != i)
            engine.items[write] = engine.items[i];
        write++;
    }
    engine.count = write;
    engine.in_tick = 0;
    return mv_process_count(engine.context) != 0;
}

static int
render_number(lua_State *L, int fields, const char *name, double fallback, double *value)
{
    raw_option(L, fields, name);
    int valid = lua_isnil(L, -1) || lua_type(L, -1) == LUA_TNUMBER;
    *value = lua_isnil(L, -1) ? fallback : lua_tonumber(L, -1);
    lua_pop(L, 1);
    return valid && isfinite(*value) && fabs(*value) <= FLT_MAX / 16;
}

static void
load_camera(lua_State *L, LuaCamera *camera)
{
    if (!camera->reference.id)
        (void)mv_camera_main(engine.context, &camera->reference);
    if (camera->closed || mv_camera_get(engine.context, camera->reference, &camera->value) != MV_OK) {
        camera->closed = 1;
        luaL_error(L, "camera is destroyed");
    }
}

static LuaCamera *
check_camera(lua_State *L, int index)
{
    LuaCamera *camera = luaL_checkudata(L, index, "malvado.camera");
    load_camera(L, camera);
    return camera;
}

static void
camera_stop_following(lua_State *L, LuaCamera *camera)
{
    if (camera->target_ref >= 0)
        luaL_unref(L, LUA_REGISTRYINDEX, camera->target_ref);
    camera->target_ref = LUA_NOREF;
    camera->target = (MvProcessRef){0};
}

static int
camera_destroy(lua_State *L)
{
    check_arity(L, 1, 1, "camera_destroy(camera)");
    LuaCamera *camera = luaL_checkudata(L, 1, "malvado.camera");
    camera_stop_following(L, camera);
    if (engine.context && camera->reference.id)
        (void)mv_camera_close(engine.context, camera->reference);
    camera->closed = 1;
    return 0;
}

static int
camera_gc(lua_State *L)
{
    LuaCamera *camera = luaL_checkudata(L, 1, "malvado.camera");
    if (camera->owned) return camera_destroy(L);
    camera_stop_following(L, camera);
    return 0;
}

static int
camera_create(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "viewport", "zoom"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    double x, y, zoom;
    if (!render_number(L, 1, "x", 0, &x) || !render_number(L, 1, "y", 0, &y))
        return luaL_error(L, "invalid camera position");
    if (!render_number(L, 1, "zoom", 1, &zoom) ||
        zoom < MV_CAMERA_MIN_ZOOM || zoom > MV_CAMERA_MAX_ZOOM)
        return luaL_error(L, "invalid camera zoom");
    MvCameraViewport viewport, *view = NULL;
    raw_option(L, 1, "viewport");
    if (!lua_isnil(L, -1)) {
        LuaRegion *region = luaL_checkudata(L, -1, "malvado.region");
        viewport = (MvCameraViewport){region->x, region->y, region->width, region->height};
        view = &viewport;
    }
    lua_pop(L, 1);
    MvCamera value;
    if (!mv_camera_init(&value, x, y, view) || !mv_camera_set_zoom(&value, zoom))
        return luaL_error(L, "invalid camera position, viewport, or zoom");
    LuaCamera *camera = lua_newuserdatauv(L, sizeof(*camera), 0);
    *camera = (LuaCamera){.value = value, .target_ref = LUA_NOREF};
    luaL_setmetatable(L, "malvado.camera");
    if (mv_camera_create(engine.context, value, &camera->reference) != MV_OK)
        return luaL_error(L, "could not create camera");
    camera->owned = 1;
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.cameras");
    lua_pushvalue(L, -2);
    lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1);
    lua_pop(L, 1);
    return 1;
}

static int
camera_set(lua_State *L)
{
    int explicit = lua_gettop(L) == 3;
    if (!explicit && lua_gettop(L) != 2)
        return luaL_error(L, "expected camera_set(x, y) or camera_set(camera, x, y)");
    LuaCamera *camera = explicit ? check_camera(L, 1) : &engine.main_camera;
    load_camera(L, camera);
    double x = check_number(L, explicit ? 2 : 1);
    double y = check_number(L, explicit ? 3 : 2);
    if (!mv_camera_set(&camera->value, x, y))
        return luaL_error(L, "invalid camera position");
    if (mv_camera_put(engine.context, camera->reference, camera->value) != MV_OK)
        return luaL_error(L, "camera is destroyed");
    camera_stop_following(L, camera);
    return 0;
}

static int
camera_move(lua_State *L)
{
    int explicit = lua_gettop(L) == 3;
    if (!explicit && lua_gettop(L) != 2)
        return luaL_error(L, "expected camera_move(dx, dy) or camera_move(camera, dx, dy)");
    LuaCamera *camera = explicit ? check_camera(L, 1) : &engine.main_camera;
    load_camera(L, camera);
    double x = check_number(L, explicit ? 2 : 1);
    double y = check_number(L, explicit ? 3 : 2);
    if (!mv_camera_move(&camera->value, x, y))
        return luaL_error(L, "invalid camera movement");
    if (mv_camera_put(engine.context, camera->reference, camera->value) != MV_OK)
        return luaL_error(L, "camera is destroyed");
    camera_stop_following(L, camera);
    return 0;
}

static int
camera_position(lua_State *L)
{
    check_arity(L, 0, 1, "camera_position(camera?)");
    LuaCamera *camera = lua_isnoneornil(L, 1) ? &engine.main_camera : check_camera(L, 1);
    load_camera(L, camera);
    lua_pushnumber(L, camera->value.x);
    lua_pushnumber(L, camera->value.y);
    return 2;
}

static int
camera_set_zoom(lua_State *L)
{
    int explicit = lua_gettop(L) == 2;
    if (!explicit && lua_gettop(L) != 1)
        return luaL_error(L, "expected camera_set_zoom(zoom) or camera_set_zoom(camera, zoom)");
    LuaCamera *camera = explicit ? check_camera(L, 1) : &engine.main_camera;
    load_camera(L, camera);
    double zoom = check_number(L, explicit ? 2 : 1);
    if (!mv_camera_set_zoom(&camera->value, zoom))
        return luaL_error(L, "invalid camera zoom");
    if (mv_camera_put(engine.context, camera->reference, camera->value) != MV_OK)
        return luaL_error(L, "camera is destroyed");
    return 0;
}

static int
camera_zoom(lua_State *L)
{
    check_arity(L, 0, 1, "camera_zoom(camera?)");
    LuaCamera *camera = lua_isnoneornil(L, 1) ? &engine.main_camera : check_camera(L, 1);
    load_camera(L, camera);
    double zoom;
    if (!mv_camera_zoom(&camera->value, &zoom))
        return luaL_error(L, "invalid camera zoom");
    lua_pushnumber(L, zoom);
    return 1;
}

static int
camera_to_world(lua_State *L)
{
    int explicit = lua_gettop(L) == 3;
    if (!explicit && lua_gettop(L) != 2)
        return luaL_error(L, "expected camera_to_world(x, y) or camera_to_world(camera, x, y)");
    LuaCamera *camera = explicit ? check_camera(L, 1) : &engine.main_camera;
    load_camera(L, camera);
    double screen_x = check_number(L, explicit ? 2 : 1);
    double screen_y = check_number(L, explicit ? 3 : 2);
    double x, y;
    if (!mv_camera_to_world(&camera->value, screen_x, screen_y, &x, &y))
        return luaL_error(L, "invalid camera conversion");
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

static int
camera_to_screen(lua_State *L)
{
    int explicit = lua_gettop(L) == 3;
    if (!explicit && lua_gettop(L) != 2)
        return luaL_error(L, "expected camera_to_screen(x, y) or camera_to_screen(camera, x, y)");
    LuaCamera *camera = explicit ? check_camera(L, 1) : &engine.main_camera;
    load_camera(L, camera);
    double world_x = check_number(L, explicit ? 2 : 1);
    double world_y = check_number(L, explicit ? 3 : 2);
    double x, y;
    if (!mv_camera_to_screen(&camera->value, world_x, world_y, &x, &y))
        return luaL_error(L, "invalid camera conversion");
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

static int
camera_follow(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments != 1 && arguments != 2)
        return luaL_error(L, "expected camera_follow(target) or camera_follow(camera, target)");
    LuaCamera *camera = arguments == 2 ? check_camera(L, 1) : &engine.main_camera;
    int target = arguments;
    lua_Integer id = check_process_id(L, target);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK)
        return luaL_error(L, "camera target is no longer alive");
    lua_pushvalue(L, target);
    int reference = luaL_ref(L, LUA_REGISTRYINDEX);
    if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK) {
        luaL_unref(L, LUA_REGISTRYINDEX, reference);
        return luaL_error(L, "camera target is no longer alive");
    }
    camera_stop_following(L, camera);
    camera->target_ref = reference;
    camera->target = ((LuaSelf *)lua_touserdata(L, target))->reference;
    return 0;
}

static void
update_camera(lua_State *L, LuaCamera *camera)
{
    if (camera->closed || camera->target_ref < 0) return;
    if (mv_camera_get(engine.context, camera->reference, &camera->value) != MV_OK) {
        camera_stop_following(L, camera);
        camera->closed = 1;
        return;
    }
    MvCamera next = camera->value;
    if (mv_camera_follow_step(&next, engine.context, &camera->target,
                              engine.game_width, engine.game_height) != MV_OK)
        return;
    if (!camera->target.id) {
        camera_stop_following(L, camera);
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, camera->target_ref);
    LuaSelf *target = luaL_testudata(L, -1, "malvado.process");
    if (!target) {
        lua_pop(L, 1);
        camera_stop_following(L, camera);
        return;
    }
    lua_getiuservalue(L, -1, 1);
    if (lua_istable(L, -1)) {
        refresh_process_transform(L, target, -1);
        raw_option(L, -1, "x");
        raw_option(L, -2, "y");
        int valid = (lua_isnil(L, -2) || lua_type(L, -2) == LUA_TNUMBER) &&
                    (lua_isnil(L, -1) || lua_type(L, -1) == LUA_TNUMBER);
        double x = lua_isnil(L, -2) ? 0 : lua_tonumber(L, -2);
        double y = lua_isnil(L, -1) ? 0 : lua_tonumber(L, -1);
        if (valid && isfinite(x) && isfinite(y)) {
            (void)mv_camera_put(engine.context, camera->reference, next);
            camera->value = next;
        }
        lua_pop(L, 2);
    }
    lua_pop(L, 2);
}

static void
update_cameras(lua_State *L)
{
    if (!refresh_window_size())
        return;
    if (!lua_checkstack(L, 10)) {
        engine.failed = 1;
        return;
    }
    update_camera(L, &engine.main_camera);
    lua_getfield(L, LUA_REGISTRYINDEX, "malvado.cameras");
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        LuaCamera *camera = luaL_testudata(L, -1, "malvado.camera");
        if (camera) update_camera(L, camera);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

/* Spawn appends increasing native IDs; tick cleanup preserves survivor order.
 * Keep ordered rendering O(n log n) without a second slot map or allocation. */
static int
compare_render_id(const void *key, const void *entry)
{
    MvProcessId id = *(const MvProcessId *)key;
    MvProcessId candidate = (MvProcessId)((const Process *)entry)->id;
    return (id > candidate) - (id < candidate);
}

/* Lua prepares descriptors only. The native pass owns depth, projection,
 * clipping, graph selection and graph-before-command drawing for every process.
 * The same owner-thread preparation safe point also collects the collision
 * worlds retained by process `world` fields for the managed debug overlay.
 * Each collected userdata moves into a frame-local table so the strong
 * reference survives any GC run by later descriptor preparation; the raw
 * native pointer is stored only for deduplication and re-read at draw time. */
typedef struct {
    const MvCollisionWorld *world;
    MvProcessRef projection;
    int slot;
} CollectedWorld;
enum { COLLECTED_WORLD_CAP = 64 };
typedef struct {
    lua_State *L;
    int collect;
    int refs_slot;
    CollectedWorld *worlds;
    size_t *count;
} RenderPass;

static void
collect_render_world(RenderPass *pass, MvProcessRef reference)
{
    /* Deduplicate by native pointer: several processes can retain one world,
     * and the first projection in draw order wins. Moving the userdata into
     * the frame-local table keeps the world alive for this frame even when
     * later preparation callbacks run GC. */
    lua_State *L = pass->L;
    raw_option(L, lua_gettop(L) - 1, "world");
    MvCollisionWorld **world = luaL_testudata(L, -1, "malvado.collision_world");
    if (world && *world) {
        size_t index = 0;
        while (index < *pass->count && pass->worlds[index].world != *world)
            ++index;
        if (index == *pass->count && *pass->count < COLLECTED_WORLD_CAP) {
            /* lua_rawseti pops the userdata into the strong-reference table. */
            int slot = (int)*pass->count + 1;
            lua_rawseti(L, pass->refs_slot, slot);
            pass->worlds[(*pass->count)++] = (CollectedWorld){*world, reference, slot};
            return;
        }
    }
    lua_pop(L, 1);
}

static int
prepare_process_graph(MvProcessRef reference, void *user)
{
    RenderPass *pass = user;
    lua_State *L = pass->L;
    Process *process = engine.count ? bsearch(&reference.id, engine.items,
        engine.count, sizeof(*engine.items), compare_render_id) : NULL;
    if (!process) return 1;
    /* Descriptor refresh may allocate and run GC. Do not keep a slot pointer
     * across it: finalizers can append processes and move engine.items. */
    int hide_image = process->legacy_frame || process->first;
    int self_ref = process->self_ref;
    lua_rawgeti(L, LUA_REGISTRYINDEX, self_ref);
    LuaSelf *self = lua_touserdata(L, -1);
    lua_getiuservalue(L, -1, 1);
    int fields = lua_gettop(L);
    refresh_process_transform(L, self, fields);
    raw_option(L, fields, "graph");
    int image = luaL_testudata(L, -1, "malvado.image") != NULL;
    if (pass->collect)
        collect_render_world(pass, reference);
    double x, y, angle, scale;
    int visible = !(image && hide_image) &&
        render_number(L, fields, "x", 0, &x) &&
        render_number(L, fields, "y", 0, &y) &&
        render_number(L, fields, "angle", 0, &angle) &&
        render_number(L, fields, "size", 1, &scale) && scale > 0;
    lua_pop(L, 3);
    return visible;
}

static void
render(void)
{
    lua_State *L = engine.L;
    if (!lua_checkstack(L, 9)) {
        engine.failed = 1;
        return;
    }
    uint32_t debug = 0;
    (void)mv_debug_config(engine.context, &debug);
    CollectedWorld worlds[COLLECTED_WORLD_CAP];
    size_t world_count = 0;
    /* No table is allocated while the world layer is off. While it is on, the
     * table stays on the stack for the whole frame and is popped before texts,
     * so each stored userdata reference is strong for exactly one frame. */
    int world_refs = 0;
    if (debug & MV_DEBUG_WORLD) {
        lua_newtable(L);
        world_refs = lua_gettop(L);
    }
    RenderPass pass = {L, (debug & MV_DEBUG_WORLD) != 0, world_refs, worlds, &world_count};
    mv_window_begin(engine.draw.background);
    if (!malvado_window_draw_process_graphics(engine.context, prepare_process_graph, &pass))
        engine.failed = 1;
    /* Draw collected worlds synchronously, still inside this frame. Later
     * preparation callbacks can run GC; the frame-local table above kept
     * every collected userdata strongly referenced, so each stored native
     * pointer is still valid here. Re-read the pointer from the live
     * userdata and skip closed worlds. The native overlay retains nothing. */
    for (size_t i = 0; i < world_count; ++i) {
        lua_rawgeti(L, world_refs, pass.worlds[i].slot);
        MvCollisionWorld **world = luaL_testudata(L, -1, "malvado.collision_world");
        if (world && *world)
            (void)mv_window_draw_world(engine.context, *world,
                                       &pass.worlds[i].projection);
        lua_pop(L, 1);
    }
    if (world_refs)
        lua_pop(L, 1);
    render_texts(L);
    (void)mv_window_draw_fade(engine.fade.fade.current);
    (void)mv_window_draw_debug_hud(engine.context);
    if (debug_frame_hook) {
        malvado_window_present();
        mv_window_flush();
        debug_frame_hook(debug_frame_user);
    }
    mv_window_end();
}

static void
validate_start_options(lua_State *L, int index, int allow_init)
{
    int has_game_width = 0, has_game_height = 0;
    if (lua_getmetatable(L, index))
        luaL_error(L, "game table must not have a metatable");
    lua_pushnil(L);
    while (lua_next(L, index)) {
        if (lua_type(L, -2) != LUA_TSTRING)
            luaL_error(L, "game option names must be strings");
        size_t length;
        const char *key = lua_tolstring(L, -2, &length);
        if (strlen(key) != length)
            luaL_error(L, "invalid game option name");
        if (strcmp(key, "width") == 0 || strcmp(key, "height") == 0) {
            if (!valid_window_dimension(L, -1))
                luaL_error(L, "invalid game dimension: %s", key);
        } else if (strcmp(key, "title") == 0) {
            size_t title_length;
            if (lua_type(L, -1) != LUA_TSTRING)
                luaL_error(L, "game title must be a string");
            const char *title = lua_tolstring(L, -1, &title_length);
            if (strlen(title) != title_length)
                luaL_error(L, "game title contains a zero byte");
        } else if (strcmp(key, "app_id") == 0) {
            size_t id_length;
            const char *id = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &id_length) : NULL;
            if (!id || strlen(id) != id_length || mv_storage_validate_app_id(id) != MV_STORAGE_OK)
                luaL_error(L, "app_id must be a portable application identity");
        } else if (strcmp(key, "resizable") == 0) {
            if (lua_type(L, -1) != LUA_TBOOLEAN)
                luaL_error(L, "game resizable must be a boolean");
        } else if (strcmp(key, "window_mode") == 0) {
            (void)check_window_mode(L, -1);
        } else if (strcmp(key, "game_width") == 0 || strcmp(key, "game_height") == 0) {
            if (strcmp(key, "game_width") == 0) has_game_width = 1;
            else has_game_height = 1;
            if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 1 ||
                lua_tointeger(L, -1) > MV_GAME_RESOLUTION_MAX_AXIS)
                luaL_error(L, "invalid game resolution dimension: %s", key);
        } else if (strcmp(key, "scale_mode") == 0) {
            size_t length = 0;
            const char *scale = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : NULL;
            if (!scale || !((length == 7 && memcmp(scale, "integer", 7) == 0) ||
                            (length == 3 && memcmp(scale, "fit", 3) == 0)))
                luaL_error(L, "scale_mode must be 'integer' or 'fit'");
        } else if (strcmp(key, "fps") == 0) {
            if (!valid_process_fps(L, -1))
                luaL_error(L, "game fps must be an integer in 0..60");
        } else if (allow_init && strcmp(key, "assets_dir") == 0) {
            if (lua_type(L, -1) != LUA_TSTRING)
                luaL_error(L, "game assets_dir must be a string");
            (void)check_asset_path(L, -1);
        } else if (allow_init && strcmp(key, "init") == 0) {
            if (!lua_isfunction(L, -1))
                luaL_error(L, "game init must be a function");
        } else if (strcmp(key, "debug") == 0) {
            uint32_t mask, enabled;
            debug_value(L, -1, &mask, &enabled);
        } else {
            luaL_error(L, "unknown game option: %s", key);
        }
        lua_pop(L, 1);
    }
    if (has_game_width != has_game_height)
        luaL_error(L, "game_width and game_height must be provided together");
}

static int
start(lua_State *L)
{
    check_arity(L, 1, 2, "start(init, options?)");
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (engine.started)
        return luaL_error(L, "start() can only be called once");
    if (!lua_isnoneornil(L, 2))
        luaL_checktype(L, 2, LUA_TTABLE);
    if (lua_istable(L, 2))
        validate_start_options(L, 2, 0);
    lua_Integer w = startup_has_width ? startup_width : 800;
    lua_Integer h = startup_has_height ? startup_height : 600;
    lua_Integer fps = startup_has_fps ? startup_fps : 0;
    MvWindowMode mode = startup_has_window_mode ? startup_window_mode : MV_WINDOW_MODE_WINDOWED;
    int resizable = startup_has_resizable ? startup_resizable : 1;
    MvGameResolution game = startup_game_resolution;
    int has_game = startup_has_game_resolution;
    int scale_override = 0;
    const char *title = startup_title ? startup_title : startup_name ? startup_name : "Malvado";
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "fps");
        if (!lua_isnil(L, -1)) fps = lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "width");
        if (!lua_isnil(L, -1)) w = lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "height");
        if (!lua_isnil(L, -1)) h = lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "title");
        if (!lua_isnil(L, -1))
            title = luaL_checkstring(L, -1);
        lua_getfield(L, 2, "window_mode");
        if (!lua_isnil(L, -1)) mode = check_window_mode(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "resizable");
        if (!lua_isnil(L, -1)) resizable = lua_toboolean(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "game_width");
        if (!lua_isnil(L, -1)) { game.width = (int)lua_tointeger(L, -1); has_game = 1; }
        lua_pop(L, 1);
        lua_getfield(L, 2, "game_height");
        if (!lua_isnil(L, -1)) { game.height = (int)lua_tointeger(L, -1); has_game = 1; }
        lua_pop(L, 1);
        lua_getfield(L, 2, "scale_mode");
        if (!lua_isnil(L, -1)) {
            scale_override = 1;
            game.scale_mode = strcmp(lua_tostring(L, -1), "fit") == 0 ? MV_SCALE_FIT : MV_SCALE_INTEGER;
        }
        lua_pop(L, 1);
    }
    if (startup_has_cli_window_mode) mode = startup_cli_window_mode;
    if (w <= 0 || h <= 0 || w > INT_MAX || h > INT_MAX)
        return luaL_error(L, "window dimensions must be positive integers in range");
    if (has_game && (!game.width || !game.height))
        return luaL_error(L, "game_width and game_height must be provided together");
    if (scale_override && !has_game)
        return luaL_error(L, "scale_mode requires game_width and game_height");
    if (has_game && !mv_game_resolution_valid(&game))
        return luaL_error(L, "invalid game resolution");
#ifdef __ANDROID__
    if (has_game)
        return luaL_error(L, "virtual game resolution is not supported on Android");
#endif
    if (engine.headless && mode != MV_WINDOW_MODE_WINDOWED)
        return luaL_error(L, "non-windowed modes require a graphical backend");
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "debug");
        if (!lua_isnil(L, -1)) {
            uint32_t mask, enabled;
            debug_value(L, -1, &mask, &enabled);
            MvResult result = mv_debug_set(engine.context, mask, enabled);
            if (result != MV_OK) return luaL_error(L, "startup debug config failed (%d)", result);
        }
        lua_pop(L, 1);
    }
    if (engine.debug_override) {
        MvResult result = mv_debug_set(engine.context, engine.debug_override_mask,
                                       engine.debug_override_enabled);
        engine.debug_override = 0;
        if (result != MV_OK) return luaL_error(L, "startup debug override failed (%d)", result);
    }
    if (lua_istable(L, 2)) {
        raw_option(L, 2, "app_id");
        if (!lua_isnil(L, -1)) {
            if (engine.storage_used)
                return luaL_error(L, "configure app_id before accessing storage");
            size_t id_length = 0;
            const char *id = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &id_length) : NULL;
            if (!id || strlen(id) != id_length || mv_storage_validate_app_id(id) != MV_STORAGE_OK)
                return luaL_error(L, "app_id must be a portable application identity");
            MvStorageConfig config = {.app_id = id, .directory = startup_storage_directory};
#ifdef __ANDROID__
            config.android_internal_base = getenv("MALVADO_ANDROID_INTERNAL_DATA_PATH");
#endif
            MvStorage *storage = NULL;
            MvStorageStatus result = mv_storage_create(&config, &storage);
            if (result != MV_STORAGE_OK)
                return luaL_error(L, "app_id storage configuration: %s", mv_storage_status_message(result));
            malvado_context_set_storage(engine.context, storage, mv_storage_destroy);
        }
        lua_pop(L, 1);
    }
    engine.started = 1;
    engine.width = w;
    engine.height = h;
    engine.game_width = has_game ? game.width : w;
    engine.game_height = has_game ? game.height : h;
    engine.virtual_resolution = has_game;
    if (!engine.headless) {
        MvWindowOptions options = {(int)w, (int)h, title, mode};
        int opened = has_game ? (resizable ? mv_window_open_game(&options, &game) :
                                mv_window_open_game_resizable(&options, &game, 0)) :
                                (resizable ? mv_window_open_options(&options) :
                                 mv_window_open_options_resizable(&options, 0));
        if (!opened) {
            engine.failed = 1;
            return luaL_error(L, "could not open window");
        }
        engine.window = 1;
    }
    engine.default_fps = fps;
    engine.game_live = 1;
    lua_pushvalue(L, 1);
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        engine.game_live = 0;
        engine.failed = 1;
        return lua_error(L);
    }
    double last_time = engine.headless ? 0 : mv_platform_time();
    int alive = tick();
    if (debug_hook)
        debug_hook(debug_user);
    while (!engine.failed && alive && (engine.headless || !mv_window_should_close())) {
        maintain_audio(L);
        if (engine.paused) {
            if (!engine.headless) {
                render();
                if (watch_frame_hook && watch_frame_hook(watch_frame_user)) break;
            }
            if (debug_hook)
                debug_hook(debug_user);
            if (engine.step_requested) {
                engine.step_requested = 0;
                alive = tick();
                if (debug_hook)
                    debug_hook(debug_user);
            }
            /* Do not accumulate wall time spent paused. */
            if (!engine.headless)
                last_time = mv_platform_time();
            else if (engine.paused && !engine.step_requested)
                mv_platform_wait(0.001);
            continue;
        }
        if (engine.headless) {
            alive = tick();
            if (debug_hook)
                debug_hook(debug_user);
        } else {
            render();
            if (watch_frame_hook && watch_frame_hook(watch_frame_user)) break;
            double now = mv_platform_time();
            double elapsed = now - last_time;
            /* Preserve the old clock's neutral handling of bad/backward samples. */
            if (!isfinite(elapsed) || elapsed < 0) elapsed = 0;
            unsigned steps;
            if (mv_context_advance(engine.context, elapsed, &steps) != MV_OK) {
                engine.failed = 1;
                break;
            }
            last_time = now;
            for (unsigned i = 0; i < steps && alive && !engine.failed && !engine.paused; i++) {
                alive = tick();
                if (debug_hook)
                    debug_hook(debug_user);
            }
        }
    }
    engine.game_live = 0;
    if (engine.failed)
        return luaL_error(L, "process failed");
    return 0;
}

static int
empty_initializer(lua_State *L)
{
    (void)L;
    return 0;
}

static int
start_declared_game(lua_State *L)
{
    if (engine.started)
        return luaL_error(L, "game table returned after start()");
    validate_start_options(L, 1, 1);
    lua_pushcfunction(L, set_assets_dir);
    raw_option(L, 1, "assets_dir");
    if (lua_isnil(L, -1)) lua_pop(L, 2);
    else lua_call(L, 1, 0);
    lua_pushcfunction(L, start);
    lua_pushliteral(L, "init");
    lua_rawget(L, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushcfunction(L, empty_initializer);
    }
    lua_newtable(L);
    const char *options[] = {"width", "height", "title", "fps", "debug", "window_mode", "resizable", "app_id",
                             "game_width", "game_height", "scale_mode"};
    if (startup_has_width) { lua_pushinteger(L, startup_width); lua_setfield(L, -2, "width"); }
    if (startup_has_height) { lua_pushinteger(L, startup_height); lua_setfield(L, -2, "height"); }
    if (startup_has_game_resolution) {
        lua_pushinteger(L, startup_game_resolution.width); lua_setfield(L, -2, "game_width");
        lua_pushinteger(L, startup_game_resolution.height); lua_setfield(L, -2, "game_height");
        lua_pushstring(L, startup_game_resolution.scale_mode == MV_SCALE_FIT ? "fit" : "integer");
        lua_setfield(L, -2, "scale_mode");
    }
    if (startup_has_fps) { lua_pushinteger(L, startup_fps); lua_setfield(L, -2, "fps"); }
    if (startup_has_resizable) { lua_pushboolean(L, startup_resizable); lua_setfield(L, -2, "resizable"); }
    if (startup_title || startup_name) { lua_pushstring(L, startup_title ? startup_title : startup_name); lua_setfield(L, -2, "title"); }
    for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
        lua_pushstring(L, options[i]);
        lua_rawget(L, 1);
        if (!lua_isnil(L, -1)) lua_setfield(L, -2, options[i]);
        else lua_pop(L, 1);
    }
    lua_call(L, 2, 0);
    return 0;
}

static int
set_fps(lua_State *L)
{
    check_arity(L, 0, 1, "set_fps(fps)");
    if (!engine.game_live)
        return luaL_error(L, "set_fps() requires a running game");
    if (!valid_process_fps(L, 1))
        return luaL_argerror(L, 1, "fps must be an integer in 0..60");
    engine.default_fps = lua_tointeger(L, 1);
    return 0;
}

static int
time_seconds(lua_State *L)
{
    check_arity(L, 0, 0, "time_seconds()");
    double seconds;
    if (!mv_monotonic_time(&seconds))
        return luaL_error(L, "monotonic clock unavailable");
    lua_pushnumber(L, seconds);
    return 1;
}

static int game_ticks(lua_State *L)
{
    check_arity(L, 0, 0, "game_ticks()");
    uint64_t ticks;
    if (mv_game_ticks(engine.context, &ticks) != MV_OK)
        return luaL_error(L, "game clock requires a configured game");
    if (ticks > (uint64_t)LUA_MAXINTEGER) return luaL_error(L, "game tick count overflow");
    lua_pushinteger(L, (lua_Integer)ticks);
    return 1;
}

static int game_time_ms(lua_State *L)
{
    check_arity(L, 0, 0, "game_time_ms()");
    double ms;
    if (mv_game_time_ms(engine.context, &ms) != MV_OK)
        return luaL_error(L, "game clock unavailable");
    lua_pushnumber(L, ms);
    return 1;
}

static int time_ms(lua_State *L)
{
    check_arity(L, 0, 0, "time_ms()");
    double ms;
    if (mv_time_ms(&ms) != MV_OK) return luaL_error(L, "monotonic clock unavailable");
    lua_pushnumber(L, ms);
    return 1;
}

static double timing_duration(lua_State *L, int index)
{
    luaL_checktype(L, index, LUA_TNUMBER);
    double ms = lua_tonumber(L, index);
    if (!isfinite(ms) || ms < 0 ||
        (lua_isinteger(L, index) && lua_tointeger(L, index) > INT64_C(9007199254740992)))
        luaL_argerror(L, index, "expected a finite nonnegative duration in milliseconds within numeric bounds");
    return ms;
}

static int timing_wait(lua_State *L)
{
    check_arity(L, 1, 1, "wait(milliseconds)");
    if (!engine.active || L != engine.active_thread || !lua_isyieldable(L))
        return luaL_error(L, "wait() requires a yieldable process coroutine");
    double ms = timing_duration(L, 1);
    uint64_t token;
    MvResult result = mv_process_wait_deferred(engine.context, (MvProcessId)engine.active_id, ms, &token);
    if (result != MV_OK) return luaL_error(L, "cannot wait (error %d)", (int)result);
    return lua_yield(L, 0);
}

static MvTimer **timer_slot(lua_State *L)
{
    return luaL_checkudata(L, 1, "malvado.timer");
}

static int timer_gc(lua_State *L)
{
    MvTimer **slot = timer_slot(L);
    mv_timer_destroy(*slot);
    *slot = NULL;
    return 0;
}

static int timer_create(lua_State *L)
{
    check_arity(L, 1, 1, "timer_create(milliseconds)");
    double ms = timing_duration(L, 1);
    MvTimer **slot = lua_newuserdatauv(L, sizeof(*slot), 0);
    *slot = NULL;
    luaL_setmetatable(L, "malvado.timer");
    MvResult result = mv_timer_create(engine.context, ms, slot);
    if (result != MV_OK) return luaL_error(L, "cannot create timer (error %d)", (int)result);
    return 1;
}

static int timer_reset(lua_State *L)
{
    check_arity(L, 1, 2, "timer_reset(timer, milliseconds?)");
    MvTimer *timer = *timer_slot(L);
    double ms;
    const double *duration = NULL;
    if (!lua_isnoneornil(L, 2)) {
        ms = timing_duration(L, 2);
        duration = &ms;
    }
    MvResult result = mv_timer_reset(engine.context, timer, duration);
    if (result != MV_OK) return luaL_error(L, "cannot reset timer (error %d)", (int)result);
    return 0;
}

#define TIMER_QUERY(name, type, push) \
static int timer_##name(lua_State *L) \
{ \
    check_arity(L, 1, 1, "timer_" #name "(timer)"); \
    type value; \
    if (mv_timer_##name(engine.context, *timer_slot(L), &value) != MV_OK) \
        return luaL_error(L, "invalid timer for this game"); \
    push(L, value); \
    return 1; \
}
TIMER_QUERY(elapsed, double, lua_pushnumber)
TIMER_QUERY(remaining, double, lua_pushnumber)
TIMER_QUERY(finished, int, lua_pushboolean)
TIMER_QUERY(paused, int, lua_pushboolean)
#undef TIMER_QUERY

static int timer_pause(lua_State *L)
{
    check_arity(L, 1, 1, "timer_pause(timer)");
    if (mv_timer_pause(engine.context, *timer_slot(L)) != MV_OK)
        return luaL_error(L, "invalid timer for this game");
    return 0;
}

static int timer_resume(lua_State *L)
{
    check_arity(L, 1, 1, "timer_resume(timer)");
    MvResult result = mv_timer_resume(engine.context, *timer_slot(L));
    if (result != MV_OK) return luaL_error(L, "cannot resume timer (error %d)", (int)result);
    return 0;
}

static const luaL_Reg timer_methods[] = {
    {"elapsed", timer_elapsed}, {"remaining", timer_remaining}, {"finished", timer_finished},
    {"reset", timer_reset}, {"pause", timer_pause}, {"resume", timer_resume}, {"paused", timer_paused},
    {NULL, NULL}
};

static int
random_range(lua_State *L)
{
    check_arity(L, 2, 2, "rand(min, max)");
    lua_Integer minimum = check_integer(L, 1);
    lua_Integer maximum = check_integer(L, 2);
    if (minimum > maximum)
        return luaL_error(L, "minimum must not exceed maximum");
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushinteger(L, minimum);
    lua_pushinteger(L, maximum);
    lua_call(L, 2, 1);
    return 1;
}

static int
random_seed(lua_State *L)
{
    int argument_count = lua_gettop(L);
    if (argument_count > 1)
        return luaL_error(L, "rand_seed expects zero arguments or one integer seed");
    if (argument_count == 1 && !lua_isinteger(L, 1))
        return luaL_argerror(L, 1, "seed must be an integer");

    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, argument_count, 0);
    return 0;
}

static const struct { const char *name; const char *value; } api_constants[] = {
    {"KEY_A", "a"},
    {"KEY_B", "b"},
    {"KEY_C", "c"},
    {"KEY_D", "d"},
    {"KEY_E", "e"},
    {"KEY_F", "f"},
    {"KEY_G", "g"},
    {"KEY_H", "h"},
    {"KEY_I", "i"},
    {"KEY_J", "j"},
    {"KEY_K", "k"},
    {"KEY_L", "l"},
    {"KEY_M", "m"},
    {"KEY_N", "n"},
    {"KEY_O", "o"},
    {"KEY_P", "p"},
    {"KEY_Q", "q"},
    {"KEY_R", "r"},
    {"KEY_S", "s"},
    {"KEY_T", "t"},
    {"KEY_U", "u"},
    {"KEY_V", "v"},
    {"KEY_W", "w"},
    {"KEY_X", "x"},
    {"KEY_Y", "y"},
    {"KEY_Z", "z"},
    {"KEY_0", "0"},
    {"KEY_1", "1"},
    {"KEY_2", "2"},
    {"KEY_3", "3"},
    {"KEY_4", "4"},
    {"KEY_5", "5"},
    {"KEY_6", "6"},
    {"KEY_7", "7"},
    {"KEY_8", "8"},
    {"KEY_9", "9"},
    {"KEY_ESCAPE", "escape"},
    {"KEY_SPACE", "space"},
    {"KEY_LEFT", "left"},
    {"KEY_RIGHT", "right"},
    {"KEY_UP", "up"},
    {"KEY_DOWN", "down"},
    {"KEY_ENTER", "enter"},
    {"KEY_TAB", "tab"},
    {"KEY_BACKSPACE", "backspace"},
    {"MOUSE_LEFT", "left"},
    {"MOUSE_MIDDLE", "middle"},
    {"MOUSE_RIGHT", "right"},
    {"PAD_A", "a"},
    {"PAD_B", "b"},
    {"PAD_X", "x"},
    {"PAD_Y", "y"},
    {"PAD_UP", "up"},
    {"PAD_DOWN", "down"},
    {"PAD_LEFT", "left"},
    {"PAD_RIGHT", "right"},
    {"PAD_LB", "lb"},
    {"PAD_RB", "rb"},
    {"PAD_BACK", "back"},
    {"PAD_START", "start"},
    {"PAD_LEFT_X", "left_x"},
    {"PAD_LEFT_Y", "left_y"},
    {"PAD_RIGHT_X", "right_x"},
    {"PAD_RIGHT_Y", "right_y"},
    {"PAD_LEFT_TRIGGER", "left_trigger"},
    {"PAD_RIGHT_TRIGGER", "right_trigger"},
    {"SIGNAL_SLEEP", "sleep"},
    {"SIGNAL_FREEZE", "freeze"},
    {"SIGNAL_WAKEUP", "wakeup"},
    {"SIGNAL_KILL", "kill"},
    {"STATUS_RUNNING", "running"},
    {"STATUS_SLEEPING", "sleeping"},
    {"STATUS_FROZEN", "frozen"},
    {"STATUS_DEAD", "dead"},
    {"TEXT_ALIGN_LEFT", "left"},
    {"TEXT_ALIGN_CENTER", "center"},
    {"TEXT_ALIGN_RIGHT", "right"},
    {"SCALE_INTEGER", "integer"},
    {"SCALE_FIT", "fit"},
};

/* Each entry defines a Lua palette member and a global export. */
#define PALETTE_COLOR_LIST(X) \
    X(BLACK, 0, 0, 0, 255) \
    X(WHITE, 255, 255, 255, 255) \
    X(TRANSPARENT, 0, 0, 0, 0) \
    X(GRAY, 128, 128, 128, 255) \
    X(LIGHT_GRAY, 211, 211, 211, 255) \
    X(DARK_GRAY, 64, 64, 64, 255) \
    X(RED, 255, 0, 0, 255) \
    X(GREEN, 0, 255, 0, 255) \
    X(BLUE, 0, 0, 255, 255) \
    X(YELLOW, 255, 255, 0, 255) \
    X(CYAN, 0, 255, 255, 255) \
    X(MAGENTA, 255, 0, 255, 255) \
    X(ORANGE, 255, 165, 0, 255) \
    X(PURPLE, 128, 0, 128, 255) \
    X(PINK, 255, 192, 203, 255) \
    X(BROWN, 165, 42, 42, 255)

static const char *const global_names[] = {
    "rgb", "rgba", "hsv", "hsl", "color_from_hex", "color_to_hex", "color_to_hsv", "color_to_hsl",
    "color_lerp", "color_lighten", "color_darken", "color_grayscale", "color_with_alpha",
    "palette_create", "palette_size", "palette_get", "palette_set", "palette_colors", "palette_clone", "palette_find", "palette_rotate",
    "game_args",
    "game_info",
    "set_debug", "debug_config",
    "camera_create", "camera_set", "camera_move", "camera_follow", "camera_position", "camera_destroy",
    "camera_set_zoom", "camera_zoom", "camera_to_world", "camera_to_screen",
    "collision", "world_create", "world_add_rect", "world_overlap", "world_sweep",
    "collision_contains", "collision_raycast", "process_query", "process_raycast",
    "world_raycast", "world_overlap_all", "world_get_rect", "world_update_rect",
    "world_remove_rect", "world_rects",
    "world_collision", "world_move",
    "rect", "circle", "region", "scroll",
    "rect_overlaps",
    "rect_contains",
    "process",
    "advance", "move", "move_towards", "turn", "turn_towards",
    "distance", "angle_between", "direction",
    "lerp", "inverse_lerp", "clamp", "wrap", "remap", "approach",
    "normalize_angle", "lerp_angle", "angle_difference", "angle_towards", "displacement",
    "spawn",
    "find",
    "children",
    "descendants",
    "snapshot",
    "frame",
    "signal",
    "signal_tree",
    "set_priority",
    "get_priority",
    "kill",
    "alive",
    "kill_tree",
    "status",
    "send",
    "recv",
    "start",
    "set_fps",
    "set_title",
    "set_window_size",
    "window_size",
    "window_resized",
    "game_size",
    "window_to_game",
    "SCALE_INTEGER", "SCALE_FIT",
    "set_window_mode", "window_mode",
    "window_position", "set_window_position", "window_center", "window_minimize",
    "window_maximize", "window_restore", "window_state", "window_focused",
    "WINDOW_MODE_WINDOWED", "WINDOW_MODE_BORDERLESS", "WINDOW_MODE_FULLSCREEN",
    "set_color",
    "fade_to",
    "fade_active",
    "fade_color",
    "time_seconds",
    "game_time_ms", "game_ticks", "time_ms", "wait",
    "timer_create", "timer_elapsed", "timer_remaining", "timer_finished",
    "timer_reset", "timer_pause", "timer_resume", "timer_paused",
    "clear_screen",
    "key",
    "key_pressed",
    "key_released",
    "mouse_position",
    "mouse_game_position",
    "mouse_button",
    "mouse_pressed",
    "mouse_released",
    "pad_connected",
    "pad_button",
    "pad_pressed",
    "pad_released",
    "pad_axis",
    "text_input_next",
    "text_input_set_keyboard",
    "load_sound",
    "play_sound",
    "stop_sound",
    "pause_sound",
    "resume_sound",
    "sound_playing",
    "sound_volume",
    "load_music",
    "music_playing",
    "music_volume",
    "draw_text",
    "animation",
    "animation_sample",
    "animation_elapsed",
    "animation_finished",
    "graph",
    "set_assets_dir",
    "get_assets_dir",
    "asset_read",
    "json_encode", "json_decode", "json_array",
    "JSON_NULL",
    "storage_dir", "storage_read", "storage_write", "storage_exists",
    "storage_delete", "storage_list", "storage_mkdir",
    "load_asset",
    "load_image",
    "load_indexed_image",
    "image_size",
    "image_create",
    "image_clone",
    "image_crop",
    "image_is_mutable",
    "image_get_pixel",
    "image_set_pixel",
    "image_clear",
    "image_fill",
    "image_get_pixels",
    "image_set_pixels",
    "image_blit",
    "image_encode",
    "image_save",
    "draw_image",
    "parse_atlas",
    "parse_aseprite",
    "atlas_sprite_info",
    "atlas_sprite_id",
    "atlas_animation_frame",
    "atlas_animation_color",
    "atlas_animation_repeats",
    "atlas_pivot_color",
    "fpg_count",
    "fpg_id_at",
    "fpg_palette",
    "fpg_gamma",
    "fpg_sprite",
    "fpg_point",
    "fpg_rgba",
    "fpg_image",
    "fpg_png",
    "fpg_json",
    "manifest_count",
    "manifest_id_at",
    "manifest_transparent_zero",
    "manifest_palette",
    "manifest_gamma",
    "manifest_sprite",
    "manifest_point",
    "draw_sprite",
    "font",
    "load_font",
    "write",
    "change_text",
    "delete_text",
    "text_size",
    "log",
    "set_log_level",
    "log_level",
    "debug_stats",
    "LOG_TRACE", "LOG_DEBUG", "LOG_INFO", "LOG_WARN", "LOG_ERROR", "LOG_OFF",
    "fade_off",
    "fade_on",
    "draw_rect",
    "draw_circle",
    "draw_line",
    "draw_point",
    "draw_triangle",
    "draw_ellipse",
    "draw_polygon",
    "draw_polyline",
    "draw_arc",
    "draw_sector",
    "draw_bezier",
    "rand",
    "rand_seed",
    "play_music",
    "update_music",
    "stop_music",
    "pause_music",
    "resume_music",
    "KEY_A",
    "KEY_B",
    "KEY_C",
    "KEY_D",
    "KEY_E",
    "KEY_F",
    "KEY_G",
    "KEY_H",
    "KEY_I",
    "KEY_J",
    "KEY_K",
    "KEY_L",
    "KEY_M",
    "KEY_N",
    "KEY_O",
    "KEY_P",
    "KEY_Q",
    "KEY_R",
    "KEY_S",
    "KEY_T",
    "KEY_U",
    "KEY_V",
    "KEY_W",
    "KEY_X",
    "KEY_Y",
    "KEY_Z",
    "KEY_0",
    "KEY_1",
    "KEY_2",
    "KEY_3",
    "KEY_4",
    "KEY_5",
    "KEY_6",
    "KEY_7",
    "KEY_8",
    "KEY_9",
    "KEY_ESCAPE",
    "KEY_SPACE",
    "KEY_LEFT",
    "KEY_RIGHT",
    "KEY_UP",
    "KEY_DOWN",
    "KEY_ENTER",
    "KEY_TAB",
    "KEY_BACKSPACE",
    "MOUSE_LEFT",
    "MOUSE_MIDDLE",
    "MOUSE_RIGHT",
    "PAD_A",
    "PAD_B",
    "PAD_X",
    "PAD_Y",
    "PAD_UP",
    "PAD_DOWN",
    "PAD_LEFT",
    "PAD_RIGHT",
    "PAD_LB",
    "PAD_RB",
    "PAD_BACK",
    "PAD_START",
    "PAD_LEFT_X",
    "PAD_LEFT_Y",
    "PAD_RIGHT_X",
    "PAD_RIGHT_Y",
    "PAD_LEFT_TRIGGER",
    "PAD_RIGHT_TRIGGER",
    "SIGNAL_SLEEP",
    "SIGNAL_FREEZE",
    "SIGNAL_WAKEUP",
    "SIGNAL_KILL",
    "STATUS_RUNNING",
    "STATUS_SLEEPING",
    "STATUS_FROZEN",
    "STATUS_DEAD",
    "TEXT_ALIGN_LEFT",
    "TEXT_ALIGN_CENTER",
    "TEXT_ALIGN_RIGHT",
#define PALETTE_NAME(name, r, g, b, a) #name,
    PALETTE_COLOR_LIST(PALETTE_NAME)
#undef PALETTE_NAME
    NULL
};

static int
game_info(lua_State *L)
{
    if (lua_gettop(L) != 0) return luaL_error(L, "expected game_info()");
    MvGameInfo info;
    if (mv_game_info(engine.context, &info) != MV_OK)
        return luaL_error(L, "could not read game information");
    lua_newtable(L);
    if (info.name) { lua_pushstring(L, info.name); lua_setfield(L, -2, "name"); }
    if (info.version) { lua_pushstring(L, info.version); lua_setfield(L, -2, "version"); }
    if (info.id) { lua_pushstring(L, info.id); lua_setfield(L, -2, "id"); }
    return 1;
}

static void
push_palette(lua_State *L)
{
    static const struct { const char *name; MvColor color; } colors[] = {
#define PALETTE_ENTRY(name, r, g, b, a) {#name, {r, g, b, a}},
        PALETTE_COLOR_LIST(PALETTE_ENTRY)
#undef PALETTE_ENTRY
    };
    luaL_newmetatable(L, "malvado.color");
    lua_pushcfunction(L, constant_color_index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, constant_color_newindex);
    lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    lua_createtable(L, 0, (int)(sizeof(colors) / sizeof(colors[0])));
    for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {
        MvColor *value = lua_newuserdatauv(L, sizeof(*value), 0);
        *value = colors[i].color;
        luaL_setmetatable(L, "malvado.color");
        lua_setfield(L, -2, colors[i].name);
    }
}
#undef PALETTE_COLOR_LIST

static int
spawn_process(lua_State *L)
{
    check_arity(L, 1, 3, "spawn(constructor, fields?, options?)");
    if (!lua_iscfunction(L, 1) || lua_tocfunction(L, 1) != create_process)
        return luaL_error(L, "expected a process constructor");
    lua_settop(L, 3);
    lua_call(L, 2, 1);
    return 1;
}

static int
call_process_namespace(lua_State *L)
{
    lua_remove(L, 1);
    return define_process(L);
}

static void
validate_collision_fields(lua_State *L, int index, const char *const *fields, const char *kind)
{
    index = lua_absindex(L, index);
    luaL_checktype(L, index, LUA_TTABLE);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        size_t length = 0;
        const char *name = lua_type(L, -2) == LUA_TSTRING ? lua_tolstring(L, -2, &length) : NULL;
        const char *const *field = fields;
        if (name && strlen(name) == length) {
            while (*field && strcmp(name, *field) != 0)
                ++field;
        }
        if (!name || strlen(name) != length || !*field)
            luaL_error(L, "unknown %s field", kind);
        lua_pop(L, 1);
    }
}

static double
number_field(lua_State *L, int index, const char *name, double fallback, int required)
{
    raw_option(L, index, name);
    if ((required || !lua_isnil(L, -1)) && lua_type(L, -1) != LUA_TNUMBER)
        luaL_error(L, "%s must be a number", name);
    double value = lua_isnil(L, -1) ? fallback : lua_tonumber(L, -1);
    lua_pop(L, 1);
    return value;
}

static double
optional_number_field(lua_State *L, int index, const char *name, double fallback)
{
    return number_field(L, index, name, fallback, 0);
}

static MvRect
check_rect(lua_State *L, int index)
{
    static const char *const fields[] = {"x", "y", "width", "height", NULL};
    validate_collision_fields(L, index, fields, "rectangle");
    MvRect rect = {
        number_field(L, index, "x", 0, 1),
        number_field(L, index, "y", 0, 1),
        number_field(L, index, "width", 0, 1),
        number_field(L, index, "height", 0, 1)
    };
    return rect;
}

static int
rect_overlaps(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 2, "expected two rectangle tables");
    MvRect a = check_rect(L, 1);
    MvRect b = check_rect(L, 2);
    int result = mv_rect_overlaps(a, b);
    if (result < 0)
        return luaL_error(L, "invalid rectangle");
    lua_pushboolean(L, result);
    return 1;
}

static int
rect_contains(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected a rectangle table and a point");
    MvRect rect = check_rect(L, 1);
    luaL_checktype(L, 2, LUA_TNUMBER);
    luaL_checktype(L, 3, LUA_TNUMBER);
    double x = lua_tonumber(L, 2);
    double y = lua_tonumber(L, 3);
    int result = mv_rect_contains(rect, x, y);
    if (result < 0)
        return luaL_error(L, "invalid rectangle or point");
    lua_pushboolean(L, result);
    return 1;
}


static int
collision_shape(lua_State *L)
{
    static const char *const circle_fields[] = {"radius", "offset_x", "offset_y", NULL};
    static const char *const rect_fields[] = {"width", "height", "offset_x", "offset_y", NULL};
    luaL_argcheck(L, lua_gettop(L) == 1, 1, "expected a shape options table");
    MvCollisionKind kind = (MvCollisionKind)lua_tointeger(L, lua_upvalueindex(1));
    MvCollisionShape shape = {.kind = kind};
    if (kind == MV_COLLISION_CIRCLE) {
        validate_collision_fields(L, 1, circle_fields, "collision circle");
        shape.radius = number_field(L, 1, "radius", 0, 1);
    } else {
        validate_collision_fields(L, 1, rect_fields, "collision rectangle");
        shape.width = number_field(L, 1, "width", 0, 1);
        shape.height = number_field(L, 1, "height", 0, 1);
    }
    shape.offset_x = optional_number_field(L, 1, "offset_x", 0);
    shape.offset_y = optional_number_field(L, 1, "offset_y", 0);
    MvCollisionTransform identity = {0, 0, 0, 1};
    if (mv_collision_overlap(shape, identity, shape, identity) < 0)
        return luaL_error(L, "invalid collision shape");
    MvCollisionShape *stored = lua_newuserdatauv(L, sizeof(*stored), 0);
    *stored = shape;
    luaL_setmetatable(L, "malvado.collision_shape");
    return 1;
}

static MvCollisionTransform
collision_transform_fields(lua_State *L, int index)
{
    MvCollisionTransform result = {
        optional_number_field(L, index, "x", 0),
        optional_number_field(L, index, "y", 0),
        optional_number_field(L, index, "angle", 0),
        optional_number_field(L, index, "scale", 1)
    };
    return result;
}

static MvCollisionTransform
collision_transform(lua_State *L, int index)
{
    static const char *const fields[] = {"x", "y", "angle", "scale", NULL};
    if (lua_isnoneornil(L, index))
        return (MvCollisionTransform){0, 0, 0, 1};
    validate_collision_fields(L, index, fields, "collision transform");
    return collision_transform_fields(L, index);
}

static int
collision_overlap(lua_State *L)
{
    static const char *const fields[] = {"a", "b", NULL};
    luaL_argcheck(L, lua_gettop(L) <= 3, 3, "expected two shapes and optional transforms");
    MvCollisionShape *a = luaL_checkudata(L, 1, "malvado.collision_shape");
    MvCollisionShape *b = luaL_checkudata(L, 2, "malvado.collision_shape");
    MvCollisionTransform transform_a = {0, 0, 0, 1};
    MvCollisionTransform transform_b = {0, 0, 0, 1};
    if (!lua_isnone(L, 3)) {
        validate_collision_fields(L, 3, fields, "collision overlap");
        raw_option(L, 3, "a");
        transform_a = collision_transform(L, -1);
        lua_pop(L, 1);
        raw_option(L, 3, "b");
        transform_b = collision_transform(L, -1);
        lua_pop(L, 1);
    }
    int result = mv_collision_overlap(*a, transform_a, *b, transform_b);
    if (result < 0)
        return luaL_error(L, "invalid collision transform");
    lua_pushboolean(L, result);
    return 1;
}

static int
world_gc(lua_State *L)
{
    MvCollisionWorld **world = luaL_checkudata(L, 1, "malvado.collision_world");
    mv_collision_world_destroy(*world);
    *world = NULL;
    return 0;
}

static MvCollisionPoint
check_collision_point(lua_State *L, int index)
{
    static const char *const fields[] = {"x", "y", NULL};
    validate_collision_fields(L, index, fields, "collision point");
    return (MvCollisionPoint){number_field(L, index, "x", 0, 1),
                              number_field(L, index, "y", 0, 1)};
}

static void
set_collision_number(lua_State *L, const char *key, double value)
{
    lua_pushnumber(L, value);
    lua_setfield(L, -2, key);
}

static void
push_ray_hit(lua_State *L, MvCollisionRayHit hit)
{
    lua_createtable(L, 0, 7);
    set_collision_number(L, "x", hit.point_x);
    set_collision_number(L, "y", hit.point_y);
    set_collision_number(L, "normal_x", hit.normal_x);
    set_collision_number(L, "normal_y", hit.normal_y);
    set_collision_number(L, "distance", hit.distance);
    set_collision_number(L, "fraction", hit.fraction);
}

static int
collision_contains(lua_State *L)
{
    check_arity(L, 2, 3, "collision_contains(shape, point, transform?)");
    MvCollisionShape *shape = luaL_checkudata(L, 1, "malvado.collision_shape");
    MvCollisionPoint point = check_collision_point(L, 2);
    int rc = mv_collision_contains(*shape, collision_transform(L, 3), point);
    if (rc < 0) return luaL_error(L, "invalid collision geometry or point");
    lua_pushboolean(L, rc);
    return 1;
}

static int
collision_raycast(lua_State *L)
{
    check_arity(L, 3, 4, "collision_raycast(shape, from, to, transform?)");
    MvCollisionShape *shape = luaL_checkudata(L, 1, "malvado.collision_shape");
    MvCollisionPoint from = check_collision_point(L, 2), to = check_collision_point(L, 3);
    MvCollisionRayHit hit;
    int rc = mv_collision_raycast(*shape, collision_transform(L, 4), from, to, &hit);
    if (rc < 0) return luaL_error(L, "invalid collision geometry or ray");
    if (rc) push_ray_hit(L, hit);
    else lua_pushnil(L);
    return 1;
}

static MvCollisionWorld *
check_world(lua_State *L)
{
    MvCollisionWorld **world = luaL_checkudata(L, 1, "malvado.collision_world");
    if (!*world)
        luaL_error(L, "collision world is closed");
    return *world;
}

static int
world_create(lua_State *L)
{
    check_arity(L, 0, 0, "world_create()");
    MvCollisionWorld **world = lua_newuserdatauv(L, sizeof(*world), 0);
    *world = NULL;
    luaL_setmetatable(L, "malvado.collision_world");
    *world = mv_collision_world_create();
    if (!*world)
        return luaL_error(L, "cannot allocate collision world");
    return 1;
}

static int
world_add_rect(lua_State *L)
{
    check_arity(L, 2, 2, "world_add_rect(world, rectangle)");
    MvCollisionWorld *world = check_world(L);
    MvRect rect = check_rect(L, 2);
    size_t id;
    if (!mv_collision_world_add_rect(world, rect, &id))
        return luaL_error(L, "invalid rectangle or out of memory");
    lua_pushinteger(L, (lua_Integer)id);
    return 1;
}

static int
world_overlap(lua_State *L)
{
    check_arity(L, 2, 3, "world_overlap(world, shape, transform?)");
    MvCollisionWorld *world = check_world(L);
    MvCollisionShape *shape = luaL_checkudata(L, 2, "malvado.collision_shape");
    MvCollisionTransform transform = collision_transform(L, 3);
    size_t id;
    int result = mv_collision_world_query(world, *shape, transform, &id);
    if (result < 0)
        return luaL_error(L, "invalid collision transform");
    if (!result)
        lua_pushnil(L);
    else
        lua_pushinteger(L, (lua_Integer)id);
    return 1;
}

static int
world_raycast(lua_State *L)
{
    check_arity(L, 3, 3, "world_raycast(world, from, to)");
    MvCollisionWorld *world = check_world(L);
    MvCollisionPoint from = check_collision_point(L, 2), to = check_collision_point(L, 3);
    MvCollisionRayHit hit;
    int rc = mv_collision_world_raycast(world, from, to, &hit);
    if (rc < 0) return luaL_error(L, "invalid world ray");
    if (!rc) lua_pushnil(L);
    else {
        push_ray_hit(L, hit);
        lua_pushinteger(L, (lua_Integer)hit.id);
        lua_setfield(L, -2, "id");
    }
    return 1;
}

static void *
collision_result_buffer(lua_State *L, size_t count, size_t element_size)
{
    if (count > INT_MAX || count > SIZE_MAX / element_size)
        luaL_error(L, "too many collision results");
    return lua_newuserdatauv(L, count * element_size, 0);
}

static int
world_overlap_all(lua_State *L)
{
    check_arity(L, 2, 3, "world_overlap_all(world, shape, transform?)");
    MvCollisionWorld *world = check_world(L);
    MvCollisionShape *shape = luaL_checkudata(L, 2, "malvado.collision_shape");
    MvCollisionTransform at = collision_transform(L, 3);
    size_t capacity, total;
    MvResult rc = mv_collision_world_overlap_all(world, *shape, at, NULL, 0, &capacity);
    if (rc != MV_OK)
        return luaL_error(L, "invalid collision transform");
    size_t *ids = collision_result_buffer(L, capacity, sizeof(*ids));
    rc = mv_collision_world_overlap_all(world, *shape, at, ids, capacity, &total);
    if (rc == MV_OUT_OF_MEMORY)
        return luaL_error(L, "out of memory collecting world overlaps");
    if (rc != MV_OK || total > capacity)
        return luaL_error(L, "cannot collect world overlaps");
    lua_createtable(L, (int)total, 0);
    for (size_t i = 0; i < total; ++i) {
        lua_pushinteger(L, (lua_Integer)ids[i]);
        lua_seti(L, -2, (lua_Integer)i + 1);
    }
    return 1;
}

static size_t
check_world_rect_id(lua_State *L)
{
    luaL_checktype(L, 2, LUA_TNUMBER);
    lua_Integer id = luaL_checkinteger(L, 2);
    luaL_argcheck(L, id > 0 && id <= INT_MAX, 2, "invalid world obstacle ID");
    return (size_t)id;
}

static void
push_world_rect(lua_State *L, MvRect rect, size_t id)
{
    lua_createtable(L, 0, id ? 5 : 4);
    set_collision_number(L, "x", rect.x);
    set_collision_number(L, "y", rect.y);
    set_collision_number(L, "width", rect.width);
    set_collision_number(L, "height", rect.height);
    if (id) {
        lua_pushinteger(L, (lua_Integer)id);
        lua_setfield(L, -2, "id");
    }
}

static int
world_get_rect(lua_State *L)
{
    check_arity(L, 2, 2, "world_get_rect(world, id)");
    MvCollisionWorld *world = check_world(L);
    MvRect rect;
    int rc = mv_collision_world_get_rect(world, check_world_rect_id(L), &rect);
    if (rc < 0) return luaL_error(L, "invalid world obstacle ID");
    if (rc) push_world_rect(L, rect, 0);
    else lua_pushnil(L);
    return 1;
}

static int
world_update_rect(lua_State *L)
{
    static const char *const fields[] = {"x", "y", "width", "height", NULL};
    check_arity(L, 3, 3, "world_update_rect(world, id, options)");
    MvCollisionWorld *world = check_world(L);
    size_t id = check_world_rect_id(L);
    validate_collision_fields(L, 3, fields, "world rectangle update");
    MvRect rect;
    if (mv_collision_world_get_rect(world, id, &rect) != 1)
        return luaL_error(L, "world obstacle not found");
    rect.x = optional_number_field(L, 3, "x", rect.x);
    rect.y = optional_number_field(L, 3, "y", rect.y);
    rect.width = optional_number_field(L, 3, "width", rect.width);
    rect.height = optional_number_field(L, 3, "height", rect.height);
    if (mv_collision_world_update_rect(world, id, rect) != 1)
        return luaL_error(L, "cannot update world rectangle");
    return 0;
}

static int
world_remove_rect(lua_State *L)
{
    check_arity(L, 2, 2, "world_remove_rect(world, id)");
    MvCollisionWorld *world = check_world(L);
    int rc = mv_collision_world_remove_rect(world, check_world_rect_id(L));
    if (rc < 0) return luaL_error(L, "cannot remove world rectangle");
    lua_pushboolean(L, rc);
    return 1;
}

static int
world_rects(lua_State *L)
{
    check_arity(L, 1, 1, "world_rects(world)");
    MvCollisionWorld *world = check_world(L);
    size_t capacity, total;
    MvResult rc = mv_collision_world_rects(world, NULL, 0, &capacity);
    if (rc != MV_OK)
        return luaL_error(L, "cannot count world rectangles");
    MvCollisionWorldRect *items = collision_result_buffer(L, capacity, sizeof(*items));
    rc = mv_collision_world_rects(world, items, capacity, &total);
    if (rc == MV_OUT_OF_MEMORY)
        return luaL_error(L, "out of memory collecting world rectangles");
    if (rc != MV_OK || total > capacity)
        return luaL_error(L, "cannot collect world rectangles");
    lua_createtable(L, (int)total, 0);
    for (size_t i = 0; i < total; ++i) {
        push_world_rect(L, items[i].rect, items[i].id);
        lua_seti(L, -2, (lua_Integer)i + 1);
    }
    return 1;
}

static int
process_collider(lua_State *L, int fields, int legacy, MvCollisionShape *shape)
{
    raw_option(L, fields, "collider");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        if (legacy) {
            raw_option(L, fields, "fpg");
            int has_sheet = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (has_sheet)
                return luaL_error(L, "legacy sheets require an explicit collider");
        }
        raw_option(L, fields, "graph");
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            return 0;
        }
        LuaGraphic *graphic = luaL_testudata(L, -1, "malvado.graphic");
        LuaImage *image = luaL_testudata(L, -1, "malvado.image");
        LuaAnimation *animation = luaL_testudata(L, -1, "malvado.animation");
        if (animation) {
            *shape = animation->shape;
        } else if (graphic) {
            *shape = graphic->shape;
        } else if (image && image->image) {
            int width = mv_image_width(image->image), height = mv_image_height(image->image);
            if (width <= 0 || height <= 0)
                return luaL_error(L, "invalid image for automatic collider");
            *shape = (MvCollisionShape){.kind = MV_COLLISION_RECT,
                .width = width, .height = height,
                .offset_x = legacy ? 0 : width / 2.0 - image_pivot_x(image),
                .offset_y = legacy ? 0 : height / 2.0 - image_pivot_y(image)};
        } else {
            return luaL_error(L, "unsupported graphic for automatic collider");
        }
    } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
        lua_pop(L, 1);
        return 0;
    } else {
        MvCollisionShape *explicit_shape = luaL_checkudata(L, -1, "malvado.collision_shape");
        *shape = *explicit_shape;
    }
    lua_pop(L, 1);
    return 1;
}

/* Process properties can hold Lua-local visual overrides. Keep their established
 * conversion at the point where the world consumes those fields. */
static MvCollisionTransform
process_collision_transform(lua_State *L, int fields)
{
    MvCollisionTransform transform;
    if (!collider_number(L, fields, "x", 0, &transform.x) ||
        !collider_number(L, fields, "y", 0, &transform.y) ||
        !collider_number(L, fields, "angle", 0, &transform.angle) ||
        !collider_number(L, fields, "size", 1, &transform.scale))
        luaL_error(L, "invalid process collision transform");
    return transform;
}

static int
world_process_collision(lua_State *L)
{
    lua_settop(L, 3);
    MvCollisionWorld *world = check_world(L);
    if (!lua_isnil(L, 3)) {
        validate_options(L, 3, "x", "y");
        double x = optional_number_field(L, 3, "x", 0);
        double y = optional_number_field(L, 3, "y", 0);
        if (!isfinite(x) || !isfinite(y))
            return luaL_error(L, "invalid collision position");
    }
    lua_Integer id = check_process_id(L, 2);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK)
        return luaL_error(L, "process is no longer alive");
    lua_getiuservalue(L, 2, 1);
    int fields = lua_gettop(L);
    refresh_process_transform(L, luaL_checkudata(L, 2, "malvado.process"), fields);
    MvCollisionShape shape;
    Process *slot = find_process_slot(id);
    if (!process_collider(L, fields, slot && slot->legacy_frame, &shape)) {
        lua_pushnil(L);
        return 1;
    }
    MvCollisionTransform transform = process_collision_transform(L, fields);
    if (!lua_isnil(L, 3)) {
        transform.x = optional_number_field(L, 3, "x", transform.x);
        transform.y = optional_number_field(L, 3, "y", transform.y);
    }
    size_t hit;
    int result;
    if (lua_isnil(L, 3) && native_process_transform(L, fields)) {
        LuaSelf *self = luaL_checkudata(L, 2, "malvado.process");
        sync_process_collider(L, self, fields);
        if (self->collision_invalid ||
            mv_process_world_query_selected(engine.context, self->reference, world, &hit) != MV_OK)
            return luaL_error(L, "invalid process collision transform");
        result = hit != 0;
    } else {
        result = mv_collision_world_query(world, shape, transform, &hit);
    }
    if (result < 0)
        return luaL_error(L, "invalid process collision transform");
    if (result)
        lua_pushinteger(L, (lua_Integer)hit);
    else
        lua_pushnil(L);
    return 1;
}

static int
world_process_move(lua_State *L)
{
    lua_settop(L, 4);
    MvCollisionWorld *world = check_world(L);
    lua_Integer id = check_process_id(L, 2);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK)
        return luaL_error(L, "process is no longer alive");
    double dx = check_number(L, 3), dy = check_number(L, 4);
    if (!isfinite(dx) || !isfinite(dy) || fabs(dx) > DBL_MAX / 16 || fabs(dy) > DBL_MAX / 16)
        return luaL_error(L, "invalid movement");
    lua_getiuservalue(L, 2, 1);
    int fields = lua_gettop(L);
    refresh_process_transform(L, luaL_checkudata(L, 2, "malvado.process"), fields);
    Process *slot = find_process_slot(id);
    MvCollisionTransform transform = process_collision_transform(L, fields);
    if (!isfinite(transform.x) || !isfinite(transform.y))
        return luaL_error(L, "invalid process position");
    double old_x = transform.x, old_y = transform.y;
    MvCollisionShape shape;
    MvCollisionSweep result = {.fraction = 1};
    int present = process_collider(L, fields, slot && slot->legacy_frame, &shape);
    LuaSelf *self = luaL_checkudata(L, 2, "malvado.process");
    sync_process_collider(L, self, fields);
    lua_createtable(L, 0, 6);
    if (native_process_transform(L, fields)) {
        if (self->collision_invalid ||
            mv_process_world_move_selected(engine.context, self->reference, world, dx, dy, &result) != MV_OK)
            return luaL_error(L, "invalid movement or initial collision");
        (void)mv_process_position(engine.context, self->reference, &transform.x, &transform.y);
    } else if (!present) {
        transform.x += dx;
        transform.y += dy;
    } else if (mv_collision_world_move(world, shape, &transform, dx, dy, &result) < 0) {
        return luaL_error(L, "invalid movement or initial collision");
    }
    if (!isfinite(transform.x) || !isfinite(transform.y))
        return luaL_error(L, "invalid movement destination");
    lua_pushboolean(L, result.hit);
    lua_setfield(L, -2, "hit");
    lua_pushnumber(L, transform.x - old_x);
    lua_setfield(L, -2, "moved_x");
    lua_pushnumber(L, transform.y - old_y);
    lua_setfield(L, -2, "moved_y");
    lua_pushnumber(L, result.normal_x);
    lua_setfield(L, -2, "normal_x");
    lua_pushnumber(L, result.normal_y);
    lua_setfield(L, -2, "normal_y");
    if (result.hit) {
        lua_pushinteger(L, (lua_Integer)result.id);
        lua_setfield(L, -2, "id");
    }
    if (mv_process_set_position(engine.context, self->reference, transform.x, transform.y) != MV_OK)
        return luaL_error(L, "cannot set process position");
    lua_pushliteral(L, "x");
    lua_pushnumber(L, transform.x);
    lua_rawset(L, fields);
    lua_pushliteral(L, "y");
    lua_pushnumber(L, transform.y);
    lua_rawset(L, fields);
    sync_process_collider(L, self, fields);
    return 1;
}

/* Insert the contextual world and process before the operation's arguments. */
static void
insert_current_world_process(lua_State *L)
{
    push_current_process(L);
    lua_insert(L, 1);
    lua_getiuservalue(L, 1, 1);
    raw_option(L, -1, "world");
    lua_remove(L, -2);
    if (lua_isnil(L, -1))
        luaL_error(L, "current process has no world");
    if (!luaL_testudata(L, -1, "malvado.collision_world"))
        luaL_error(L, "current process world must be a collision world");
    lua_insert(L, 1);
}

static int
world_collision(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments <= 1) {
        if (arguments == 1)
            luaL_checktype(L, 1, LUA_TTABLE);
        insert_current_world_process(L);
    } else if (arguments > 3) {
        return luaL_error(L, "expected world_collision([position]) or world_collision(world, process[, position])");
    }
    return world_process_collision(L);
}

static int
world_move(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments == 2) {
        check_number(L, 1);
        check_number(L, 2);
        insert_current_world_process(L);
    } else if (arguments != 4) {
        return luaL_error(L, "expected world_move(dx, dy) or world_move(world, process, dx, dy)");
    }
    return world_process_move(L);
}

static int
world_sweep(lua_State *L)
{
    static const char *const fields[] = {"x", "y", "angle", "scale", "dx", "dy", NULL};
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected a world, shape, and sweep options");
    MvCollisionWorld *world = check_world(L);
    MvCollisionShape *shape = luaL_checkudata(L, 2, "malvado.collision_shape");
    validate_collision_fields(L, 3, fields, "world sweep");
    MvCollisionTransform transform = collision_transform_fields(L, 3);
    double dx = number_field(L, 3, "dx", 0, 1);
    double dy = number_field(L, 3, "dy", 0, 1);
    MvCollisionSweep result;
    if (mv_collision_world_sweep(world, *shape, transform, dx, dy, &result) < 0)
        return luaL_error(L, "invalid sweep, unsupported shape, or initial overlap");
    lua_createtable(L, 0, 5);
    lua_pushboolean(L, result.hit);
    lua_setfield(L, -2, "hit");
    if (result.hit) {
        lua_pushinteger(L, (lua_Integer)result.id);
        lua_setfield(L, -2, "id");
    }
    lua_pushnumber(L, result.fraction);
    lua_setfield(L, -2, "fraction");
    lua_pushnumber(L, result.normal_x);
    lua_setfield(L, -2, "normal_x");
    lua_pushnumber(L, result.normal_y);
    lua_setfield(L, -2, "normal_y");
    return 1;
}

static MvCollisionFilter
spatial_process_filter(lua_State *L, int index, int area)
{
    static const char *const query_fields[] = {"x", "y", "angle", "scale", "type", "exclude", NULL};
    static const char *const ray_fields[] = {"type", "exclude", NULL};
    MvCollisionFilter filter = {0};
    if (lua_isnoneornil(L, index)) return filter;
    validate_collision_fields(L, index, area ? query_fields : ray_fields, "process spatial query");
    raw_option(L, index, "type");
    if (!lua_isnil(L, -1)) {
        if (!lua_iscfunction(L, -1) || lua_tocfunction(L, -1) != create_process ||
            !lua_getupvalue(L, -1, 2))
            luaL_error(L, "expected a process definition");
        filter.type = (uint64_t)lua_tointeger(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    raw_option(L, index, "exclude");
    if (!lua_isnil(L, -1)) {
        LuaSelf *self = luaL_checkudata(L, -1, "malvado.process");
        (void)check_process_id(L, -1);
        filter.exclude = self->reference;
    }
    lua_pop(L, 1);
    return filter;
}

static int
process_query(lua_State *L)
{
    check_arity(L, 1, 2, "process_query(shape, options?)");
    MvCollisionShape *shape = luaL_checkudata(L, 1, "malvado.collision_shape");
    MvCollisionFilter filter = spatial_process_filter(L, 2, 1);
    MvCollisionTransform at = lua_isnoneornil(L, 2) ? (MvCollisionTransform){0, 0, 0, 1} :
        collision_transform_fields(L, 2);
    size_t capacity, total;
    if (mv_process_query(engine.context, *shape, at, filter, NULL, 0, &capacity) != MV_OK)
        return luaL_error(L, "invalid process query");
    MvProcessRef *refs = collision_result_buffer(L, capacity, sizeof(*refs));
    if (mv_process_query(engine.context, *shape, at, filter, refs, capacity, &total) != MV_OK || total > capacity)
        return luaL_error(L, "cannot collect process query results");
    lua_createtable(L, (int)total, 0);
    lua_Integer count = 0;
    for (size_t i = 0; i < total; ++i) {
        MvProcessInfo info;
        if (mv_process_info(engine.context, refs[i], &info) == MV_OK) {
            push_process_handle(L, &info);
            lua_seti(L, -2, ++count);
        }
    }
    return 1;
}

static int
process_raycast(lua_State *L)
{
    check_arity(L, 2, 3, "process_raycast(from, to, options?)");
    MvCollisionPoint from = check_collision_point(L, 1), to = check_collision_point(L, 2);
    MvCollisionFilter filter = spatial_process_filter(L, 3, 0);
    MvCollisionRayHit hit;
    MvProcessRef ref;
    MvResult rc = mv_process_raycast(engine.context, from, to, filter, &ref, &hit);
    MvProcessInfo info;
    if (rc == MV_NOT_FOUND) lua_pushnil(L);
    else if (rc != MV_OK || mv_process_info(engine.context, ref, &info) != MV_OK)
        return luaL_error(L, "invalid process raycast");
    else {
        push_ray_hit(L, hit);
        push_process_handle(L, &info);
        lua_setfield(L, -2, "process");
    }
    return 1;
}

static int
process_collision_query(lua_State *L, int multiple)
{
    check_arity(L, 2, 2, "a source process and a target constructor or handle");
    LuaSelf *source = luaL_checkudata(L, 1, "malvado.process");
    lua_Integer source_id = check_process_id(L, 1);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)source_id, &status) != MV_OK)
        return luaL_error(L, "process is no longer alive");
    uint64_t type = 0;
    LuaSelf *target = luaL_testudata(L, 2, "malvado.process");
    if (target) {
        (void)check_process_id(L, 2);
    } else {
        if (!lua_iscfunction(L, 2) || lua_tocfunction(L, 2) != create_process ||
            !lua_getupvalue(L, 2, 2))
            return luaL_error(L, "expected a process constructor or handle");
        type = (uint64_t)lua_tointeger(L, -1);
        lua_pop(L, 1);
    }
    /* Native hosts can move Lua processes between ticks. Refresh before any
     * query, including sleeping/frozen targets and constructor filters. */
    for (size_t i = 0; i < engine.count; ++i) {
        if (!engine.items[i].alive) continue;
        lua_rawgeti(L, LUA_REGISTRYINDEX, engine.items[i].self_ref);
        LuaSelf *self = lua_touserdata(L, -1);
        lua_getiuservalue(L, -1, 1);
        sync_process_collider(L, self, -1);
        lua_pop(L, 2);
    }
    if (source->collision_invalid)
        return luaL_error(L, "invalid process collider or transform");
    MvProcessRef source_ref = source->reference;
    if (target) {
        if (multiple)
            lua_createtable(L, 1, 0);
        if (mv_process_status(engine.context, (MvProcessId)source_id, &status) != MV_OK)
            return luaL_error(L, "process is no longer alive");
        if (source->collision_invalid)
            return luaL_error(L, "invalid process collider or transform");
        MvProcessStatus target_status;
        if (target->collision_invalid &&
            mv_process_status(engine.context, (MvProcessId)target->id, &target_status) == MV_OK)
            return luaL_error(L, "invalid process collider or transform");
        int hit = 0;
        MvResult result = mv_process_collider_test(engine.context, source_ref, target->reference, &hit);
        if (result != MV_OK && result != MV_NOT_FOUND)
            return luaL_error(L, "invalid collision target");
        if (multiple) {
            if (hit) {
                lua_pushvalue(L, 2);
                lua_seti(L, -2, 1);
            }
        } else if (hit) {
            lua_pushvalue(L, 2);
        } else lua_pushnil(L);
        return 1;
    }
    if (!multiple) {
        MvProcessRef found;
        if (mv_process_collider_first(engine.context, source_ref, type, &found) != MV_OK)
            return luaL_error(L, "failed to query process collisions");
        if (!found.id) {
            lua_pushnil(L);
        } else {
            MvProcessInfo info;
            if (mv_process_info(engine.context, found, &info) != MV_OK)
                return luaL_error(L, "collision target is no longer alive");
            push_process_handle(L, &info);
            if (mv_process_status(engine.context, (MvProcessId)source_id, &status) != MV_OK)
                return luaL_error(L, "process is no longer alive");
            if (mv_process_status(engine.context, found.id, &status) != MV_OK) {
                lua_pop(L, 1);
                lua_pushnil(L);
            }
        }
        return 1;
    }
    size_t capacity = mv_process_count(engine.context), total = 0;
    MvProcessRef *refs = NULL;
    int captured = 0;
    for (int attempt = 0; attempt < 16 && !captured; ++attempt) {
        if (capacity > SIZE_MAX / sizeof(*refs))
            return luaL_error(L, "too many processes");
        refs = lua_newuserdatauv(L, capacity * sizeof(*refs), 0);
        if (mv_process_collider_find(engine.context, source_ref, type, refs, capacity, &total) != MV_OK)
            return luaL_error(L, "failed to query process collisions");
        if (total > capacity) {
            lua_pop(L, 1);
            capacity = total;
        } else captured = 1;
    }
    if (!captured)
        return luaL_error(L, "process list changed during collision query");
    lua_newtable(L);
    lua_Integer count = 0;
    for (size_t i = 0; i < total; ++i) {
        MvProcessInfo info;
        if (mv_process_info(engine.context, refs[i], &info) == MV_OK) {
            push_process_handle(L, &info);
            lua_seti(L, -2, ++count);
            if (mv_process_status(engine.context, refs[i].id, &status) != MV_OK) {
                lua_pushnil(L);
                lua_seti(L, -2, count--);
            }
        }
    }
    if (mv_process_status(engine.context, (MvProcessId)source_id, &status) != MV_OK)
        return luaL_error(L, "process is no longer alive");
    return 1;
}

static int
process_collision_first(lua_State *L)
{
    return process_collision_query(L, 0);
}

static int
process_collision_all(lua_State *L)
{
    return process_collision_query(L, 1);
}

static int
call_collision_namespace(lua_State *L)
{
    /* __call supplies the namespace before the single query target. */
    if (lua_gettop(L) != 2)
        return luaL_error(L, "expected collision(target)");
    lua_remove(L, 1);
    push_current_process(L);
    lua_insert(L, 1);
    return process_collision_first(L);
}

static double
graphic_dimension(lua_State *L, const char *name)
{
    raw_option(L, 1, name);
    if (lua_type(L, -1) != LUA_TNUMBER)
        luaL_error(L, "%s must be a number", name);
    double value = lua_tonumber(L, -1);
    lua_pop(L, 1);
    return value;
}

static int
graphic_create(lua_State *L)
{
    MvCollisionKind kind = (MvCollisionKind)lua_tointeger(L, lua_upvalueindex(1));
    LuaGraphic graphic = {0};
    int valid;
    if (kind == MV_COLLISION_CIRCLE) {
        static const char *const keys[] = {"radius", "color"};
        check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
        double radius = graphic_dimension(L, "radius");
        valid = mv_graphic_circle(radius, &graphic.shape);
    } else {
        static const char *const keys[] = {"width", "height", "color", "pivot"};
        check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
        double width = graphic_dimension(L, "width");
        double height = graphic_dimension(L, "height");
        raw_option(L, 1, "pivot");
        if (!lua_isnil(L, -1)) {
            size_t length;
            if (lua_type(L, -1) != LUA_TSTRING)
                return luaL_error(L, "pivot must be a string");
            const char *pivot = lua_tolstring(L, -1, &length);
            if (length == sizeof("top-left") - 1 && strcmp(pivot, "top-left") == 0)
                graphic.top_left = 1;
            else if (length != sizeof("center") - 1 || strcmp(pivot, "center") != 0)
                return luaL_error(L, "pivot must be 'center' or 'top-left'");
        }
        lua_pop(L, 1);
        valid = mv_graphic_rect(width, height, graphic.top_left, &graphic.shape);
    }
    if (!valid)
        return luaL_error(L, "invalid graphic dimensions");
    graphic.color = option_color(L, (MvColor){255, 255, 255, 255});
    LuaGraphic *stored = lua_newuserdatauv(L, sizeof(*stored), 0);
    *stored = graphic;
    luaL_setmetatable(L, "malvado.graphic");
    return 1;
}

static int
scroll_create(lua_State *L)
{
    check_arity(L, 2, 2, "scroll(x, y)");
    lua_Number x = check_number(L, 1), y = check_number(L, 2);
    if (!isfinite(x) || !isfinite(y) || fabs(x) > FLT_MAX / 16 || fabs(y) > FLT_MAX / 16)
        return luaL_error(L, "invalid scroll coordinates");
    LuaScroll *scroll = lua_newuserdatauv(L, sizeof(*scroll), 0);
    *scroll = (LuaScroll){(float)x, (float)y};
    luaL_setmetatable(L, "malvado.scroll");
    return 1;
}

static int
region_create(lua_State *L)
{
    static const char *const keys[] = {"x", "y", "width", "height"};
    check_single_options(L, keys, sizeof(keys) / sizeof(keys[0]));
    int x = drawing_integer(L, 1, "x"), y = drawing_integer(L, 1, "y");
    int width = drawing_integer(L, 1, "width"), height = drawing_integer(L, 1, "height");
    if (width <= 0 || height <= 0)
        return luaL_error(L, "invalid region rectangle");
    LuaRegion *region = lua_newuserdatauv(L, sizeof(*region), 0);
    *region = (LuaRegion){x, y, width, height};
    luaL_setmetatable(L, "malvado.region");
    return 1;
}

#ifdef MALVADO_BUILD_ASSETS
static void
push_sprite_graphic(lua_State *L, MvImageRegion region, int pivot_x, int pivot_y, int image)
{
    image = lua_absindex(L, image);
    LuaGraphic *graphic = lua_newuserdatauv(L, sizeof(*graphic), 2);
    *graphic = (LuaGraphic){
        .sprite = 1, .region = region, .pivot_x = pivot_x, .pivot_y = pivot_y
    };
    if (!mv_graphic_sprite(region.width, region.height, pivot_x, pivot_y, &graphic->shape))
        luaL_error(L, "invalid sprite geometry");
    luaL_setmetatable(L, "malvado.graphic");
    lua_pushvalue(L, 1);
    lua_setiuservalue(L, -2, 1);
    lua_pushvalue(L, image);
    lua_setiuservalue(L, -2, 2);
}

static int
graph_cache(lua_State *L, int slot)
{
    lua_getiuservalue(L, 1, slot);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_newtable(L);
        lua_pushliteral(L, "v");
        lua_setfield(L, -2, "__mode");
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        lua_setiuservalue(L, 1, slot);
    }
    return lua_gettop(L);
}

static int
graph_select(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (arguments == 1) {
        push_current_process(L);
        lua_getiuservalue(L, -1, 1);
        raw_option(L, -1, "file");
        if (lua_isnil(L, -1))
            return luaL_error(L, "current process has no file");
        lua_replace(L, 2);
        lua_settop(L, 2);
        lua_insert(L, 1);
    } else if (arguments != 2) {
        return luaL_error(L, "expected graph(selector) or graph(library, selector)");
    }
    int named = lua_type(L, 2) == LUA_TSTRING;
    int id = named ? 0 : check_sprite_id(L, 2, "unknown graph id");
    LuaAtlas *atlas = luaL_testudata(L, 1, "malvado.atlas");
    LuaFpg *fpg = luaL_testudata(L, 1, "malvado.fpg");
    LuaFpgManifest *manifest = luaL_testudata(L, 1, "malvado.fpg_manifest");
    if (!atlas && !fpg && !manifest)
        return luaL_error(L, "graph requires an atlas, FPG, or loaded FPG manifest");
    MvAtlasSprite atlas_sprite;
    if (named) {
        if (!atlas)
            return luaL_error(L, "graph names require an atlas");
        if (!find_atlas_sprite_name(L, atlas, 2, &atlas_sprite))
            return luaL_error(L, "unknown sprite name");
        id = atlas_sprite.id;
    }

    int descriptors = graph_cache(L, fpg ? 2 : 3);
    lua_rawgeti(L, descriptors, id);
    if (!lua_isnil(L, -1)) {
        /* A graph selected before window creation may only have geometry. */
        lua_getiuservalue(L, -1, 2);
        int usable = !engine.window || !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (usable) return 1;
    }
    lua_pop(L, 1);

    if (atlas) {
        lua_getiuservalue(L, 1, 1);
        LuaImage *image = luaL_testudata(L, -1, "malvado.image");
        if (engine.window && (!image || !image->image))
            return luaL_error(L, "asset has no visual images; load_asset requires an open window");
        if (!named && !mv_atlas_find(atlas->atlas, id, &atlas_sprite))
            return luaL_error(L, "unknown sprite id");
        push_sprite_graphic(L, atlas_sprite.region, atlas_sprite.pivot_x, atlas_sprite.pivot_y, -1);
        lua_pushvalue(L, -1);
        lua_rawseti(L, descriptors, id);
        return 1;
    }
    MvImageRegion region = {0};
    MvFpgPoint pivot = {0};
    if (fpg) {
        MvFpgSprite sprite;
        if (!mv_fpg_sprite(fpg->fpg, id, &sprite))
            return luaL_error(L, "unknown graph id");
        region.width = sprite.width;
        region.height = sprite.height;
        (void)mv_fpg_pivot(fpg->fpg, id, &pivot);
    } else {
        MvFpgManifestSprite sprite;
        if (!mv_fpg_manifest_sprite(manifest->manifest, id, &sprite))
            return luaL_error(L, "unknown graph id");
        region.width = sprite.width;
        region.height = sprite.height;
        (void)mv_fpg_manifest_pivot(manifest->manifest, id, &pivot);
    }
    int cache_slot = fpg ? 1 : 2;
    lua_getiuservalue(L, 1, cache_slot);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setiuservalue(L, 1, cache_slot);
    }
    int cache = lua_gettop(L);
    lua_rawgeti(L, cache, id);
    if (lua_isnil(L, -1) && engine.window) {
        if (!fpg)
            return luaL_error(L, "manifest has no visual images; use load_asset with an open window");
        lua_pop(L, 1);
        push_fpg_image(L, fpg, id, fpg->transparent_zero);
        lua_pushvalue(L, -1);
        lua_rawseti(L, cache, id);
    }
    push_sprite_graphic(L, region, pivot.x, pivot.y, -1);
    lua_pushvalue(L, -1);
    lua_rawseti(L, descriptors, id);
    return 1;
}

static int
animation_gc(lua_State *L)
{
    LuaAnimation *animation = luaL_checkudata(L, 1, "malvado.animation");
    mv_animation_destroy(animation->sequence);
    animation->sequence = NULL;
    return 0;
}

static int
animation_sample(lua_State *L)
{
    check_arity(L, 2, 2, "animation_sample(animation, elapsed_ms)");
    LuaAnimation *animation = luaL_checkudata(L, 1, "malvado.animation");
    double elapsed = check_animation_time(L, 2, "invalid animation sample time in milliseconds");
    MvAnimationSample sample;
    if (!mv_animation_sample(animation->sequence, (uint64_t)(elapsed * 1000), &sample))
        return luaL_error(L, "invalid animation descriptor");
    lua_getiuservalue(L, 1, 1);
    lua_rawgeti(L, -1, (lua_Integer)sample.index + 1);
    return 1;
}

/* Resolve the live process and check its Lua graph selection. The native
 * clock can still be cleared or replaced by a headless host. */
static LuaSelf *
check_process_animation_graph(lua_State *L, const char *operation)
{
    lua_Integer id = check_optional_process_id(L, operation);
    MvProcessStatus status;
    if (mv_process_status(engine.context, (MvProcessId)id, &status) != MV_OK)
        luaL_error(L, "process is no longer alive");
    LuaSelf *self = luaL_checkudata(L, 1, "malvado.process");
    lua_getiuservalue(L, 1, 1);
    raw_option(L, -1, "graph");
    return luaL_testudata(L, -1, "malvado.animation") ? self : NULL;
}

static int
animation_elapsed(lua_State *L)
{
    LuaSelf *self = check_process_animation_graph(L, "animation_elapsed");
    MvAnimationState state;
    MvAnimationSample sample;
    int present;
    if (self && mv_process_animation_clock_get(engine.context, self->reference,
            &state, &sample, &present) == MV_OK && present)
        lua_pushnumber(L, state.elapsed_us / 1000.0);
    else lua_pushnil(L);
    return 1;
}

static int
animation_finished(lua_State *L)
{
    LuaSelf *self = check_process_animation_graph(L, "animation_finished");
    lua_pushboolean(L, self && malvado_process_animation_finished(engine.context, self->reference));
    return 1;
}

static int
animation_select(lua_State *L)
{
    int arguments = lua_gettop(L);
    if (lua_type(L, 1) == LUA_TSTRING || lua_istable(L, 1)) {
        if (arguments != 1 && arguments != 2)
            return luaL_error(L, "expected animation(sequence, options?)");
        push_current_process(L);
        lua_getiuservalue(L, -1, 1);
        raw_option(L, -1, "file");
        if (lua_isnil(L, -1)) return luaL_error(L, "current process has no file");
        lua_remove(L, -2);
        lua_remove(L, -2);
        lua_insert(L, 1);
    } else if (arguments != 2 && arguments != 3) {
        return luaL_error(L, "expected animation(library, sequence, options?)");
    }
    lua_settop(L, 3);
    int loop = 1, has_fps = 0;
    double fps = 8;
    if (!lua_isnil(L, 3)) {
        validate_options(L, 3, "fps", "loop");
        raw_option(L, 3, "loop");
        if (!lua_isnil(L, -1)) {
            if (!lua_isboolean(L, -1)) return luaL_error(L, "loop must be a boolean");
            loop = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);
        raw_option(L, 3, "fps");
        has_fps = !lua_isnil(L, -1);
        if (has_fps) fps = check_number(L, -1);
        lua_pop(L, 1);
    }
    int named = lua_type(L, 2) == LUA_TSTRING;
    LuaAtlas *atlas = named ? luaL_checkudata(L, 1, "malvado.atlas") : NULL;
    size_t count;
    const char *name = NULL;
    int cache = 0;
    if (named) {
        if (engine.window) {
            lua_getiuservalue(L, 1, 1);
            LuaImage *image = luaL_testudata(L, -1, "malvado.image");
            if (!image || !image->image)
                return luaL_error(L, "asset has no visual images; load_asset requires an open window");
            lua_pop(L, 1);
        }
        if (has_fps) return luaL_error(L, "fps is only valid for custom frame lists");
        size_t length;
        name = check_string(L, 2, &length);
        if (!length || strlen(name) != length) return luaL_error(L, "invalid animation name");
        count = mv_atlas_animation_frame_count(atlas->atlas, name);
        if (!count) return luaL_error(L, "unknown animation");
        lua_getiuservalue(L, 1, 2);
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setiuservalue(L, 1, 2);
        }
        int variants = lua_gettop(L);
        lua_rawgeti(L, variants, loop + 1);
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_newtable(L);
            lua_pushliteral(L, "v");
            lua_setfield(L, -2, "__mode");
            lua_setmetatable(L, -2);
            lua_pushvalue(L, -1);
            lua_rawseti(L, variants, loop + 1);
        }
        cache = lua_gettop(L);
        lua_pushvalue(L, 2);
        lua_rawget(L, cache);
        if (!lua_isnil(L, -1)) return 1;
        lua_pop(L, 1);
    } else {
        luaL_checktype(L, 2, LUA_TTABLE);
        count = lua_rawlen(L, 2);
        if (!count || count > 4096) return luaL_error(L, "animation needs 1..4096 frames");
        lua_pushnil(L);
        while (lua_next(L, 2)) {
            if (!lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 ||
                (uint64_t)lua_tointeger(L, -2) > count)
                return luaL_error(L, "animation frames must be a dense ID list");
            lua_pop(L, 1);
        }
        if (!isfinite(fps) || fps < 1.0 / 3600 || fps > 1000)
            return luaL_error(L, "animation fps must be in 1/3600..1000");
    }
    if (count > 8192) return luaL_error(L, "animation needs at most 8192 expanded frames");
    LuaAnimation *animation = lua_newuserdatauv(L, sizeof(*animation), 2);
    *animation = (LuaAnimation){0};
    luaL_setmetatable(L, "malvado.animation");
    int descriptor = lua_gettop(L);
    MvAnimationFrame *frames = lua_newuserdatauv(L, count * sizeof(*frames), 0);
    lua_createtable(L, (int)count, 0);
    int graphics = lua_gettop(L);
    double left = 0, top = 0, right = 0, bottom = 0;
    for (size_t i = 0; i < count; ++i) {
        int id;
        uint64_t duration;
        if (named) {
            MvAtlasAnimationFrame frame;
            if (!mv_atlas_animation_frame_at(atlas->atlas, name, i, &frame))
                return luaL_error(L, "invalid animation sequence");
            id = frame.sprite_id;
            duration = (uint64_t)frame.duration_ms * 1000;
        } else {
            lua_rawgeti(L, 2, (lua_Integer)i + 1);
            lua_Integer value = check_integer(L, -1);
            if (value <= 0 || value > INT_MAX) return luaL_error(L, "invalid animation graph id");
            id = (int)value;
            lua_pop(L, 1);
            duration = (uint64_t)floor(1000000.0 / fps + 0.5);
        }
        frames[i] = (MvAnimationFrame){id, duration};
        lua_pushcfunction(L, graph_select);
        lua_pushvalue(L, 1);
        lua_pushinteger(L, id);
        lua_call(L, 2, 1);
        LuaGraphic *graphic = lua_touserdata(L, -1);
        double x = graphic->shape.offset_x - graphic->shape.width / 2;
        double y = graphic->shape.offset_y - graphic->shape.height / 2;
        double end_x = x + graphic->shape.width, end_y = y + graphic->shape.height;
        if (!i || x < left) left = x;
        if (!i || y < top) top = y;
        if (!i || end_x > right) right = end_x;
        if (!i || end_y > bottom) bottom = end_y;
        lua_rawseti(L, graphics, (lua_Integer)i + 1);
    }
    animation->sequence = mv_animation_create(frames, count, loop);
    if (!animation->sequence) return luaL_error(L, "cannot create animation definition");
    animation->shape = (MvCollisionShape){.kind = MV_COLLISION_RECT,
        .width = right - left, .height = bottom - top,
        .offset_x = (right + left) / 2, .offset_y = (bottom + top) / 2};
    lua_setiuservalue(L, descriptor, 1);
    lua_pushvalue(L, 1);
    lua_setiuservalue(L, descriptor, 2);
    if (cache) {
        lua_pushvalue(L, 2);
        lua_pushvalue(L, descriptor);
        lua_rawset(L, cache);
    }
    lua_pushvalue(L, descriptor);
    return 1;
}

#endif

/* Install one method table on the metatable at the top of the stack. */
static void
set_method_table(lua_State *L, const luaL_Reg *methods)
{
    lua_newtable(L);
    luaL_setfuncs(L, methods, 0);
    lua_setfield(L, -2, "__index");
}

/* Methods require an explicit receiver even for overloaded procedures. */
static int
camera_method_set(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected camera, x, and y");
    return camera_set(L);
}

static int
camera_method_move(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected camera, dx, and dy");
    return camera_move(L);
}

static int
camera_method_follow(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 2, "expected camera and target");
    return camera_follow(L);
}

static int
camera_method_position(lua_State *L)
{
    luaL_checkudata(L, 1, "malvado.camera");
    return camera_position(L);
}

static int
camera_method_set_zoom(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 2, "expected camera and zoom");
    return camera_set_zoom(L);
}

static int
camera_method_zoom(lua_State *L)
{
    check_arity(L, 1, 1, "camera:zoom()");
    luaL_checkudata(L, 1, "malvado.camera");
    return camera_zoom(L);
}

static int
camera_method_to_world(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected camera, x, and y");
    return camera_to_world(L);
}

static int
camera_method_to_screen(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 3, 3, "expected camera, x, and y");
    return camera_to_screen(L);
}

static int
world_method_collision(lua_State *L)
{
    check_arity(L, 2, 3, "world:collision(process, options?)");
    luaL_checkudata(L, 1, "malvado.collision_world");
    return world_collision(L);
}

static int
world_method_move(lua_State *L)
{
    check_arity(L, 4, 4, "world:move(process, dx, dy)");
    luaL_checkudata(L, 1, "malvado.collision_world");
    return world_move(L);
}

static int
process_method_kill(lua_State *L)
{
    luaL_checkudata(L, 1, "malvado.process");
    return kill_process(L);
}

static int
process_method_recv(lua_State *L)
{
    luaL_checkudata(L, 1, "malvado.process");
    return receive_message(L);
}

static int
process_method_set_priority(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 2, "expected process and priority");
    return set_priority(L);
}

#ifdef MALVADO_BUILD_ASSETS
static int
process_method_animation_elapsed(lua_State *L)
{
    luaL_checkudata(L, 1, "malvado.process");
    return animation_elapsed(L);
}

static int
process_method_animation_finished(lua_State *L)
{
    luaL_checkudata(L, 1, "malvado.process");
    return animation_finished(L);
}

static int
library_method_graph(lua_State *L)
{
    luaL_argcheck(L, lua_gettop(L) == 2, 2, "expected library and graph selector");
    return graph_select(L);
}
#endif

static int
open_module(lua_State *L)
{
    static const luaL_Reg functions[] = {
        {"game_info", game_info},
        {"advance", process_advance}, {"move", process_move},
        {"move_towards", process_move_towards}, {"turn", process_turn},
        {"turn_towards", process_turn_towards}, {"distance", process_distance},
        {"angle_between", process_angle_between}, {"direction", process_direction},
        {"camera_follow", camera_follow},
        {"camera_create", camera_create},
        {"camera_set", camera_set},
        {"camera_move", camera_move},
        {"camera_position", camera_position},
        {"camera_destroy", camera_destroy},
        {"camera_set_zoom", camera_set_zoom},
        {"camera_zoom", camera_zoom},
        {"camera_to_world", camera_to_world},
        {"camera_to_screen", camera_to_screen},
        {"world_create", world_create},
        {"collision_contains", collision_contains},
        {"collision_raycast", collision_raycast},
        {"process_query", process_query},
        {"process_raycast", process_raycast},
        {"world_raycast", world_raycast},
        {"world_overlap_all", world_overlap_all},
        {"world_get_rect", world_get_rect},
        {"world_update_rect", world_update_rect},
        {"world_remove_rect", world_remove_rect},
        {"world_rects", world_rects},
        {"world_add_rect", world_add_rect},
        {"world_overlap", world_overlap},
        {"world_sweep", world_sweep},
        {"world_collision", world_collision},
        {"world_move", world_move},
        {"rect_overlaps", rect_overlaps},
        {"rect_contains", rect_contains},
        {"process", define_process},
        {"spawn", spawn_process},
        {"find", find_by_type},
        {"children", process_children},
        {"descendants", process_descendants},
        {"snapshot", snapshot},
        {"frame", frame},
        {"signal", signal_process},
        {"signal_tree", signal_tree},
        {"set_priority", set_priority},
        {"get_priority", get_priority},
        {"kill", kill_process},
        {"alive", process_alive},
        {"kill_tree", kill_tree},
        {"status", process_status},
        {"send", send_message},
        {"recv", receive_message},
        {"start", start},
        {"set_fps", set_fps},
        {"set_title", set_title},
        {"set_window_size", set_window_size},
        {"window_size", window_size},
        {"window_resized", window_resized},
        {"game_size", game_size},
        {"window_to_game", window_to_game},
        {"set_window_mode", set_window_mode}, {"window_mode", window_mode},
        {"window_position", window_position}, {"set_window_position", set_window_position},
        {"window_center", window_center}, {"window_minimize", window_minimize},
        {"window_maximize", window_maximize}, {"window_restore", window_restore},
        {"window_state", window_state}, {"window_focused", window_focused},
        {"set_color", set_color},
        {"fade_to", fade_to},
        {"fade_active", fade_active},
        {"fade_color", fade_color},
        {"time_seconds", time_seconds},
        {"game_time_ms", game_time_ms}, {"game_ticks", game_ticks}, {"time_ms", time_ms},
        {"wait", timing_wait}, {"timer_create", timer_create}, {"timer_elapsed", timer_elapsed},
        {"timer_remaining", timer_remaining}, {"timer_finished", timer_finished},
        {"timer_reset", timer_reset}, {"timer_pause", timer_pause}, {"timer_resume", timer_resume},
        {"timer_paused", timer_paused},
        {"clear_screen", clear_screen},
        {"key", key},
        {"key_pressed", key_pressed},
        {"key_released", key_released},
        {"mouse_position", mouse_position},
        {"mouse_game_position", mouse_game_position},
        {"mouse_button", mouse_button},
        {"mouse_pressed", mouse_pressed},
        {"mouse_released", mouse_released},
        {"pad_connected", pad_connected},
        {"pad_button", pad_button},
        {"pad_pressed", pad_pressed},
        {"pad_released", pad_released},
        {"pad_axis", pad_axis},
        {"text_input_next", text_input_next},
        {"text_input_set_keyboard", text_input_set_keyboard},
        {"load_sound", load_sound},
        {"play_sound", play_sound},
        {"stop_sound", stop_sound},
        {"pause_sound", pause_sound},
        {"resume_sound", resume_sound},
        {"sound_playing", sound_playing},
        {"sound_volume", sound_volume},
        {"load_music", load_music},
        {"music_playing", music_playing},
        {"music_volume", music_volume},
        {"draw_text", text},
        {"draw_rect", draw_rect},
        {"draw_circle", draw_circle},
        {"draw_line", draw_line},
        {"draw_point", draw_point},
        {"draw_triangle", draw_triangle},
        {"draw_ellipse", draw_ellipse},
        {"draw_polygon", draw_polygon},
        {"draw_polyline", draw_polyline},
        {"draw_arc", draw_arc},
        {"draw_sector", draw_sector},
        {"draw_bezier", draw_bezier},
        {"set_assets_dir", set_assets_dir},
        {"get_assets_dir", get_assets_dir},
        {"asset_read", asset_read},
        {"json_encode", malvado_json_encode}, {"json_decode", malvado_json_decode}, {"json_array", malvado_json_array},
        {"storage_dir", storage_dir}, {"storage_read", storage_read},
        {"storage_write", storage_write}, {"storage_exists", storage_exists},
        {"storage_delete", storage_delete}, {"storage_list", storage_list},
        {"storage_mkdir", storage_mkdir},
        {"load_asset", load_asset},
        {"load_image", load_image},
        {"load_indexed_image", load_indexed_image},
        {"image_size", image_size},
        {"image_create", image_create},
        {"image_clone", image_clone},
        {"image_crop", image_crop},
        {"image_is_mutable", image_is_mutable},
        {"image_get_pixel", image_get_pixel},
        {"image_set_pixel", image_set_pixel},
        {"image_clear", image_clear},
        {"image_fill", image_fill},
        {"image_get_pixels", image_get_pixels},
        {"image_set_pixels", image_set_pixels},
        {"image_blit", image_blit},
        {"image_encode", image_encode},
        {"image_save", image_save},
        {"draw_image", draw_image},
        {"legacy_fpg", legacy_fpg},
#ifdef MALVADO_BUILD_ASSETS
        {"animation", animation_select},
        {"animation_sample", animation_sample},
        {"graph", graph_select},
        {"parse_atlas", parse_atlas},
        {"parse_aseprite", parse_aseprite},
        {"atlas_sprite_info", atlas_sprite_info},
        {"atlas_sprite_id", atlas_sprite_id},
        {"atlas_animation_frame", atlas_animation_frame},
        {"atlas_animation_color", atlas_animation_color},
        {"atlas_animation_repeats", atlas_animation_repeats},
        {"atlas_pivot_color", atlas_pivot_color},
        {"fpg_count", fpg_count},
        {"fpg_id_at", fpg_id_at},
        {"fpg_palette", fpg_palette},
        {"fpg_gamma", fpg_gamma},
        {"fpg_sprite", fpg_sprite},
        {"fpg_point", fpg_point},
        {"fpg_rgba", fpg_rgba},
        {"fpg_image", fpg_image},
        {"fpg_png", fpg_png},
        {"fpg_json", fpg_json},
        {"manifest_count", fpg_manifest_count},
        {"manifest_id_at", fpg_manifest_id_at},
        {"manifest_transparent_zero", fpg_manifest_transparent},
        {"manifest_palette", fpg_manifest_palette},
        {"manifest_gamma", fpg_manifest_gamma},
        {"manifest_sprite", fpg_manifest_sprite},
        {"manifest_point", fpg_manifest_point},
        {"draw_sprite", draw_sprite},
#endif
        {"font", font},
        {"load_font", load_font},
        {"write", write_text},
        {"change_text", change_text},
        {"delete_text", delete_text},
        {"text_size", text_size},
        {"log", diagnostic_log},
        {"set_log_level", diagnostic_set_level},
        {"log_level", diagnostic_level_get},
        {"debug_stats", diagnostic_stats},
        {NULL, NULL}
    };
    for (size_t i = 0; global_names[i]; ++i) {
        for (size_t j = i + 1; global_names[j]; ++j) {
            if (strcmp(global_names[i], global_names[j]) == 0)
                return luaL_error(L, "duplicate global export: %s", global_names[i]);
        }
    }
    for (size_t i = 0; i < sizeof(api_constants) / sizeof(api_constants[0]); ++i) {
        for (size_t j = i + 1; j < sizeof(api_constants) / sizeof(api_constants[0]); ++j) {
            if (strcmp(api_constants[i].name, api_constants[j].name) == 0)
                return luaL_error(L, "duplicate constant export: %s", api_constants[i].name);
        }
    }
    malvado_json_init(L);
    for (size_t i = 0; functions[i].name; ++i) {
        for (size_t j = i + 1; functions[j].name; ++j) {
            if (strcmp(functions[i].name, functions[j].name) == 0)
                return luaL_error(L, "duplicate module export: %s", functions[i].name);
        }
    }
    /* Keep collider field names interned across synchronization calls. */
    static const char *const collider_keys[] = {"collider", "graph", "x", "y", "angle", "size", "fpg"};
    lua_createtable(L, 7, 0);
    for (size_t i = 0; i < sizeof(collider_keys) / sizeof(collider_keys[0]); ++i) {
        lua_pushstring(L, collider_keys[i]);
        lua_seti(L, -2, (lua_Integer)i + 1);
    }
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.collider_keys");
    static const luaL_Reg camera_methods[] = {
        {"set", camera_method_set},
        {"move", camera_method_move},
        {"follow", camera_method_follow},
        {"position", camera_method_position},
        {"set_zoom", camera_method_set_zoom},
        {"zoom", camera_method_zoom},
        {"to_world", camera_method_to_world},
        {"to_screen", camera_method_to_screen},
        {"destroy", camera_destroy},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.camera");
    set_method_table(L, camera_methods);
    lua_pushcfunction(L, camera_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado camera");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.graphic");
    lua_pushliteral(L, "malvado graphic");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg collision_world_methods[] = {
        {"add_rect", world_add_rect},
        {"raycast", world_raycast},
        {"overlap_all", world_overlap_all},
        {"get_rect", world_get_rect},
        {"update_rect", world_update_rect},
        {"remove_rect", world_remove_rect},
        {"rects", world_rects},
        {"overlap", world_overlap},
        {"sweep", world_sweep},
        {"collision", world_method_collision},
        {"move", world_method_move},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.collision_world");
    set_method_table(L, collision_world_methods);
    lua_pushcfunction(L, world_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado collision world");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.scroll");
    lua_pushliteral(L, "malvado scroll");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.region");
    lua_pushliteral(L, "malvado region");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.collision_shape");
    lua_pushliteral(L, "malvado collision shape");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg process_methods[] = {
        {"advance", process_method_advance}, {"move", process_method_move},
        {"move_towards", process_method_move_towards}, {"turn", process_method_turn},
        {"turn_towards", process_method_turn_towards}, {"distance", process_method_distance},
        {"angle_between", process_method_angle_between}, {"direction", process_method_direction},
        {"kill", process_method_kill},
        {"alive", process_alive},
        {"signal", signal_process},
        {"signal_tree", signal_tree},
        {"kill_tree", kill_tree},
        {"send", send_message},
        {"recv", process_method_recv},
        {"children", process_children},
        {"descendants", process_descendants},
        {"collision", process_collision_first},
        {"collisions", process_collision_all},
        {"set_priority", process_method_set_priority},
#ifdef MALVADO_BUILD_ASSETS
        {"animation_elapsed", process_method_animation_elapsed},
        {"animation_finished", process_method_animation_finished},
#endif
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.process");
    lua_newtable(L);
    luaL_setfuncs(L, process_methods, 0);
    lua_pushcclosure(L, self_index, 1);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, self_newindex);
    lua_setfield(L, -2, "__newindex");
    lua_pushliteral(L, "malvado process");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg image_methods[] = {
        {"size", image_size},
        {"clone", image_clone},
        {"crop", image_crop},
        {"is_mutable", image_is_mutable},
        {"get_pixel", image_get_pixel},
        {"set_pixel", image_set_pixel},
        {"clear", image_clear},
        {"fill", image_fill},
        {"get_pixels", image_get_pixels},
        {"set_pixels", image_set_pixels},
        {"blit", image_blit},
        {"encode", image_encode},
        {"save", image_save},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.image");
    set_method_table(L, image_methods);
    lua_pushcfunction(L, image_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado image");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.font");
    lua_pushcfunction(L, font_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado font");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, "malvado.legacy_sheet");
    lua_pushliteral(L, "malvado legacy sheet");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
#ifndef _WIN32
    luaL_newmetatable(L, "malvado.directory_entries");
    lua_pushcfunction(L, directory_entries_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado directory entries");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
#endif
    static const luaL_Reg sound_methods[] = {
        {"play", play_sound},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.sound");
    set_method_table(L, sound_methods);
    lua_pushcfunction(L, sound_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado sound");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg voice_methods[] = {
        {"stop", stop_sound},
        {"pause", pause_sound},
        {"resume", resume_sound},
        {"is_playing", sound_playing},
        {"set_volume", sound_volume},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.voice");
    set_method_table(L, voice_methods);
    lua_pushcfunction(L, voice_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado voice");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg music_methods[] = {
        {"is_playing", music_playing},
        {"set_volume", music_volume},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.music");
    set_method_table(L, music_methods);
    lua_pushcfunction(L, music_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado music");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
#ifdef MALVADO_BUILD_ASSETS
    static const luaL_Reg fpg_manifest_methods[] = {
        {"count", fpg_manifest_count},
        {"id_at", fpg_manifest_id_at},
        {"palette", fpg_manifest_palette},
        {"gamma", fpg_manifest_gamma},
        {"sprite", fpg_manifest_sprite},
        {"point", fpg_manifest_point},
        {"transparent_zero", fpg_manifest_transparent},
        {"graph", library_method_graph},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.fpg_manifest");
    set_method_table(L, fpg_manifest_methods);
    lua_pushcfunction(L, fpg_manifest_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado FPG manifest");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg fpg_methods[] = {
        {"count", fpg_count},
        {"id_at", fpg_id_at},
        {"palette", fpg_palette},
        {"gamma", fpg_gamma},
        {"sprite", fpg_sprite},
        {"point", fpg_point},
        {"rgba", fpg_rgba},
        {"image", fpg_image},
        {"png", fpg_png},
        {"json", fpg_json},
        {"graph", library_method_graph},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.fpg");
    set_method_table(L, fpg_methods);
    lua_pushcfunction(L, fpg_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado FPG");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg animation_methods[] = {
        {"sample", animation_sample},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.animation");
    set_method_table(L, animation_methods);
    lua_pushcfunction(L, animation_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado animation");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    static const luaL_Reg atlas_methods[] = {
        {"sprite_info", atlas_sprite_info},
        {"sprite_id", atlas_sprite_id},
        {"animation_frame", atlas_animation_frame},
        {"animation_color", atlas_animation_color},
        {"animation_repeats", atlas_animation_repeats},
        {"pivot_color", atlas_pivot_color},
        {"graph", library_method_graph},
        {NULL, NULL}
    };
    luaL_newmetatable(L, "malvado.atlas");
    set_method_table(L, atlas_methods);
    lua_pushcfunction(L, atlas_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado atlas");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
#endif
    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "v");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.process_handles");
    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "v");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.cameras");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.playing_audio");
    lua_createtable(L, LUA_VOICE_LIMIT, 0);
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.playing_voices");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "malvado.texts");
    luaL_newlib(L, functions);
    int module = lua_absindex(L, -1);
    lua_newtable(L);
    static const char *const camera_functions[] = {
        "create", "set", "move", "follow", "position", "destroy",
        "set_zoom", "zoom", "to_world", "to_screen"
    };
    for (size_t i = 0; i < sizeof(camera_functions) / sizeof(camera_functions[0]); ++i) {
        char flat_name[32];
        snprintf(flat_name, sizeof(flat_name), "camera_%s", camera_functions[i]);
        lua_getfield(L, module, flat_name);
        lua_setfield(L, -2, camera_functions[i]);
    }
    lua_setfield(L, module, "camera");
    lua_newtable(L);
    int colors_module = lua_absindex(L, -1);
    for (size_t i = 0; i < sizeof(color_operations) / sizeof(color_operations[0]); ++i) {
        const LuaColorOperation *operation = &color_operations[i];
        if (operation->palette) continue;
        lua_pushinteger(L, operation->operation);
        lua_pushcclosure(L, color_operation, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, module, operation->name);
        lua_setfield(L, colors_module, operation->alias);
    }
    lua_pushvalue(L, colors_module);
    lua_setfield(L, module, "color");
    lua_pop(L, 1);
    lua_newtable(L);
    int palette_module = lua_absindex(L, -1);
    lua_newtable(L);
    int palette_methods = lua_absindex(L, -1);
    for (size_t i = 0; i < sizeof(color_operations) / sizeof(color_operations[0]); ++i) {
        const LuaColorOperation *operation = &color_operations[i];
        if (!operation->palette) continue;
        lua_pushinteger(L, operation->operation);
        lua_pushcclosure(L, palette_operation, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, module, operation->name);
        lua_pushvalue(L, -1);
        lua_setfield(L, palette_module, operation->alias);
        if (operation->operation != PALETTE_CREATE) {
            lua_pushvalue(L, -1);
            lua_setfield(L, palette_methods, operation->alias);
        }
        lua_pop(L, 1);
    }
    lua_pushvalue(L, palette_module);
    lua_setfield(L, module, "palette");
    luaL_newmetatable(L, "malvado.palette");
    lua_pushvalue(L, palette_methods); lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, palette_gc); lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, palette_equal); lua_setfield(L, -2, "__eq");
    lua_pushliteral(L, "malvado palette"); lua_setfield(L, -2, "__metatable");
    lua_pop(L, 2);
    lua_pop(L, 1);
    lua_newtable(L);
    static const luaL_Reg image_functions[] = {
        {"load", load_image}, {"size", image_size},
        {"create", image_create},
        {"clone", image_clone},
        {"crop", image_crop},
        {"is_mutable", image_is_mutable},
        {"get_pixel", image_get_pixel},
        {"set_pixel", image_set_pixel},
        {"clear", image_clear},
        {"fill", image_fill},
        {"get_pixels", image_get_pixels},
        {"set_pixels", image_set_pixels},
        {"blit", image_blit},
        {"encode", image_encode},
        {"save", image_save},
        {NULL, NULL}
    };
    luaL_setfuncs(L, image_functions, 0);
    lua_setfield(L, -2, "image");
    /* Each name is the flat draw_* function without its prefix. */
    static const char *const draw_functions[] = {
        "draw_point", "draw_line", "draw_rect", "draw_circle", "draw_triangle", "draw_ellipse",
        "draw_polygon", "draw_polyline", "draw_arc", "draw_sector", "draw_bezier", "draw_text",
        "draw_image",
#ifdef MALVADO_BUILD_ASSETS
        "draw_sprite",
#endif
    };
    lua_newtable(L);
    for (size_t i = 0; i < sizeof(draw_functions) / sizeof(draw_functions[0]); ++i) {
        lua_getfield(L, module, draw_functions[i]);
        lua_setfield(L, -2, draw_functions[i] + strlen("draw_"));
    }
    lua_pushcfunction(L, set_color);
    lua_setfield(L, -2, "set_color");
    lua_setfield(L, -2, "draw");
    lua_newtable(L);
    lua_pushcfunction(L, game_info);
    lua_setfield(L, -2, "info");
    lua_getfield(L, module, "game_size");
    lua_setfield(L, -2, "size");
    lua_setfield(L, -2, "game");
    lua_newtable(L);
    lua_pushcfunction(L, set_window_mode); lua_setfield(L, -2, "set_mode");
    lua_pushcfunction(L, window_mode); lua_setfield(L, -2, "mode");
    lua_pushcfunction(L, set_title); lua_setfield(L, -2, "set_title");
    lua_pushcfunction(L, window_size); lua_setfield(L, -2, "size");
    lua_pushcfunction(L, set_window_size); lua_setfield(L, -2, "set_size");
    lua_getfield(L, module, "window_position"); lua_setfield(L, -2, "position");
    lua_getfield(L, module, "set_window_position"); lua_setfield(L, -2, "set_position");
    lua_getfield(L, module, "window_center"); lua_setfield(L, -2, "center");
    lua_getfield(L, module, "window_minimize"); lua_setfield(L, -2, "minimize");
    lua_getfield(L, module, "window_maximize"); lua_setfield(L, -2, "maximize");
    lua_getfield(L, module, "window_restore"); lua_setfield(L, -2, "restore");
    lua_getfield(L, module, "window_state"); lua_setfield(L, -2, "state");
    lua_getfield(L, module, "window_focused"); lua_setfield(L, -2, "focused");
    lua_getfield(L, module, "window_resized"); lua_setfield(L, -2, "resized");
    lua_getfield(L, module, "window_to_game"); lua_setfield(L, -2, "to_game");
    lua_setfield(L, -2, "window");
    lua_pushliteral(L, "windowed"); lua_setfield(L, -2, "WINDOW_MODE_WINDOWED");
    lua_pushliteral(L, "borderless"); lua_setfield(L, -2, "WINDOW_MODE_BORDERLESS");
    lua_pushliteral(L, "fullscreen"); lua_setfield(L, -2, "WINDOW_MODE_FULLSCREEN");
    lua_newtable(L);
    lua_pushinteger(L, MV_COLLISION_CIRCLE);
    lua_pushcclosure(L, graphic_create, 1);
    lua_setfield(L, -2, "circle");
    lua_pushinteger(L, MV_COLLISION_RECT);
    lua_pushcclosure(L, graphic_create, 1);
    lua_setfield(L, -2, "rect");
    lua_pushcfunction(L, region_create);
    lua_setfield(L, -2, "region");
    lua_pushcfunction(L, scroll_create);
    lua_setfield(L, -2, "scroll");
#ifdef MALVADO_BUILD_ASSETS
    lua_pushcfunction(L, graph_select);
    lua_setfield(L, -2, "graph");
    lua_pushcfunction(L, animation_select);
    lua_setfield(L, -2, "animation");
    lua_pushcfunction(L, animation_elapsed);
    lua_pushvalue(L, -1);
    lua_setfield(L, -4, "animation_elapsed");
    lua_setfield(L, -2, "animation_elapsed");
    lua_pushcfunction(L, animation_finished);
    lua_pushvalue(L, -1);
    lua_setfield(L, -4, "animation_finished");
    lua_setfield(L, -2, "animation_finished");
#endif
    /* Copy the closures, including their kind upvalues, rather than creating
     * separate constructors for the procedural interface. */
    static const char *const graphic_aliases[] = {"rect", "circle", "region", "scroll"};
    for (size_t i = 0; i < sizeof(graphic_aliases) / sizeof(graphic_aliases[0]); ++i) {
        lua_getfield(L, -1, graphic_aliases[i]);
        lua_setfield(L, -3, graphic_aliases[i]);
    }
    lua_setfield(L, -2, "graphics");
#ifdef MALVADO_BUILD_ASSETS
    lua_newtable(L);
    lua_pushcfunction(L, fpg_parse);
    lua_setfield(L, -2, "parse");
    lua_pushcfunction(L, fpg_manifest_parse);
    lua_setfield(L, -2, "parse_manifest");
    lua_setfield(L, -2, "fpg");
#endif
    lua_newtable(L);
    lua_pushinteger(L, MV_COLLISION_CIRCLE);
    lua_pushcclosure(L, collision_shape, 1);
    lua_setfield(L, -2, "circle");
    lua_pushinteger(L, MV_COLLISION_RECT);
    lua_pushcclosure(L, collision_shape, 1);
    lua_setfield(L, -2, "rect");
    lua_pushcfunction(L, collision_overlap);
    lua_setfield(L, -2, "overlap");
    lua_pushcfunction(L, collision_contains);
    lua_setfield(L, -2, "contains");
    lua_pushcfunction(L, collision_raycast);
    lua_setfield(L, -2, "raycast");
    lua_newtable(L);
    lua_pushcfunction(L, call_collision_namespace);
    lua_setfield(L, -2, "__call");
    lua_setmetatable(L, -2);
    lua_setfield(L, -2, "collision");
    lua_newtable(L);
    for (const luaL_Reg *method = collision_world_methods; method->name; ++method) {
        if (method->func == world_method_collision || method->func == world_method_move) continue;
        lua_pushcfunction(L, method->func);
        lua_setfield(L, -2, method->name);
    }
    lua_pushcfunction(L, world_create);
    lua_setfield(L, -2, "create");
    lua_setfield(L, -2, "world");
    for (size_t i = 0; i < sizeof(api_constants) / sizeof(api_constants[0]); ++i) {
        lua_pushstring(L, api_constants[i].value);
        lua_setfield(L, -2, api_constants[i].name);
    }
    lua_newtable(L);
    lua_getfield(L, -2, "process");
    lua_setfield(L, -2, "define");
    static const char *const process_functions[] = {
        "advance", "move", "move_towards", "turn", "turn_towards", "distance", "angle_between", "direction",
        "spawn", "find", "children", "descendants", "snapshot", "frame", "wait", "signal", "signal_tree", "set_priority",
        "get_priority", "kill", "alive", "kill_tree", "status", "send", "recv"
    };
    for (size_t i = 0; i < sizeof(process_functions) / sizeof(process_functions[0]); ++i) {
        lua_getfield(L, -2, process_functions[i]);
        lua_setfield(L, -2, process_functions[i]);
    }
    for (size_t i = 0; i < sizeof(api_constants) / sizeof(api_constants[0]); ++i) {
        if (strncmp(api_constants[i].name, "SIGNAL_", 7) == 0 ||
            strncmp(api_constants[i].name, "STATUS_", 7) == 0) {
            lua_pushstring(L, api_constants[i].value);
            lua_setfield(L, -2, api_constants[i].name);
        }
    }
    lua_pushcfunction(L, process_collision_first);
    lua_setfield(L, -2, "collision");
    lua_pushcfunction(L, process_collision_all);
    lua_setfield(L, -2, "collisions");
    lua_pushcfunction(L, process_query);
    lua_setfield(L, -2, "query");
    lua_pushcfunction(L, process_raycast);
    lua_setfield(L, -2, "raycast");
    lua_newtable(L);
    lua_pushcfunction(L, call_process_namespace);
    lua_setfield(L, -2, "__call");
    lua_setmetatable(L, -2);
    lua_setfield(L, -2, "process");
    luaL_newmetatable(L, "malvado.timer");
    lua_pushcfunction(L, timer_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushliteral(L, "malvado.timer");
    lua_setfield(L, -2, "__metatable");
    lua_newtable(L);
    luaL_setfuncs(L, timer_methods, 0);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    lua_newtable(L);
    luaL_setfuncs(L, timer_methods, 0);
    lua_pushcfunction(L, timer_create);
    lua_setfield(L, -2, "create");
    lua_setfield(L, -2, "timer");
    lua_newtable(L);
    static const luaL_Reg time_functions[] = {
        {"game_ms", game_time_ms}, {"ticks", game_ticks}, {"ms", time_ms},
        {"seconds", time_seconds}, {NULL, NULL}
    };
    luaL_setfuncs(L, time_functions, 0);
    lua_setfield(L, -2, "time");
    lua_newtable(L);
    static const luaL_Reg storage_functions[] = {
        {"dir", storage_dir}, {"read", storage_read}, {"write", storage_write},
        {"exists", storage_exists}, {"delete", storage_delete}, {"list", storage_list},
        {"mkdir", storage_mkdir}, {NULL, NULL}
    };
    luaL_setfuncs(L, storage_functions, 0);
    lua_setfield(L, -2, "storage");
    malvado_json_push_null(L);
    lua_setfield(L, -2, "JSON_NULL");
    lua_newtable(L);
    lua_getfield(L, -2, "json_encode");
    lua_setfield(L, -2, "encode");
    lua_getfield(L, -2, "json_decode");
    lua_setfield(L, -2, "decode");
    lua_getfield(L, -2, "json_array");
    lua_setfield(L, -2, "array");
    malvado_json_push_null(L);
    lua_setfield(L, -2, "NULL");
    lua_setfield(L, -2, "json");
    static const char *const math_names[] = {"lerp", "inverse_lerp", "clamp", "wrap", "remap",
        "approach", "normalize_angle", "lerp_angle", "angle_difference", "angle_towards", "displacement"};
    lua_newtable(L);
    int math_table = lua_gettop(L);
    for (int i = 0; i <= GAME_MATH_DISPLACEMENT; ++i) {
        lua_pushinteger(L, i);
        lua_pushcclosure(L, game_math, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, math_table - 1, math_names[i]);
        lua_setfield(L, math_table, math_names[i]);
    }
    lua_setfield(L, -2, "math");
    lua_newtable(L);
    static const char *const input_functions[] = {
        "key", "key_pressed", "key_released", "mouse_position", "mouse_game_position", "mouse_button",
        "mouse_pressed", "mouse_released", "pad_connected", "pad_button",
        "pad_pressed", "pad_released", "pad_axis", "text_input_next", "text_input_set_keyboard"
    };
    for (size_t i = 0; i < sizeof(input_functions) / sizeof(input_functions[0]); ++i) {
        lua_getfield(L, -2, input_functions[i]);
        lua_setfield(L, -2, input_functions[i]);
    }
    for (size_t i = 0; i < sizeof(api_constants) / sizeof(api_constants[0]); ++i) {
        const char *name = api_constants[i].name;
        if (strncmp(name, "KEY_", 4) == 0 || strncmp(name, "MOUSE_", 6) == 0 ||
            strncmp(name, "PAD_", 4) == 0) {
            lua_pushstring(L, api_constants[i].value);
            lua_setfield(L, -2, api_constants[i].name);
        }
    }
    lua_setfield(L, -2, "input");
    lua_newtable(L);
    lua_pushcfunction(L, diagnostic_log); lua_setfield(L, -2, "log");
    lua_pushcfunction(L, diagnostic_set_level); lua_setfield(L, -2, "set_log_level");
    lua_pushcfunction(L, diagnostic_level_get); lua_setfield(L, -2, "log_level");
    lua_pushcfunction(L, diagnostic_stats); lua_setfield(L, -2, "stats");
    lua_pushcfunction(L, debug_set); lua_setfield(L, -2, "set");
    lua_pushcfunction(L, debug_config); lua_setfield(L, -2, "config");
    static const char *const log_names[] = {"trace", "debug", "info", "warn", "error", "off"};
    static const char *const log_constants[] = {"LOG_TRACE", "LOG_DEBUG", "LOG_INFO", "LOG_WARN", "LOG_ERROR", "LOG_OFF"};
    for (size_t i = 0; i < 6; ++i) {
        lua_pushstring(L, log_names[i]); lua_setfield(L, -2, log_constants[i]);
    }
    lua_setfield(L, -2, "debug");
    lua_pushcfunction(L, debug_set); lua_setfield(L, -2, "set_debug");
    lua_pushcfunction(L, debug_config); lua_setfield(L, -2, "debug_config");
    lua_pushcfunction(L, diagnostic_stats); lua_setfield(L, -2, "debug_stats");
    for (size_t i = 0; i < 6; ++i) {
        lua_pushstring(L, log_names[i]); lua_setfield(L, -2, log_constants[i]);
    }
    register_fade_switches(L, fade_switch);
    lua_getglobal(L, "math");
    lua_getfield(L, -1, "random");
    lua_pushcclosure(L, random_range, 1);
    lua_setfield(L, -3, "rand");
    lua_getfield(L, -1, "randomseed");
    lua_pushcclosure(L, random_seed, 1);
    lua_setfield(L, -3, "rand_seed");
    lua_pop(L, 1);
    static const struct { const char *procedure; const char *method; } music_actions[] = {
        {"play_music", "play"}, {"update_music", "update"}, {"stop_music", "stop"},
        {"pause_music", "pause"}, {"resume_music", "resume"}
    };
    luaL_getmetatable(L, "malvado.music");
    lua_getfield(L, -1, "__index");
    lua_remove(L, -2);
    for (size_t i = 0; i < sizeof(music_actions) / sizeof(music_actions[0]); ++i) {
        lua_pushinteger(L, (lua_Integer)i);
        lua_pushcclosure(L, music_action, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, music_actions[i].method);
        lua_setfield(L, -3, music_actions[i].procedure);
    }
    lua_pop(L, 1);
    lua_pushvalue(L, -1);
    lua_pushlightuserdata(L, (void *)global_names);
    push_palette(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, -5, "colors");
    lua_pushcclosure(L, malvado_import_globals, 3);
    lua_setfield(L, -2, "import_globals");
    return 1;
}

static const char *const legacy_names[] = {
    "process", "frame", "font", "write", "change_text", "delete_text",
    "key", "clear_screen", "set_title", "get_screen_width", "get_screen_height",
    "load_image", "time_seconds", "rand", "fpg", "set_color", "draw_rect",
    "draw_circle", "draw_line", "fade_off", "fade_on", NULL
};

static void
legacy_global_value(lua_State *L, const char *name)
{
    lua_getfield(L, lua_upvalueindex(2), name);
    if (!lua_isnil(L, -1))
        return;
    lua_pop(L, 1);
    lua_getfield(L, lua_upvalueindex(1), strcmp(name, "fpg") == 0 ? "legacy_fpg" : name);
}

static int
legacy_import_globals(lua_State *L)
{
    for (size_t i = 0; legacy_names[i]; ++i) {
        lua_getglobal(L, legacy_names[i]);
        legacy_global_value(L, legacy_names[i]);
        int allowed = lua_isnil(L, -2) || lua_rawequal(L, -1, -2);
        lua_pop(L, 2);
        if (!allowed)
            return luaL_error(L, "global already exists: %s", legacy_names[i]);
    }
    for (size_t i = 0; legacy_names[i]; ++i) {
        legacy_global_value(L, legacy_names[i]);
        lua_setglobal(L, legacy_names[i]);
    }
    return 0;
}

static int
open_legacy_module(lua_State *L)
{
    lua_newtable(L);
    luaL_requiref(L, "malvado", open_module, 0);
    lua_newtable(L);
    lua_pushcfunction(L, legacy_frame);
    lua_setfield(L, -2, "frame");
    lua_pushinteger(L, 0);
    lua_pushcclosure(L, legacy_screen_dimension, 1);
    lua_setfield(L, -2, "get_screen_width");
    lua_pushinteger(L, 1);
    lua_pushcclosure(L, legacy_screen_dimension, 1);
    lua_setfield(L, -2, "get_screen_height");
    register_fade_switches(L, legacy_fade_switch);
    lua_pushcclosure(L, legacy_import_globals, 2);
    lua_setfield(L, -2, "import_globals");
    return 1;
}

static int
call_coroutine_operation(lua_State *L)
{
    /* Without an argument, only close uses the running coroutine. */
    int closes = lua_toboolean(L, lua_upvalueindex(2));
    lua_State *thread = closes && lua_isnone(L, 1) ? L : lua_tothread(L, 1);
    if (thread) {
        /* A process is no longer alive while its close callbacks run. */
        int managed = thread == engine.closing_thread;
        for (size_t i = 0; i < engine.count && !managed; i++)
            managed = engine.items[i].alive && engine.items[i].thread == thread;
        if (managed) {
            lua_pushboolean(L, 0);
            lua_pushliteral(L, "cannot control a managed process coroutine");
            return 2;
        }
    }
    int arguments = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, arguments, LUA_MULTRET);
    return lua_gettop(L);
}

static void
protect_process_coroutines(lua_State *L)
{
    static const char *const operations[] = {"resume", "close"};
    lua_getglobal(L, "coroutine");
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); i++) {
        lua_getfield(L, -1, operations[i]);
        lua_pushboolean(L, strcmp(operations[i], "close") == 0);
        lua_pushcclosure(L, call_coroutine_operation, 2);
        lua_setfield(L, -2, operations[i]);
    }
    lua_pop(L, 1);
}

static int
search_game_module(lua_State *L)
{
    size_t length;
    const char *name = check_string(L, 1, &length);
    if (strlen(name) != length) return 0;
    const char *module = luaL_gsub(L, name, ".", "/");
    const char *directory = mv_context_game_dir(engine.context);
    const char *suffixes[] = {".lua", "/init.lua"};
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        const char *path = lua_pushfstring(L, "%s/%s%s", directory, module, suffixes[i]);
        int result = luaL_loadfile(L, path);
        if (result == LUA_OK) {
            lua_insert(L, -2);
            return 2;
        }
        if (result != LUA_ERRFILE) return lua_error(L);
        lua_pop(L, 2);
    }
    return 0;
}

static int
game_args(lua_State *L)
{
    if (lua_gettop(L) != 0) return luaL_error(L, "expected game_args()");
    lua_newtable(L);
    lua_pushvalue(L, lua_upvalueindex(1));
    size_t count = lua_rawlen(L, -1);
    for (size_t i = 1; i <= count; ++i) {
        lua_rawgeti(L, -1, (lua_Integer)i);
        lua_rawseti(L, 1, (lua_Integer)i);
    }
    lua_settop(L, 1);
    return 1;
}

typedef struct {
    int count;
    char **values;
} GameArguments;

static int
initialize_lua(lua_State *L)
{
    const GameArguments *args = lua_touserdata(L, 1);
    luaL_openlibs(L);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "searchers");
    for (lua_Integer i = (lua_Integer)lua_rawlen(L, -1); i >= 2; --i) {
        lua_rawgeti(L, -1, i);
        lua_rawseti(L, -2, i + 1);
    }
    lua_pushcfunction(L, search_game_module);
    lua_rawseti(L, -2, 2);
    lua_pop(L, 2);
    protect_process_coroutines(L);
    luaL_requiref(L, "malvado", open_module, 0);
    int module = lua_gettop(L);
    lua_createtable(L, args->count, 0);
    for (int i = 0; i < args->count; ++i) {
        lua_pushstring(L, args->values[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_pushcclosure(L, game_args, 1);
    lua_pushvalue(L, -1);
    lua_setfield(L, module, "game_args");
    lua_getfield(L, module, "game");
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "args");
    lua_pop(L, 3);
    luaL_requiref(L, "malvado.compat.legacy", open_legacy_module, 0);
    lua_pop(L, 1);
    return 0;
}

/* Private v1 packet: semicolon-separated key=value fields. Text values use
 * lowercase hexadecimal UTF-8 bytes. No field is evaluated as Lua or shell. */
static int
startup_hex(const char *text, char **output)
{
    size_t length = strlen(text);
    if ((length & 1) || length > MALVADO_GAME_INFO_FIELD_MAX * 2u) return 0;
    char *value = malloc(length / 2 + 1);
    if (!value) return 0;
    for (size_t i = 0; i < length; i += 2) {
        int hi = text[i] >= '0' && text[i] <= '9' ? text[i] - '0' :
                 text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10 : -1;
        int lo = text[i + 1] >= '0' && text[i + 1] <= '9' ? text[i + 1] - '0' :
                 text[i + 1] >= 'a' && text[i + 1] <= 'f' ? text[i + 1] - 'a' + 10 : -1;
        if (hi < 0 || lo < 0 || (hi == 0 && lo == 0)) { free(value); return 0; }
        value[i / 2] = (char)((hi << 4) | lo);
    }
    value[length / 2] = '\0';
    *output = value;
    return 1;
}

static char *
copy_startup_fields(const char *packet)
{
    if (!packet || strlen(packet) > MALVADO_GAME_INFO_PACKET_MAX || strncmp(packet, "v1", 2) != 0 ||
        (packet[2] && packet[2] != ';') || (packet[2] == ';' && !packet[3])) return NULL;
    const char *fields = packet + (packet[2] ? 3 : 2);
    size_t size = strlen(fields) + 1;
    char *copy = malloc(size);
    if (copy) memcpy(copy, fields, size);
    return copy;
}

static int
startup_game_info(const char *packet, MvGameInfo *info, char **storage)
{
    info->name = info->version = info->id = NULL;
    storage[0] = storage[1] = storage[2] = NULL;
    char *copy = copy_startup_fields(packet);
    if (!copy) return 0;
    unsigned seen = 0;
    for (char *field = copy; *field;) {
        char *next = strchr(field, ';');
        if (next) *next++ = '\0';
        char *equals = strchr(field, '=');
        if (!equals) { free(copy); goto fail; }
        *equals++ = '\0';
        int index = strcmp(field, "n") == 0 ? 0 :
                    strcmp(field, "v") == 0 ? 1 :
                    strcmp(field, "i") == 0 ? 2 : -1;
        if (index >= 0) {
            if (seen & (1u << index) || !startup_hex(equals, &storage[index])) {
                free(copy); goto fail;
            }
            seen |= 1u << index;
        } else if (strcmp(field, "s") == 0 || strcmp(field, "r") == 0) {
            char **target = field[0] == 's' ? &startup_storage_id : &startup_storage_directory;
            unsigned bit = field[0] == 's' ? 3u : 4u;
            if (seen & (1u << bit) || !startup_hex(equals, target)) {
                free(copy); goto fail;
            }
            seen |= 1u << bit;
            if ((field[0] == 's' && mv_storage_validate_app_id(*target) != MV_STORAGE_OK) ||
                (field[0] == 'r' && ((*target)[0] != '/' || strlen(*target) > 1024))) {
                free(copy); goto fail;
            }
        }
        if (!next) break;
        if (!*next) { free(copy); goto fail; }
        field = next;
    }
    free(copy);
    info->name = storage[0]; info->version = storage[1]; info->id = storage[2];
    size_t lengths[3];
    if (!malvado_game_info_validate(info, lengths)) goto fail;
    return 1;
fail:
    for (size_t i = 0; i < 3; ++i) { free(storage[i]); storage[i] = NULL; }
    info->name = info->version = info->id = NULL;
    return 0;
}

static int
startup_packet_dimension(const char **cursor, unsigned *out)
{
    const char *p = *cursor;
    if (*p < '0' || *p > '9') return 0;
    unsigned value = 0;
    unsigned digits = 0;
    do {
        if (++digits > 4) return 0;
        unsigned digit = (unsigned)(*p - '0');
        if (value > (MV_GAME_RESOLUTION_MAX_AXIS - digit) / 10u) return 0;
        value = value * 10u + digit;
        p++;
    } while (*p >= '0' && *p <= '9');
    *cursor = p;
    *out = value;
    return 1;
}

static int
parse_startup_packet(const char *packet, MvContext *context)
{
    char *copy = copy_startup_fields(packet);
    if (!copy) return 0;
    unsigned seen = 0;
    for (char *field = copy; field && *field;) {
        char *next = strchr(field, ';');
        if (next) {
            *next++ = '\0';
            if (!*next) { free(copy); return 0; }
        }
        if (!*field) { free(copy); return 0; }
        char *value = strchr(field, '=');
        if (!value) { free(copy); return 0; }
        *value++ = '\0';
        unsigned bit = strcmp(field, "w") == 0 ? 0 : strcmp(field, "h") == 0 ? 1 :
            strcmp(field, "t") == 0 ? 2 : strcmp(field, "n") == 0 ? 3 :
            strcmp(field, "v") == 0 ? 4 : strcmp(field, "i") == 0 ? 5 :
            strcmp(field, "m") == 0 ? 6 : strcmp(field, "f") == 0 ? 7 :
            strcmp(field, "a") == 0 ? 8 : strcmp(field, "d") == 0 ? 9 :
            strcmp(field, "q") == 0 ? 10 : strcmp(field, "s") == 0 ? 12 :
            strcmp(field, "r") == 0 ? 13 : strcmp(field, "z") == 0 ? 14 : 11;
        if (bit == 11 || (seen & (1u << bit))) { free(copy); return 0; }
        seen |= 1u << bit;
        char *end = NULL;
        unsigned long parsed = strtoul(value, &end, 10);
        if (strcmp(field, "w") == 0 || strcmp(field, "h") == 0) {
            if (!*value || *end || parsed == 0 || parsed > INT_MAX) { free(copy); return 0; }
            if (field[0] == 'w') { startup_width = (int)parsed; startup_has_width = 1; }
            else { startup_height = (int)parsed; startup_has_height = 1; }
        } else if (strcmp(field, "f") == 0) {
            if (!*value || *end || parsed > 60) { free(copy); return 0; }
            startup_fps = (int)parsed; startup_has_fps = 1;
        } else if (strcmp(field, "v") == 0 || strcmp(field, "i") == 0) {
            /* Already validated and copied into the context before startup. */
        } else if (strcmp(field, "s") == 0 || strcmp(field, "r") == 0) {
            /* Storage identity and optional host directory were validated
             * before context/platform initialization. */
        } else if (strcmp(field, "t") == 0 || strcmp(field, "n") == 0 || strcmp(field, "a") == 0) {
            char *decoded = NULL;
            if (!startup_hex(value, &decoded)) { free(copy); return 0; }
            size_t decoded_length = strlen(decoded);
            if (decoded_length > MALVADO_GAME_INFO_FIELD_MAX ||
                ((field[0] == 't' || field[0] == 'n') &&
                 !malvado_game_info_text_valid(decoded, decoded_length)) ||
                (field[0] == 'a' && mv_set_assets_dir(context, decoded) != MV_OK)) {
                free(decoded); free(copy); return 0;
            }
            char **target = field[0] == 't' ? &startup_title : field[0] == 'n' ? &startup_name : &startup_assets;
            free(*target); *target = decoded;
        } else if (strcmp(field, "z") == 0) {
            if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0) { free(copy); return 0; }
            startup_resizable = value[0] == '1';
            startup_has_resizable = 1;
        } else if (strcmp(field, "m") == 0) {
            MvWindowMode mode;
            if (strcmp(value, "windowed") == 0) mode = MV_WINDOW_MODE_WINDOWED;
            else if (strcmp(value, "borderless") == 0) mode = MV_WINDOW_MODE_BORDERLESS;
            else if (strcmp(value, "fullscreen") == 0) mode = MV_WINDOW_MODE_FULLSCREEN;
            else { free(copy); return 0; }
            if (startup_has_window_mode) { free(copy); return 0; }
            startup_window_mode = mode;
            startup_has_window_mode = 1;
        } else if (strcmp(field, "q") == 0) {
            unsigned width, height;
            const char *cursor = value;
            if (!startup_packet_dimension(&cursor, &width) || *cursor++ != ',' ||
                !startup_packet_dimension(&cursor, &height) || *cursor++ != ',' ||
                (cursor[0] != 'i' && cursor[0] != 'f') || cursor[1] != '\0') {
                free(copy);
                return 0;
            }
            char scale = *cursor;
            startup_game_resolution = (MvGameResolution){(int)width, (int)height,
                scale == 'f' ? MV_SCALE_FIT : MV_SCALE_INTEGER};
            if (!mv_game_resolution_valid(&startup_game_resolution)) { free(copy); return 0; }
            startup_has_game_resolution = 1;
        } else if (strcmp(field, "d") == 0) {
            unsigned preset, mask, enabled;
            char extra;
            if (sscanf(value, "%u,%u,%u%c", &preset, &mask, &enabled, &extra) != 3 ||
                preset > 1 || mask > MV_DEBUG_ALL || (enabled & ~mask)) { free(copy); return 0; }
            if (preset && mv_debug_set(context, MV_DEBUG_ALL, MV_DEBUG_DEFAULT) != MV_OK) {
                free(copy); return 0;
            }
            if (mv_debug_set(context, mask, enabled) != MV_OK) { free(copy); return 0; }
        } else { free(copy); return 0; }
        field = next;
    }
    free(copy);
    return 1;
}

int
malvado_run(int argc, char **argv)
{
    if (engine.context || engine.L) {
        fprintf(stderr, "A Malvado runner is already active\n");
        return 2;
    }
    memset(&engine, 0, sizeof(engine));
    clear_startup_manifest();
    engine.main_camera.target_ref = LUA_NOREF;
    consume_startup_debug_override();
    int index = 1;
    int startup_log_level = -1;
    int startup_cli_mode_seen = 0;
    const char *project_root = NULL;
    const char *startup_packet = NULL;
    while (index < argc && (strcmp(argv[index], "--headless") == 0 ||
           strncmp(argv[index], "--authoring-debug=", 18) == 0 ||
           strncmp(argv[index], "--authoring-log-level=", 22) == 0 ||
           strncmp(argv[index], "--authoring-window-mode=", 24) == 0 ||
           strncmp(argv[index], "--project-root=", 15) == 0 ||
           strncmp(argv[index], "--storage-dir=", 14) == 0 ||
           strncmp(argv[index], "--project-startup=", 18) == 0)) {
        if (strcmp(argv[index], "--headless") == 0) {
            if (engine.headless) return 2;
            engine.headless = 1;
        } else if (strncmp(argv[index], "--authoring-log-level=", 22) == 0) {
            const char *value = argv[index] + 22;
            int level = diagnostic_level_name(value, strlen(value), 1);
            if (level < 0 || startup_log_level >= 0) {
                fprintf(stderr, "Invalid private authoring log-level argument\n");
                return 2;
            }
            startup_log_level = level;
        } else if (strncmp(argv[index], "--authoring-window-mode=", 24) == 0) {
            const char *mode = argv[index] + 24;
            if (startup_cli_mode_seen) return 2;
            if (strcmp(mode, "windowed") == 0) startup_cli_window_mode = MV_WINDOW_MODE_WINDOWED;
            else if (strcmp(mode, "borderless") == 0) startup_cli_window_mode = MV_WINDOW_MODE_BORDERLESS;
            else if (strcmp(mode, "fullscreen") == 0) startup_cli_window_mode = MV_WINDOW_MODE_FULLSCREEN;
            else return 2;
            startup_has_cli_window_mode = startup_cli_mode_seen = 1;
        } else if (strncmp(argv[index], "--project-root=", 15) == 0) {
            if (project_root || !argv[index][15]) return 2;
            project_root = argv[index] + 15;
        } else if (strncmp(argv[index], "--storage-dir=", 14) == 0) {
            const char *path = argv[index] + 14;
            size_t length = strlen(path);
#ifdef _WIN32
            int absolute = length > 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
#else
            int absolute = path[0] == '/';
#endif
            if (startup_storage_directory || !absolute || length > 1024) {
                fprintf(stderr, "Invalid host storage directory override\n");
                return 2;
            }
            startup_storage_directory = malloc(length + 1);
            if (!startup_storage_directory) return 1;
            memcpy(startup_storage_directory, path, length + 1);
        } else if (strncmp(argv[index], "--project-startup=", 18) == 0) {
            if (startup_packet) return 2;
            startup_packet = argv[index] + 18;
        } else {
            const char *value = argv[index] + 18;
            uint32_t flags;
            if (strcmp(value, "default") == 0) {
                flags = MV_DEBUG_DEFAULT;
            } else if (strcmp(value, "clear") == 0) {
                flags = 0;
            } else if (strncmp(value, "mask:", 5) == 0) {
                char *end = NULL;
                unsigned long parsed = strtoul(value + 5, &end, 10);
                if (!end || end == value + 5 || *end || parsed > MV_DEBUG_ALL) {
                    fprintf(stderr, "Invalid private authoring debug argument\n");
                    return 2;
                }
                flags = (uint32_t)parsed;
            } else {
                fprintf(stderr, "Invalid private authoring debug argument\n");
                return 2;
            }
            if (engine.debug_override ||
                !malvado_lua_debug_override(MV_DEBUG_ALL, flags)) {
                fprintf(stderr, "Invalid private authoring debug argument\n");
                return 2;
            }
            consume_startup_debug_override();
        }
        index++;
    }
    int script_index = index;
    if (script_index >= argc ||
        (script_index + 1 < argc && strcmp(argv[script_index + 1], "--") != 0)) {
        fprintf(stderr, "Usage: malvado-run [--headless] SCRIPT [-- GAME_ARGS...]\n");
        return 2;
    }
    int args_index = script_index + 1;
    if (args_index < argc) ++args_index;
    (void)mv_draw_state_init(&engine.draw);
    char *script = malvado_path_absolute(argv[script_index]);
    char *directory = project_root ? malvado_path_absolute(project_root) :
                      script ? malvado_path_parent(script) : NULL;
    if (!directory) {
        fprintf(stderr, "Could not determine game directory for %s\n", argv[script_index]);
        free(script);
        return 1;
    }
    MvGameInfo game_info = {NULL, NULL, NULL};
    char *game_info_storage[3] = {NULL, NULL, NULL};
    if (startup_packet && !startup_game_info(startup_packet, &game_info, game_info_storage)) {
        free(directory);
        free(script);
        fprintf(stderr, "Invalid private project startup packet\n");
        clear_startup_manifest();
        return 2;
    }
    const char *storage_id = startup_storage_id;
    /* A project ID is only the implicit default. Keep it on the context's
     * fallback path unless the host supplied a storage-root override. */
    if (!storage_id && startup_storage_directory && game_info.id &&
        mv_storage_validate_app_id(game_info.id) == MV_STORAGE_OK)
        storage_id = game_info.id;
    MvStorageConfig storage_config = {0};
    const MvStorageConfig *storage_config_ptr = NULL;
    if (storage_id) {
        storage_config.app_id = storage_id;
        storage_config.directory = startup_storage_directory;
        storage_config_ptr = &storage_config;
    }
    MvStorageStatus storage_status;
    if (storage_config_ptr) {
        engine.context = mv_context_create_with_storage(LUA_SIMULATION_HZ, 5,
            directory, (game_info.name || game_info.version || game_info.id) ? &game_info : NULL,
            storage_config_ptr, &storage_status);
    } else {
        engine.context = (game_info.name || game_info.version || game_info.id) ?
            mv_context_create_with_game_dir_and_info(LUA_SIMULATION_HZ, 5, directory, &game_info) :
            mv_context_create_with_game_dir(LUA_SIMULATION_HZ, 5, directory);
    }
    for (size_t i = 0; i < 3; ++i) free(game_info_storage[i]);
    free(directory);
    if (!engine.context) {
        free(script);
        fprintf(stderr, "Could not create Malvado context\n");
        clear_startup_manifest();
        return 1;
    }
    if (mv_context_runtime_id(engine.context, &engine.runtime_id) != MV_OK) {
        free(script);
        fprintf(stderr, "Could not identify Malvado context\n");
        mv_context_destroy(engine.context);
        engine.context = NULL;
        clear_startup_manifest();
        return 1;
    }
    if (startup_packet && !parse_startup_packet(startup_packet, engine.context)) {
        fprintf(stderr, "Invalid private project startup packet\n");
        free(script);
        mv_context_destroy(engine.context);
        engine.context = NULL;
        clear_startup_manifest();
        return 2;
    }
    (void)mv_camera_main(engine.context, &engine.main_camera.reference);
    engine.L = luaL_newstate();
    if (!engine.L) {
        free(script);
        fprintf(stderr, "Could not create Lua state\n");
        mv_context_destroy(engine.context);
        engine.context = NULL;
        clear_startup_manifest();
        return 1;
    }
    if (startup_log_level >= 0 &&
        diagnostic_apply_level(engine.context, startup_log_level, engine.headless) != MV_OK) {
        free(script);
        fprintf(stderr, "Could not set startup log level\n");
        mv_context_destroy(engine.context);
        engine.context = NULL;
        lua_close(engine.L);
        engine.L = NULL;
        clear_startup_manifest();
        return 1;
    }
    GameArguments args = {argc - args_index, argv + args_index};
    lua_pushcfunction(engine.L, initialize_lua);
    lua_pushlightuserdata(engine.L, &args);
    int status = lua_pcall(engine.L, 1, 0, 0);
    if (status == LUA_OK)
        status = luaL_loadfile(engine.L, script);
    free(script);
    if (status == LUA_OK)
        status = lua_pcall(engine.L, 0, 1, 0);
    if (status != LUA_OK) {
        const char *message = lua_type(engine.L, -1) == LUA_TSTRING ?
                              lua_tostring(engine.L, -1) : "non-string error";
        fprintf(stderr, "%s\n", message);
        engine.failed = 1;
    } else if (lua_istable(engine.L, -1)) {
        lua_pushcfunction(engine.L, start_declared_game);
        lua_pushvalue(engine.L, -2);
        if (lua_pcall(engine.L, 1, 0, 0) != LUA_OK) {
            const char *message = lua_type(engine.L, -1) == LUA_TSTRING ?
                                  lua_tostring(engine.L, -1) : "non-string error";
            fprintf(stderr, "%s\n", message);
            engine.failed = 1;
        }
    }
    mv_context_destroy(engine.context);
    engine.context = NULL;
    invalidate_dead_handles(engine.L);
    for (size_t i = 0; i < engine.count; i++)
        cleanup(&engine.items[i]);
    free(engine.items);
    engine.items = NULL;
    engine.count = 0;
    camera_stop_following(engine.L, &engine.main_camera);
    lua_close(engine.L);
    engine.L = NULL;
    if (watch_close_hook)
        watch_close_hook(engine.failed, watch_close_user);
    if (engine.audio)
        mv_audio_close();
    if (engine.window)
        mv_window_close();
    if (!engine.headless)
        malvado_platform_lua_log_level_reset();
    clear_startup_manifest();
    return engine.failed ? 1 : 0;
}
