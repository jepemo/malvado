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
#include "game_directory.h"
#include "runner/project_runtime.h"
#include "runner/runtime.h"

int
main(int argc, char **argv)
{
    MalvadoProjectRuntime runtime;
#ifdef __APPLE__
    if (argc == 2 && strncmp(argv[1], "-psn_", 5) == 0) argc = 1;
#endif
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--headless") != 0)) {
        fprintf(stderr, "Usage: game [--headless]\n");
        return 2;
    }
    if (!malvado_enter_game_directory()) {
        fprintf(stderr, "Cannot open game directory\n");
        return 1;
    }
    if (malvado_read_project_runtime(&runtime) < 0) {
        fprintf(stderr, "Invalid generated project runtime file\n");
        return 2;
    }
    if (argc == 2) {
        char *args[6] = {argv[0], "--headless", "--project-root=.", NULL, NULL, NULL};
        int count = 3;
        if (runtime.present) {
            args[count] = malloc(strlen(runtime.packet) + 19);
            if (!args[count]) return 1;
            sprintf(args[count++], "--project-startup=%s", runtime.packet);
        }
        args[count++] = runtime.entry;
        int result = malvado_run(count, args);
        free(runtime.present ? args[3] : NULL);
        return result;
    }
    char *args[5] = {argv[0], "--project-root=.", NULL, NULL, NULL};
    int count = 2;
    if (runtime.present) {
        args[count] = malloc(strlen(runtime.packet) + 19);
        if (!args[count]) return 1;
        sprintf(args[count++], "--project-startup=%s", runtime.packet);
    }
    args[count++] = runtime.entry;
    int result = malvado_run(count, args);
    free(runtime.present ? args[2] : NULL);
    return result;
}
