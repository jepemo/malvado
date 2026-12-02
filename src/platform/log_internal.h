/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_PLATFORM_LOG_INTERNAL_H
#define MALVADO_PLATFORM_LOG_INTERNAL_H

/* Private Lua-runner control. This is not part of the installed SDK API. */
void malvado_platform_lua_log_level_set(int level);
void malvado_platform_lua_log_level_reset(void);

#endif
