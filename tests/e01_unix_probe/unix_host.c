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
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

int main(void)
{
    const pid_t host = getpid();
    const pid_t shelter = getpgid(getppid());
    char command[16];
    while (fgets(command, sizeof(command), stdin)) {
        if (strcmp(command, "start\n") == 0) {
            if (setpgid(0, 0) < 0) {
                perror("enter generation process group");
                return 1;
            }
            lua_State *lua = luaL_newstate();
            if (!lua) return 1;
            luaL_openlibs(lua);
            const char *script =
                "local pid_file = assert(os.getenv('WATCH_PID_FILE'))\n"
                "assert(os.execute('sleep 120 </dev/null >/dev/null 2>&1 & echo $! > ' .. pid_file))\n"
                "local p = assert(io.popen('sleep 120 </dev/null >/dev/null 2>&1 & echo $!'))\n"
                "local pipe_pid = assert(p:read('*n'))\n"
                "assert(p:close())\n"
                "local f = assert(io.open(pid_file))\n"
                "local execute_pid = assert(f:read('*n'))\n"
                "f:close()\n"
                "return execute_pid, pipe_pid\n";
            if (luaL_dostring(lua, script) != LUA_OK) {
                fprintf(stderr, "%s\n", lua_tostring(lua, -1));
                lua_close(lua);
                return 1;
            }
            const long execute_pid = (long)lua_tointeger(lua, -2);
            const long pipe_pid = (long)lua_tointeger(lua, -1);
            lua_close(lua);
            printf("%d %d %ld %ld\n", (int)host, (int)getpgrp(), execute_pid, pipe_pid);
        } else if (strcmp(command, "release\n") == 0) {
            if (setpgid(0, shelter) < 0) {
                perror("move host out of generation group");
                return 1;
            }
            printf("released %d %d\n", (int)host, (int)getpgrp());
        } else if (strcmp(command, "ping\n") == 0) {
            printf("pong %d\n", (int)host);
        } else if (strcmp(command, "quit\n") == 0) {
            return 0;
        } else {
            return 1;
        }
        fflush(stdout);
    }
    return 0;
}
