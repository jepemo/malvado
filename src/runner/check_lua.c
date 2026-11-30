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

#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "check_lua.h"

int
malvado_check_lua_script(const char *path)
{
    lua_State *L = luaL_newstate();
    if (!L) {
        fprintf(stderr, "Cannot create Lua state\n");
        return 1;
    }
    int result = luaL_loadfilex(L, path, "t");
    if (result != LUA_OK)
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
    else
        printf("Syntax OK: %s\n", path);
    lua_close(L);
    return result == LUA_OK ? 0 : 1;
}
