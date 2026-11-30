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

#ifdef MALVADO_CLI_SPIKE
#include <string.h>
#include "runner/check_lua.h"
#endif
#include "runner/runtime.h"

int main(int argc, char **argv) {
#ifdef MALVADO_CLI_SPIKE
    if (argc == 3 && strcmp(argv[1], "--check-lua") == 0)
        return malvado_check_lua_script(argv[2]);
#endif
    return malvado_run(argc, argv);
}
