/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#include "malvado/platform.h"

typedef struct {
    MvProcessRef styled;
    int controller;
} Scene;

static MvStepResult
actor_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)id;
    (void)user;
    return MV_STEP_YIELD;
}

static MvStepResult
controller_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)id;
    Scene *scene = user;
    if (!scene->controller++) {
        if (mv_process_signal(ctx, scene->styled.id, MV_SIGNAL_FREEZE, 0) != MV_OK ||
            mv_process_set_alpha(ctx, scene->styled, 0.25) != MV_OK)
            return MV_STEP_ERROR;
    }
    return MV_STEP_YIELD;
}

static int
set_sprite(MvContext *ctx, MvProcessId id, MvImage *image)
{
    MvProcessRef process;
    MvImageGraphic graphic = {
        .image = image,
        .region = {0, 0, mv_image_width(image), mv_image_height(image)},
        .pivot_x = mv_image_width(image) / 2.0,
        .pivot_y = mv_image_height(image) / 2.0,
    };
    return mv_process_ref_create(ctx, id, &process) == MV_OK &&
        mv_process_image_set(ctx, process, graphic) == MV_OK;
}

int
main(void)
{
    if (!mv_window_open(320, 180, "Process visual properties")) return 1;
    MvContext *ctx = mv_context_create(60, 5);
    MvImage *image = ctx ? mv_image_load(MV_VISUAL_PROPERTIES_ASSET) : NULL;
    if (!ctx || !image) {
        mv_image_destroy(image);
        mv_context_destroy(ctx);
        mv_window_close();
        return 1;
    }

    Scene scene = {0};
    MvProcessId plain_id, styled_id, multiply_id, controller_id;
    MvProcessRef plain, multiply;
    MvProcessVisual styled_visual = {
        .alpha = 0.45,
        .tint = {255, 180, 120, 255},
        .blend = MV_BLEND_ADD,
    };
    int ok = mv_process_spawn(ctx, 0, 0, actor_step, NULL, NULL, &plain_id) == MV_OK &&
        mv_process_spawn_related_with_visual(ctx, 0, 0, 0, actor_step, NULL, NULL,
                                             styled_visual, &styled_id) == MV_OK &&
        mv_process_spawn(ctx, 0, 0, actor_step, NULL, NULL, &multiply_id) == MV_OK &&
        mv_process_ref_create(ctx, styled_id, &scene.styled) == MV_OK &&
        mv_process_ref_create(ctx, plain_id, &plain) == MV_OK &&
        mv_process_ref_create(ctx, multiply_id, &multiply) == MV_OK &&
        set_sprite(ctx, plain_id, image) && set_sprite(ctx, styled_id, image) &&
        set_sprite(ctx, multiply_id, image) && mv_process_set_blend(ctx, multiply, MV_BLEND_MULTIPLY) == MV_OK &&
        mv_process_set_position(ctx, plain, 55, 90) == MV_OK &&
        mv_process_set_position(ctx, scene.styled, 160, 90) == MV_OK &&
        mv_process_set_position(ctx, multiply, 265, 90) == MV_OK &&
        mv_process_spawn(ctx, 0, 0, controller_step, NULL, &scene, &controller_id) == MV_OK;

    while (ok && !mv_window_should_close()) {
        ok = mv_process_tick(ctx) == MV_OK;
        mv_window_begin((MvColor){40, 80, 120, 255});
        ok = mv_window_draw_process_graphics(ctx) != 0;
        mv_window_end();
    }
    mv_context_destroy(ctx);
    mv_image_destroy(image);
    mv_window_close();
    return ok ? 0 : 1;
}
