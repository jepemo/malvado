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
    int headless = argc > 1 && strcmp(argv[1], "--headless") == 0;
    int first_game_arg = headless ? 2 : 1;
    if (first_game_arg < argc && strcmp(argv[first_game_arg], "--") == 0)
        ++first_game_arg;
    if (!malvado_enter_game_directory()) {
        fprintf(stderr, "Cannot open game directory\n");
        return 1;
    }
    if (malvado_read_project_runtime(&runtime) < 0) {
        fprintf(stderr, "Invalid generated project runtime file\n");
        return 2;
    }
    int game_count = argc - first_game_arg;
    char **args = calloc((size_t)game_count + 7, sizeof(*args));
    if (!args) return 1;
    args[0] = argv[0];
    int count = 1;
    if (headless) args[count++] = "--headless";
    args[count++] = "--project-root=.";
    char *packet = NULL;
    if (runtime.present) {
        packet = malloc(strlen(runtime.packet) + 19);
        if (!packet) { free(args); return 1; }
        sprintf(packet, "--project-startup=%s", runtime.packet);
        args[count++] = packet;
    }
    args[count++] = runtime.entry;
    if (game_count > 0) {
        args[count++] = "--";
        for (int i = first_game_arg; i < argc; ++i) args[count++] = argv[i];
    }
    int result = malvado_run(count, args);
    free(packet);
    free(args);
    return result;
}
