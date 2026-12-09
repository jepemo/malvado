/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \\
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_|\_\___|\_| \_/\__,_|\__,_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#ifndef MALVADO_NATIVE_ASSETS_H
#define MALVADO_NATIVE_ASSETS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "../core/game_info_packet.h"
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

/* Apply export metadata only for a launcher-designated root. An explicit
 * managed override always wins. The launcher process is isolated from callers. */
static int
malvado_native_game_info_load(const char *root)
{
    char path[8192], packet[16385];
    char decoded_storage[MALVADO_GAME_INFO_PACKET_MAX / 2 + 3];
    MalvadoDecodedGameInfo decoded;
    FILE *file;
    if (snprintf(path, sizeof(path), "%s%s.malvado-game-info", root,
                 root[strlen(root) - 1] == '/' || root[strlen(root) - 1] == '\\' ? "" : "/")
        >= (int)sizeof(path)) return 0;
    file = fopen(path, "rb");
    if (!file) {
        if (errno != ENOENT) return 0;
#ifdef _WIN32
        return _putenv_s("MALVADO_PROJECT_INFO", "") == 0;
#else
        return unsetenv("MALVADO_PROJECT_INFO") == 0;
#endif
    }
    size_t length = fread(packet, 1, sizeof(packet), file);
    int invalid = ferror(file);
    if (fclose(file) != 0) invalid = 1;
    if (length == 0 || length > 16384) invalid = 1;
    if (!invalid) {
        if (!malvado_game_info_packet_decode(packet, length, &decoded,
                decoded_storage, sizeof(decoded_storage))) invalid = 1;
    }
    if (invalid) return 0;
    packet[length] = '\0';
#ifdef _WIN32
    return _putenv_s("MALVADO_PROJECT_INFO", packet) == 0;
#else
    return setenv("MALVADO_PROJECT_INFO", packet, 1) == 0;
#endif
}

static int
malvado_native_assets_load(const char *root)
{
    char sidecar[8192], directory[4096];
    FILE *file;
    size_t length;
    if (!root || !*root) return 1;
    if (!malvado_native_game_info_load(root)) return 0;
    if (getenv("MALVADO_ASSETS_DIR")) return 1;
    if (snprintf(sidecar, sizeof(sidecar), "%s%s.malvado-assets", root,
                 root[strlen(root) - 1] == '/' || root[strlen(root) - 1] == '\\' ? "" : "/")
        >= (int)sizeof(sidecar)) return 0;
    file = fopen(sidecar, "rb");
    if (!file) return 1;
    length = fread(directory, 1, sizeof(directory), file);
    int invalid = ferror(file);
    if (fclose(file) != 0) invalid = 1;
    if (invalid || length < 2 || length == sizeof(directory) || directory[length - 1] != '\n')
        return 0;
    directory[--length] = '\0';
    if (!length || directory[0] == '/' || strchr(directory, '\\') ||
        memchr(directory, '\n', length) || memchr(directory, '\r', length)) return 0;
    for (size_t i = 0; i < length; ++i)
        if ((unsigned char)directory[i] < 32 || (unsigned char)directory[i] == 127) return 0;
    for (const char *component = directory; *component;) {
        const char *end = strchr(component, '/');
        size_t size = end ? (size_t)(end - component) : strlen(component);
        if (!size || (size == 1 && component[0] == '.') ||
            (size == 2 && component[0] == '.' && component[1] == '.') ||
            (end && !end[1])) return 0;
        component = end ? end + 1 : component + size;
    }
    char absolute[8192];
    if (snprintf(absolute, sizeof(absolute), "%s%s%s", root,
                 root[strlen(root) - 1] == '/' || root[strlen(root) - 1] == '\\' ? "" : "/",
                 directory) >= (int)sizeof(absolute)) return 0;
#ifdef _WIN32
    return _putenv_s("MALVADO_ASSETS_DIR", absolute) == 0;
#else
    return setenv("MALVADO_ASSETS_DIR", absolute, 1) == 0;
#endif
}

#endif
