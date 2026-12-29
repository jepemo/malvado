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

#include <math.h>
#include <stdio.h>
#include "malvado/malvado.h"
#include "malvado/platform.h"
#include "malvado/graphic.h"
#include "malvado/camera.h"

typedef struct {
    MvProcessRef grid, hud, marker;
    MvCameraRef camera;
    double marker_x, marker_y;
} Navigation;

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static MvStepResult marker_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)id;
    Navigation *nav = user;
    return mv_process_set_position(ctx, nav->marker, nav->marker_x, nav->marker_y) == MV_OK ?
           MV_STEP_YIELD : MV_STEP_ERROR;
}

static MvStepResult hud_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)id;
    Navigation *nav = user;
    double zoom = 1;
    char status[96];
    MvCamera camera;
    if (mv_camera_get(ctx, nav->camera, &camera) != MV_OK ||
        mv_camera_zoom(&camera, &zoom) == 0) return MV_STEP_ERROR;
    snprintf(status, sizeof(status), "Marker: %.0f, %.0f  Zoom: %.2g",
             nav->marker_x, nav->marker_y, zoom);
    if (mv_process_draw_text(ctx, nav->hud, "Arrows: pan  Z/X: zoom  Click: select",
                             8, 8, 10, (MvColor){255, 255, 255, 255}) != MV_OK ||
        mv_process_draw_text(ctx, nav->hud, status, 8, 22, 10,
                             (MvColor){255, 255, 255, 255}) != MV_OK)
        return MV_STEP_ERROR;
    return MV_STEP_YIELD;
}

static MvStepResult grid_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)id;
    Navigation *nav = user;
    for (int x = -200; x <= 400; x += 20)
        if (mv_process_draw_line(ctx, nav->grid, x, -200, x, 300, 1,
                                 (MvColor){45, 55, 70, 255}) != MV_OK) return MV_STEP_ERROR;
    for (int y = -200; y <= 300; y += 20)
        if (mv_process_draw_line(ctx, nav->grid, -200, y, 400, y, 1,
                                 (MvColor){45, 55, 70, 255}) != MV_OK) return MV_STEP_ERROR;
    return MV_STEP_YIELD;
}

static MvStepResult navigate(MvContext *ctx, MvProcessId id, void *user)
{
    Navigation *nav = user;
    MvCamera camera;
    if (mv_camera_get(ctx, nav->camera, &camera) != MV_OK) return MV_STEP_ERROR;
    double dx = (mv_key_down(MV_KEY_RIGHT) ? 2 : 0) - (mv_key_down(MV_KEY_LEFT) ? 2 : 0);
    double dy = (mv_key_down(MV_KEY_DOWN) ? 2 : 0) - (mv_key_down(MV_KEY_UP) ? 2 : 0);
    double zoom;
    if ((dx || dy) && !mv_camera_move(&camera, dx, dy)) return MV_STEP_ERROR;
    if (mv_camera_zoom(&camera, &zoom) == 0) return MV_STEP_ERROR;
    if (mv_key_pressed(MV_KEY_Z)) zoom = fmax(1.0 / 16, zoom / 2);
    if (mv_key_pressed(MV_KEY_X)) zoom = fmin(16, zoom * 2);
    if (!mv_camera_set_zoom(&camera, zoom)) return MV_STEP_ERROR;
    if (mv_mouse_pressed(MV_MOUSE_LEFT)) {
        double x, y;
        if (mv_mouse_game_position(&x, &y) &&
            mv_camera_to_world(&camera, x, y, &nav->marker_x, &nav->marker_y)) {
            nav->marker_x = floor(nav->marker_x / 10 + .5) * 10;
            nav->marker_y = floor(nav->marker_y / 10 + .5) * 10;
        }
    }
    if (mv_camera_put(ctx, nav->camera, camera) != MV_OK) return MV_STEP_ERROR;
    (void)id;
    return MV_STEP_YIELD;
}

int main(void)
{
    MvContext *ctx = mv_context_create(60, 8);
    if (!ctx || !mv_window_open(320, 200, "Camera navigation")) {
        mv_context_destroy(ctx);
        return 1;
    }
    Navigation nav = {.marker_x = 80, .marker_y = 60};
    MvProcessId grid, marker, sprite, hud, controller;
    MvGraphic sprite_graph = {.color = {0, 255, 255, 255}};
    MvGraphic marker_graph = {.color = {255, 255, 0, 255}};
    int ok = mv_camera_main(ctx, &nav.camera) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, grid_step, NULL, &nav, &grid) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &sprite) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, marker_step, NULL, &nav, &marker) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, hud_step, NULL, &nav, &hud) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, navigate, NULL, &nav, &controller) == MV_OK &&
             mv_process_ref_create(ctx, grid, &nav.grid) == MV_OK &&
             mv_process_ref_create(ctx, marker, &nav.marker) == MV_OK &&
             mv_graphic_rect(16, 16, 0, &sprite_graph.shape) &&
             mv_graphic_rect(8, 8, 0, &marker_graph.shape);
    MvProcessRef ref;
    ok = ok && mv_process_ref_create(ctx, sprite, &ref) == MV_OK &&
         mv_process_set_position(ctx, ref, 80, 60) == MV_OK &&
         mv_process_graphic_set(ctx, ref, sprite_graph) == MV_OK &&
         mv_process_set_position(ctx, nav.marker, 80, 60) == MV_OK &&
         mv_process_graphic_set(ctx, nav.marker, marker_graph) == MV_OK &&
         mv_process_ref_create(ctx, hud, &nav.hud) == MV_OK;
    MvCameraRef screen = {0};
    ok = ok && mv_process_camera_set(ctx, nav.hud, &screen) == MV_OK;
    double previous = mv_platform_time();
    while (ok && mv_process_count(ctx) && !mv_window_should_close()) {
        double now = mv_platform_time();
        unsigned steps;
        ok = mv_context_advance(ctx, now - previous, &steps) == MV_OK;
        previous = now;
        for (unsigned i = 0; ok && i < steps; ++i) {
            mv_input_tick();
            ok = mv_process_tick(ctx) == MV_OK;
        }
        mv_window_begin((MvColor){12, 16, 24, 255});
        ok = mv_window_draw_process_graphics(ctx) != 0;
        mv_window_end();
        if (mv_window_escape_down()) break;
    }
    mv_context_destroy(ctx);
    mv_window_close();
    return ok ? 0 : 1;
}
