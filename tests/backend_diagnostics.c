/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | |\ V ( ( | (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/platform.h"
#include "raylib.h"
#include "platform/log_internal.h"
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static void
native_log_callback(int level, const char *format, va_list args)
{
    (void)level;
    fputs("[native-hook] ", stderr);
    vfprintf(stderr, format ? format : "", args);
    fputc('\n', stderr);
}

int
main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "exit-value") == 0) return EXIT_FAILURE;
    SetTraceLogCallback(native_log_callback);
    SetTraceLogLevel(LOG_TRACE);
    if (argc > 1 && strcmp(argv[1], "window-failure") == 0)
        return mv_window_open(320, 240, "backend diagnostic failure") ? 0 : 2;
    if (argc > 1 && strcmp(argv[1], "window-cycle") == 0) {
        for (int window = 0; window < 2; ++window) {
            if (!mv_window_open(320, 240, "backend diagnostic cycle")) return 2;
            TraceLog(LOG_INFO, "malvado window cycle %d", window + 1);
            mv_window_close();
        }
        return 0;
    }
    int lua_override = argc > 1 && strcmp(argv[1], "lua-override") == 0;
    int lua_override_post = argc > 1 && strcmp(argv[1], "lua-override-post") == 0;
    if (lua_override) malvado_platform_lua_log_level_set(MV_DIAG_INFO);
    int audio_ready = mv_audio_open(); /* Installs the callback before raylib init. */
    if (lua_override) {
        TraceLog(LOG_INFO, "malvado lua override probe");
        mv_audio_close();
        malvado_platform_lua_log_level_reset();
        TraceLog(LOG_INFO, "malvado lua reset probe");
        return audio_ready ? 0 : 2;
    }
    if (lua_override_post) {
        malvado_platform_lua_log_level_set(MV_DIAG_INFO);
        TraceLog(LOG_INFO, "malvado lua post-override probe");
        malvado_platform_lua_log_level_reset();
        TraceLog(LOG_INFO, "malvado lua post-reset probe");
        mv_audio_close();
        return audio_ready ? 0 : 2;
    }
    if (argc > 1 && strcmp(argv[1], "fatal") == 0) {
        TraceLog(LOG_FATAL, "malvado fatal probe");
        return 91;
    }
    TraceLog(LOG_TRACE, "malvado trace probe");
    TraceLog(LOG_DEBUG, "malvado debug probe");
    TraceLog(LOG_INFO, "malvado info probe");
    TraceLog(LOG_WARNING, "malvado warn probe");
    TraceLog(LOG_ERROR, "malvado error probe\nsecond line");
    mv_audio_close();
    TraceLog(LOG_WARNING, "malvado closed probe");
    (void)mv_audio_open();
    TraceLog(LOG_WARNING, "malvado reopened probe");
    mv_audio_close();
    return audio_ready ? 0 : 2;
}
