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
#include <stdint.h>
#include "test_check.h"
#include "raylib.h"
#include "runner/runtime.h"

typedef struct {
    int phase;
    int64_t worker;
    int64_t controller;
} Probe;

static int
has_light_pixels(void)
{
    Image image = LoadImageFromScreen();
    TEST_CHECK(image.data);
    int light = 0;
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            Color color = GetImageColor(image, x, y);
            if (color.r > 100 || color.g > 100 || color.b > 100)
                light++;
        }
    }
    UnloadImage(image);
    return light != 0;
}

static void
inspect(void *user)
{
    Probe *p = user;
    MalvadoProcessInfo info[2];
    size_t total;
    int64_t tick;
    int snapshot_ok = malvado_debug_snapshot(info, 2, &total, &tick);
    TEST_CHECK(snapshot_ok);
    if (p->phase == 0) {
        TEST_CHECK(tick >= 1 && total == 2);
        p->worker = info[0].id;
        p->controller = info[1].id;
        int signaled = malvado_debug_signal(p->worker, "freeze");
        TEST_CHECK(signaled);
    } else if (p->phase == 1) {
        int light = has_light_pixels();
        TEST_CHECK(light);
        int signaled = malvado_debug_signal(p->worker, "sleep");
        TEST_CHECK(signaled);
    } else if (p->phase == 2) {
        int light = has_light_pixels();
        TEST_CHECK(!light);
        int signaled = malvado_debug_signal(p->worker, "wakeup");
        TEST_CHECK(signaled);
    } else if (p->phase == 3) {
        /* The worker draws during this tick; it is presented on the next frame. */
    } else if (p->phase == 4) {
        int light = has_light_pixels();
        TEST_CHECK(light);
        int worker_signaled = malvado_debug_signal(p->worker, "kill");
        TEST_CHECK(worker_signaled);
        int controller_signaled = malvado_debug_signal(p->controller, "kill");
        TEST_CHECK(controller_signaled);
    }
    p->phase++;
}

int
main(int argc, char **argv)
{
    TEST_CHECK(argc == 2);
    Probe probe = {0};
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(inspect, &probe);
    int status = malvado_run(2, args);
    malvado_debug_set_frame_hook(NULL, NULL);
    TEST_CHECK(status == 0 && probe.phase >= 5);
    return 0;
}
