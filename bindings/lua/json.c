/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||_\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "json.h"
#include "core/file_io.h"
#include "lauxlib.h"
#include "yyjson.h"
#include "malvado/malvado.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { JSON_MAX_BYTES = 4 * 1024 * 1024, JSON_MAX_DEPTH = 64,
       JSON_MAX_FIELDS = 4096, JSON_STACK_MARGIN = 16 };

typedef struct {
    const MvContext *context;
    char *bytes;
    size_t length;
    yyjson_doc *document;
} AssetWork;

static int
decode_value(lua_State *L, yyjson_val *value, size_t depth, int root)
{
    switch (yyjson_get_type(value)) {
    case YYJSON_TYPE_NULL:
        if (root) { lua_pushnil(L); return 1; }
        return 0;
    case YYJSON_TYPE_BOOL:
        lua_pushboolean(L, yyjson_get_bool(value)); return 1;
    case YYJSON_TYPE_STR:
        lua_pushlstring(L, yyjson_get_str(value), yyjson_get_len(value)); return 1;
    case YYJSON_TYPE_NUM: {
        if (yyjson_is_int(value)) {
            if (yyjson_is_sint(value)) {
                int64_t integer = yyjson_get_sint(value);
                if (integer < LUA_MININTEGER || integer > LUA_MAXINTEGER)
                    return luaL_error(L, "JSON integer is outside the Lua signed integer range");
                lua_pushinteger(L, (lua_Integer)integer);
                return 1;
            }
            uint64_t integer = yyjson_get_uint(value);
            if (integer > (uint64_t)LUA_MAXINTEGER)
                return luaL_error(L, "JSON integer is outside the Lua signed integer range");
            lua_pushinteger(L, (lua_Integer)integer);
            return 1;
        }
        double number = yyjson_get_num(value);
        if (!isfinite(number)) return luaL_error(L, "JSON real is not finite");
        lua_pushnumber(L, (lua_Number)number);
        return 1;
    }
    case YYJSON_TYPE_RAW: {
        const char *raw = yyjson_get_raw(value);
        size_t length = yyjson_get_len(value);
        /* yyjson leaves out-of-range numbers as raw tokens instead of rounding integers. */
        if (memchr(raw, '.', length) || memchr(raw, 'e', length) || memchr(raw, 'E', length))
            return luaL_error(L, "JSON real is not finite or representable");
        return luaL_error(L, "JSON integer is outside the Lua signed integer range");
    }
    case YYJSON_TYPE_ARR: {
        if (depth > JSON_MAX_DEPTH) return luaL_error(L, "JSON nesting exceeds 64 levels");
        size_t count = yyjson_arr_size(value);
        if (count > JSON_MAX_FIELDS) return luaL_error(L, "JSON array has too many values");
        lua_createtable(L, (int)count, 0);
        int table = lua_gettop(L), index = 1;
        yyjson_arr_iter iter = yyjson_arr_iter_with(value);
        yyjson_val *item;
        while ((item = yyjson_arr_iter_next(&iter))) {
            if (yyjson_get_type(item) == YYJSON_TYPE_NULL)
                return luaL_error(L, "JSON null array members are not supported");
            decode_value(L, item, depth + 1, 0);
            lua_rawseti(L, table, index++);
        }
        return 1;
    }
    case YYJSON_TYPE_OBJ: {
        if (depth > JSON_MAX_DEPTH) return luaL_error(L, "JSON nesting exceeds 64 levels");
        size_t count = yyjson_obj_size(value);
        if (count > JSON_MAX_FIELDS) return luaL_error(L, "JSON object has too many fields");
        lua_createtable(L, 0, (int)count);
        int table = lua_gettop(L);
        yyjson_obj_iter iter = yyjson_obj_iter_with(value);
        yyjson_val *key;
        while ((key = yyjson_obj_iter_next(&iter))) {
            yyjson_val *member = yyjson_obj_iter_get_val(key);
            lua_pushlstring(L, yyjson_get_str(key), yyjson_get_len(key));
            if (!decode_value(L, member, depth + 1, 0)) lua_pushnil(L);
            lua_rawset(L, table);
        }
        return 1;
    }
    default:
        return luaL_error(L, "invalid JSON value");
    }
}

static int
asset_read_protected(lua_State *L)
{
    AssetWork *work = lua_touserdata(L, lua_upvalueindex(1));
    size_t format_length = 0;
    const char *path = lua_tostring(L, 1);
    const char *format = NULL;
    if (!lua_isnoneornil(L, 2)) format = luaL_checklstring(L, 2, &format_length);
    if (format && memchr(format, '\0', format_length)) return luaL_error(L, "asset_read format must not contain NUL bytes");
    if (format && (format_length != 4 || memcmp(format, "json", 4)))
        return luaL_error(L, "unknown asset_read format (expected 'json')");
    MvResult result = format
        ? malvado_asset_read_bounded(work->context, path, JSON_MAX_BYTES, &work->bytes, &work->length)
        : mv_asset_read(work->context, path, &work->bytes, &work->length);
    if (result != MV_OK) {
        const char *meaning = result == MV_NOT_FOUND ? "not found" :
            result == MV_INVALID_ARGUMENT ? "invalid path or argument" :
            result == MV_OUT_OF_MEMORY ? "out of memory" :
             result == MV_OVERFLOW ? (format ? "JSON input exceeds 4 MiB" : "file exceeds the 64 MiB limit") :
             "I/O error (expected a readable regular file)";
        return luaL_error(L, "%s", meaning);
    }
    if (!format) {
        lua_pushlstring(L, work->bytes, work->length);
        return 1;
    }
    if (!lua_checkstack(L, JSON_MAX_DEPTH * 3 + JSON_STACK_MARGIN))
        return luaL_error(L, "cannot reserve Lua stack for JSON conversion");
    yyjson_read_err error;
    work->document = yyjson_read_opts(work->bytes, work->length,
        YYJSON_READ_BIGNUM_AS_RAW, NULL, &error);
    if (!work->document)
        return luaL_error(L, "invalid JSON at byte %d: %s", (int)error.pos,
                          error.msg ? error.msg : "parse error");
    return decode_value(L, yyjson_doc_get_root(work->document), 1, 1);
}

int
malvado_asset_read(lua_State *L, const MvContext *context)
{
    if (lua_gettop(L) < 1 || lua_gettop(L) > 2 || lua_type(L, 1) != LUA_TSTRING ||
        (!lua_isnoneornil(L, 2) && lua_type(L, 2) != LUA_TSTRING))
        return luaL_error(L, "expected asset_read(path, format?) with a string path and optional string format");
    size_t path_length;
    const char *path = lua_tolstring(L, 1, &path_length);
    if (memchr(path, '\0', path_length)) return luaL_error(L, "asset_read path must not contain NUL bytes");
    lua_settop(L, 2);
    AssetWork work = {.context = context};
    lua_pushlightuserdata(L, &work);
    lua_pushcclosure(L, asset_read_protected, 1);
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    int status = lua_pcall(L, 2, 1, 0);
    yyjson_doc_free(work.document);
    mv_asset_bytes_free(work.bytes);
    if (status == LUA_ERRMEM) return lua_error(L);
    if (status != LUA_OK) return luaL_error(L, "asset_read '%s': %s", path, lua_tostring(L, -1));
    return 1;
}
