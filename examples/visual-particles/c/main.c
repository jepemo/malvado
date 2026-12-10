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

#include <math.h>
#include <stdlib.h>
#include "malvado/platform.h"

typedef struct {
    double x, y, vx, vy, age;
} Particle;

typedef struct {
    MvImage *image;
    double phase;
    unsigned index;
} Emitter;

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

static MvStepResult
particle_step(MvContext *ctx, MvProcessId id, void *user)
{
    Particle *particle = user;
    particle->age += 1.0 / 60.0;
    particle->x += particle->vx / 60.0;
    particle->y += particle->vy / 60.0;
    MvProcessRef process;
    if (mv_process_ref_create(ctx, id, &process) != MV_OK ||
        mv_process_set_position(ctx, process, particle->x, particle->y) != MV_OK ||
        mv_process_set_alpha(ctx, process, fmax(0, 1 - particle->age / 1.4)) != MV_OK)
        return MV_STEP_ERROR;
    return particle->age < 1.4 ? MV_STEP_YIELD : MV_STEP_DONE;
}

static void
particle_destroy(void *user)
{
    free(user);
}

static MvStepResult
emitter_step(MvContext *ctx, MvProcessId id, void *user)
{
    Emitter *emitter = user;
    emitter->phase += 1.0 / 60.0;
    if (emitter->phase >= 0.2) {
        emitter->phase -= 0.2;
        double angle = (++emitter->index) * 2.399;
        Particle *particle = calloc(1, sizeof(*particle));
        if (!particle) return MV_STEP_ERROR;
        particle->x = particle->y = 160;
        particle->vx = cos(angle) * 55;
        particle->vy = sin(angle) * 55;
        MvProcessId particle_id;
        if (mv_process_spawn(ctx, id, 0, particle_step, particle_destroy,
                             particle, &particle_id) != MV_OK) {
            free(particle);
            return MV_STEP_ERROR;
        }
        if (!set_sprite(ctx, particle_id, emitter->image)) return MV_STEP_ERROR;
        MvProcessRef process;
        if (mv_process_ref_create(ctx, particle_id, &process) != MV_OK ||
            mv_process_set_position(ctx, process, particle->x, particle->y) != MV_OK)
            return MV_STEP_ERROR;
    }
    return MV_STEP_YIELD;
}

int
main(void)
{
    if (!mv_window_open(320, 180, "Process particles")) return 1;
    MvContext *ctx = mv_context_create(60, 5);
    MvImage *image = ctx ? mv_image_load("examples/features/image/assets/tile.png") : NULL;
    if (!ctx || !image) {
        mv_image_destroy(image);
        mv_context_destroy(ctx);
        mv_window_close();
        return 1;
    }
    Emitter emitter = {.image = image};
    MvProcessId emitter_id;
    int ok = mv_process_spawn(ctx, 0, 0, emitter_step, NULL, &emitter, &emitter_id) == MV_OK;
    while (ok && !mv_window_should_close()) {
        ok = mv_process_tick(ctx) == MV_OK;
        mv_window_begin((MvColor){0, 0, 0, 255});
        ok = mv_window_draw_process_graphics(ctx) != 0;
        mv_window_end();
    }
    mv_context_destroy(ctx);
    mv_image_destroy(image);
    mv_window_close();
    return ok ? 0 : 1;
}
