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

#ifdef MALVADO_CLI_COMPANION
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runner/check_lua.h"
#ifdef MALVADO_CLI_WATCH_HOST
#include "runner/watch_host.h"
#endif
#endif
#ifdef MALVADO_CLI_COMPANION_FPG
#include "fpg_export.h"
#endif
#include "runner/runtime.h"

int main(int argc, char **argv) {
#ifdef MALVADO_CLI_COMPANION
    if (argc >= 3 && strcmp(argv[1], "--sdk-version") == 0) {
        if (strcmp(argv[2], MALVADO_VERSION_STRING) != 0) {
            fprintf(stderr, "Incompatible Lua runner: expected %s, found %s\n",
                    argv[2], MALVADO_VERSION_STRING);
            return 1;
        }
        argv[2] = argv[0];
        argv += 2;
        argc -= 2;
    }
#ifdef MALVADO_CLI_WATCH_HOST
    const char *watch_endpoint = getenv("MALVADO_INTERNAL_WATCH_CHANNEL");
    if (watch_endpoint && *watch_endpoint) {
        char *endpoint = strdup(watch_endpoint);
        if (!endpoint) return 1;
#ifdef _WIN32
        int unset_status = _putenv_s("MALVADO_INTERNAL_WATCH_CHANNEL", "");
#else
        int unset_status = unsetenv("MALVADO_INTERNAL_WATCH_CHANNEL");
#endif
        if (unset_status != 0) {
            free(endpoint);
            return 1;
        }
        int result = malvado_watch_host_run(argc, argv, endpoint);
        free(endpoint);
        return result;
    }
#endif
    /* A watch-only gate lets the CLI attach the process to its lifetime group
       before user Lua can execute. Normal launches do not use this option. */
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--") == 0) break;
        if (strcmp(argv[i], "--watch-startup-gate") == 0) {
            if (fgetc(stdin) != '1') {
                fprintf(stderr, "malvado: watch startup gate failed\n");
                return 1;
            }
            memmove(&argv[i], &argv[i + 1], (size_t)(argc - i) * sizeof(*argv));
            --argc;
            break;
        }
    }
    if (argc == 3 && strcmp(argv[1], "--check-lua") == 0)
        return malvado_check_lua_script(argv[2]);
#endif
#ifdef MALVADO_CLI_COMPANION_FPG
    if (argc == 5 && strcmp(argv[1], "--fpg-export") == 0) {
        int transparent = strcmp(argv[2], "1") == 0;
        if (!transparent && strcmp(argv[2], "0") != 0)
            return 2;
        return malvado_fpg_export(argv[3], argv[4], transparent);
    }
#endif
    return malvado_run(argc, argv);
}
