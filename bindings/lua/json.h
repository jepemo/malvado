/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_LUA_JSON_H
#define MALVADO_LUA_JSON_H

#include "lua.h"
#include "malvado/malvado.h"
#include <stddef.h>

#define MALVADO_JSON_MAX_BYTES (4u * 1024u * 1024u)

int malvado_asset_read(lua_State *L, const MvContext *context);
int malvado_json_encode(lua_State *L);
int malvado_json_decode(lua_State *L);
int malvado_json_decode_buffer(lua_State *L, char *bytes, size_t length);
int malvado_json_array(lua_State *L);
void malvado_json_push_null(lua_State *L);
int malvado_json_is_null(lua_State *L, int index);
void malvado_json_init(lua_State *L);

#endif
