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
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "runner/runtime.h"

typedef struct {
    int phase;
    int64_t id;
    int expect_unstaged;
    int expected_log_level;
} Probe;

static void
inspect(void *user)
{
    Probe *probe = user;
    MalvadoProcessInfo info;
    size_t total;
    int64_t tick;
    assert(malvado_debug_snapshot(&info, 1, &total, &tick));
    if (probe->expected_log_level >= 0) {
        MvDiagnosticLevel level;
        assert(mv_diagnostic_get_level(malvado_debug_context(), &level) == MV_OK);
        assert(level == probe->expected_log_level);
    }
    uint32_t debug_flags = 0;
    assert(mv_debug_config(malvado_debug_context(), &debug_flags) == MV_OK);
    if (probe->expect_unstaged)
        /* Without a live override, only the game's own startup options
         * remain: the probe game starts with fps on and colliders off. */
        assert(debug_flags == MV_DEBUG_FPS);
    else
        assert(!(debug_flags & MV_DEBUG_FPS) && (debug_flags & MV_DEBUG_COLLIDERS));
    if (probe->phase == 0) {
        char *nested[] = {"malvado-run", "--headless", "unused.lua"};
        assert(malvado_run(3, nested) == 2);
        assert(tick == 1 && total == 1 && strcmp(info.status, "running") == 0);
        probe->id = info.id;
        assert(malvado_debug_signal(info.id, "freeze"));
        assert(malvado_debug_pause(1));
        probe->phase = 1;
    } else if (probe->phase == 1) {
        assert(tick == 1 && strcmp(info.status, "frozen") == 0);
        assert(malvado_debug_step());
        probe->phase = 2;
    } else if (probe->phase == 2) {
        assert(tick == 2 && strcmp(info.status, "frozen") == 0);
        assert(malvado_debug_signal(probe->id, "wakeup"));
        assert(malvado_debug_pause(0));
        probe->phase = 3;
    } else if (probe->phase == 3) {
        assert(tick == 3 && strcmp(info.status, "running") == 0);
        assert(malvado_debug_signal(probe->id, "kill"));
        probe->phase = 4;
    } else {
        assert(tick == 4 && total == 0);
        probe->phase = 5;
    }
}

int
main(int argc, char **argv)
{
    assert(argc == 4);
    Probe probe = {.expected_log_level = -1};
    char *args[] = {"malvado-run", "--headless", argv[1]};
    size_t total;
    int64_t tick;
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    malvado_debug_set_hook(inspect, &probe);
    assert(malvado_lua_debug_override(MV_DEBUG_FPS | MV_DEBUG_COLLIDERS,
                                      MV_DEBUG_COLLIDERS));
    int status = malvado_run(3, args);
    malvado_debug_set_hook(NULL, NULL);
    assert(status == 0 && probe.phase == 5);
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    Probe second = {.expected_log_level = -1};
    malvado_debug_set_hook(inspect, &second);
    assert(malvado_lua_debug_override(MV_DEBUG_FPS | MV_DEBUG_COLLIDERS,
                                      MV_DEBUG_COLLIDERS));
    status = malvado_run(3, args);
    malvado_debug_set_hook(NULL, NULL);
    assert(status == 0 && second.phase == 5);
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    /* Regression: a staged override must be consumed even by a run that never
     * starts a game, and must not leak into the next same-host invocation. */
    assert(malvado_lua_debug_override(MV_DEBUG_STATS, MV_DEBUG_STATS));
    char *silent[] = {"malvado-run", "--headless", "--authoring-log-level=trace", argv[2]};
    assert(malvado_run(4, silent) == 0);
    Probe unstaged = {.expected_log_level = MV_DIAG_INFO};
    unstaged.expect_unstaged = 1;
    malvado_debug_set_hook(inspect, &unstaged);
    status = malvado_run(3, args);
    malvado_debug_set_hook(NULL, NULL);
    assert(status == 0 && unstaged.phase == 5);
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    /* The private argv override path consumes into the same per-run state. */
    char *invalid[] = {"malvado-run", "--headless", "--authoring-log-level=INFO", argv[1]};
    assert(malvado_run(4, invalid) == 2);
    char *failed[] = {"malvado-run", "--headless", "--authoring-log-level=trace", argv[3]};
    assert(malvado_run(4, failed) == 1);
    Probe after_failure = {.expected_log_level = MV_DIAG_INFO, .expect_unstaged = 1};
    malvado_debug_set_hook(inspect, &after_failure);
    status = malvado_run(3, args);
    malvado_debug_set_hook(NULL, NULL);
    assert(status == 0 && after_failure.phase == 5);
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    Probe arg_override = {.expected_log_level = MV_DIAG_ERROR};
    char *flagged[] = {"malvado-run", "--headless", "--authoring-debug=mask:4",
                       "--authoring-log-level=error", argv[1]};
    malvado_debug_set_hook(inspect, &arg_override);
    status = malvado_run(5, flagged);
    malvado_debug_set_hook(NULL, NULL);
    assert(status == 0 && arg_override.phase == 5);
    assert(!malvado_debug_snapshot(NULL, 0, &total, &tick));
    /* The additive v1 mode field accepts its exact enum strings and rejects
     * malformed or repeated values before loading the game. */
    char *old_packet[] = {"malvado-run", "--headless", "--project-startup=v1", argv[2]};
    assert(malvado_run(4, old_packet) == 0);
    char *window_packet[] = {"malvado-run", "--headless", "--project-startup=v1;m=windowed", argv[2]};
    assert(malvado_run(4, window_packet) == 0);
    char *invalid_mode[] = {"malvado-run", "--headless", "--project-startup=v1;m=Windowed", argv[1]};
    assert(malvado_run(4, invalid_mode) == 2);
    char *duplicate_mode[] = {"malvado-run", "--headless", "--project-startup=v1;m=windowed;m=fullscreen", argv[1]};
    assert(malvado_run(4, duplicate_mode) == 2);
    char *invalid_override[] = {"malvado-run", "--headless", "--authoring-window-mode=Windowed", argv[1]};
    assert(malvado_run(4, invalid_override) == 2);
    return 0;
}
