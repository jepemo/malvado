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
#include <string.h>
#include "malvado/platform.h"
#include "malvado/graphic.h"
#include "malvado/collision.h"

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

int
main(int argc, char **argv)
{
    int smoke = 0, hud = 0, geometry = 0, geometry_scene = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--smoke") == 0) smoke = 1;
        else if (strcmp(argv[i], "--hud-on") == 0) hud = 1;
        else if (strcmp(argv[i], "--hud-off") == 0) hud = 0;
        else if (strcmp(argv[i], "--geometry-on") == 0) geometry_scene = geometry = 1;
        else if (strcmp(argv[i], "--geometry-off") == 0) { geometry_scene = 1; geometry = 0; }
        else return 2;
    }
    const int target_frames = smoke ? 3 : 120;
    const int sprites = 1000;
    int frames = 0;
    int ok = 1;
    double draw_seconds = 0, present_seconds = 0;
    if (!mv_window_open(800, 600, "Render benchmark"))
        return 1;
    MvContext *ctx = mv_context_create(60.0, 8);
    if (!ctx || mv_debug_set(ctx, MV_DEBUG_ALL, (hud ? MV_DEBUG_FPS | MV_DEBUG_STATS : 0) |
                             (geometry ? MV_DEBUG_COLLIDERS | MV_DEBUG_BOUNDS | MV_DEBUG_WORLD : 0)) != MV_OK) {
        mv_context_destroy(ctx);
        mv_window_close();
        return 1;
    }
    MvImage *image = mv_image_load("examples/bench/assets/colours/000.png");
    if (!image) {
        mv_context_destroy(ctx);
        mv_window_close();
        return 1;
    }
    MvCollisionWorld *world = geometry_scene ? mv_collision_world_create() : NULL;
    MvCollisionShape shape;
    if (geometry_scene && (!world || !mv_graphic_rect(16, 10, 0, &shape))) ok = 0;
    for (int i = 0; geometry_scene && ok && i < 100; ++i) {
        MvProcessId id;
        MvProcessRef ref;
        MvGraphic graphic = {.shape = shape, .color = {80, 120, 200, 255}};
        if (mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) != MV_OK ||
            mv_process_ref_create(ctx, id, &ref) != MV_OK ||
            mv_process_set_position(ctx, ref, 20 + (i % 10) * 70, 30 + (i / 10) * 50) != MV_OK ||
            mv_process_graphic_set(ctx, ref, graphic) != MV_OK) { ok = 0; break; }
        /* Alternate the default graphic-derived collider and an explicit collider. */
        MvCollisionShape explicit_shape = shape;
        explicit_shape.width = 12;
        if (mv_process_collider_bind(ctx, ref, i % 2 ? &explicit_shape : NULL) != MV_OK) ok = 0;
    }
    if (world) {
        size_t obstacle;
        for (int i = 0; i < 20; ++i)
            if (!mv_collision_world_add_rect(world, (MvRect){i * 38, 540, 30, 20}, &obstacle)) ok = 0;
        if (mv_process_tick(ctx) != MV_OK) ok = 0;
    }
    if (!ok) {
        mv_collision_world_destroy(world); mv_image_destroy(image); mv_context_destroy(ctx); mv_window_close(); return 1;
    }
    while (frames < target_frames && !mv_window_should_close()) {
        double before, drawn, presented;
        if (!mv_monotonic_time(&before)) {
            ok = 0;
            break;
        }
        mv_window_begin((MvColor){0, 0, 0, 255});
        for (int i = 0; i < sprites; ++i)
            mv_image_draw(image, (i * 31) % 780, (i * 47) % 580);
        if (!mv_window_draw_process_graphics(ctx) ||
            (geometry && !mv_window_draw_world(ctx, world, NULL)) || !mv_window_draw_debug_hud(ctx)) {
            mv_window_end();
            ok = 0;
            break;
        }
        if (!mv_monotonic_time(&drawn)) {
            mv_window_end();
            ok = 0;
            break;
        }
        mv_window_end();
        if (!mv_monotonic_time(&presented)) {
            ok = 0;
            break;
        }
        draw_seconds += drawn - before;
        present_seconds += presented - drawn;
        ++frames;
    }
    if (frames > 0)
        printf("render frames=%d sprites=%d hud=%s geometry=%s processes=%d obstacles=%d draw_ms=%.3f present_wait_ms=%.3f\n",
               frames, sprites, hud ? "on" : "off", geometry ? "on" : "off",
               geometry_scene ? 100 : 0, geometry_scene ? 20 : 0,
               1000 * draw_seconds / frames, 1000 * present_seconds / frames);
    mv_image_destroy(image);
    mv_collision_world_destroy(world);
    mv_context_destroy(ctx);
    mv_window_close();
    return ok && frames == target_frames ? 0 : 1;
}
