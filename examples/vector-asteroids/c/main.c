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
#include <stdlib.h>
#include "malvado/collision.h"
#include "malvado/graphic.h"
#include "malvado/platform.h"

enum { WIDTH = 640, HEIGHT = 480, ROCK_RADIUS = 40, ROCK_CORNERS = 8 };
enum { ROCK = 1, SHIP }; /* Process types for collisions and searches. */

static const MvColor BLACK = {0, 0, 0, 255};
static const MvColor WHITE = {255, 255, 255, 255};
static const MvColor CYAN = {0, 255, 255, 255};
static const MvColor ORANGE = {255, 165, 0, 255};
/* Corner distances, in rock radii. */
static const double ROCK_SHAPE[ROCK_CORNERS] = {1, 0.75, 1, 0.85, 0.7, 1, 0.8, 0.95};
static int score;

typedef struct { double direction; int ticks; } Actor;

/* Get the process and clear its old commands. C processes do this themselves. */
static int
begin_step(MvContext *ctx, MvProcessId id, MvProcessRef *self)
{
    return mv_process_ref_create(ctx, id, self) == MV_OK && mv_process_draw_clear(ctx, *self) == MV_OK;
}

/* Get the world position of a corner. It turns and scales with the process. */
static MvDrawPoint
corner(MvContext *ctx, MvProcessRef self, double angle, double distance)
{
    double x = 0, y = 0, turned = 0, scale = 1, dx = 0, dy = 0;
    mv_process_position(ctx, self, &x, &y);
    mv_process_angle(ctx, self, &turned);
    mv_process_scale(ctx, self, &scale);
    mv_displacement(turned + angle, distance * scale, &dx, &dy);
    return (MvDrawPoint){(int)floor(x + dx + 0.5), (int)floor(y + dy + 0.5)};
}

static int
stay_on_screen(MvContext *ctx, MvProcessRef self)
{
    double x, y;
    return mv_process_position(ctx, self, &x, &y) == MV_OK &&
        mv_wrap(x, 0, WIDTH, &x) == MV_OK && mv_wrap(y, 0, HEIGHT, &y) == MV_OK &&
        mv_process_set_position(ctx, self, x, y) == MV_OK;
}

/* The process owns the copied actor. Parent 0 creates an independent process. */
static int
spawn(MvContext *ctx, MvProcessId parent, uint64_t type, MvProcessStep step,
      double x, double y, double angle, double scale, double radius)
{
    Actor *actor = malloc(sizeof *actor);
    if (!actor) return 0;
    *actor = (Actor){.direction = angle};
    MvProcessId id;
    if (mv_process_spawn(ctx, parent, 0, step, free, actor, &id) != MV_OK) {
        free(actor);
        return 0;
    }
    MvProcessRef self;
    MvCollisionShape circle = {.kind = MV_COLLISION_CIRCLE, .radius = radius};
    return mv_process_ref_create(ctx, id, &self) == MV_OK &&
        mv_process_set_type(ctx, id, type) == MV_OK &&
        mv_process_set_position(ctx, self, x, y) == MV_OK &&
        mv_process_set_angle(ctx, self, angle) == MV_OK &&
        mv_process_set_scale(ctx, self, scale) == MV_OK &&
        mv_process_collider_bind(ctx, self, &circle) == MV_OK;
}

static MvStepResult
rock_step(MvContext *ctx, MvProcessId id, void *user)
{
    Actor *rock = user;
    MvProcessRef self;
    if (!begin_step(ctx, id, &self) ||
        mv_process_advance(ctx, self, 1.5, &rock->direction) != MV_OK ||
        !stay_on_screen(ctx, self) || mv_process_turn(ctx, self, 1) != MV_OK)
        return MV_STEP_ERROR;

    MvDrawPoint points[ROCK_CORNERS];
    for (int i = 0; i < ROCK_CORNERS; ++i)
        points[i] = corner(ctx, self, (i + 1) * 45, ROCK_SHAPE[i] * ROCK_RADIUS);
    return mv_process_draw_polygon(ctx, self, points, ROCK_CORNERS, 0, 2, WHITE) == MV_OK
        ? MV_STEP_YIELD : MV_STEP_ERROR;
}

static int
break_rock(MvContext *ctx, MvProcessRef rock)
{
    double x, y, angle, scale;
    if (mv_process_position(ctx, rock, &x, &y) != MV_OK ||
        mv_process_angle(ctx, rock, &angle) != MV_OK ||
        mv_process_scale(ctx, rock, &scale) != MV_OK)
        return 0;
    /* The halves must outlive the shot, so they have no parent. */
    for (int side = -40; scale == 1 && side <= 40; side += 80) {
        if (!spawn(ctx, 0, ROCK, rock_step, x, y, angle + side, 0.5, ROCK_RADIUS)) return 0;
    }
    int killed;
    ++score;
    return mv_process_kill(ctx, rock, &killed) == MV_OK;
}

static MvStepResult
shot_step(MvContext *ctx, MvProcessId id, void *user)
{
    Actor *shot = user;
    if (shot->ticks++ == 60) return MV_STEP_DONE;
    MvProcessRef self, rock;
    double x, y;
    if (!begin_step(ctx, id, &self) ||
        mv_process_advance(ctx, self, 8, NULL) != MV_OK || !stay_on_screen(ctx, self) ||
        mv_process_position(ctx, self, &x, &y) != MV_OK ||
        mv_process_collider_first(ctx, self, ROCK, &rock) != MV_OK)
        return MV_STEP_ERROR;
    if (rock.id) return break_rock(ctx, rock) ? MV_STEP_DONE : MV_STEP_ERROR;
    return mv_process_draw_circle(ctx, self, (int)x, (int)y, 3, 1, ORANGE) == MV_OK
        ? MV_STEP_YIELD : MV_STEP_ERROR;
}

static MvStepResult
ship_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)user;
    MvProcessRef self, rock;
    if (!begin_step(ctx, id, &self) ||
        mv_process_collider_first(ctx, self, ROCK, &rock) != MV_OK)
        return MV_STEP_ERROR;
    if (rock.id) return MV_STEP_DONE;

    int ok = 1;
    if (mv_key_down(MV_KEY_LEFT)) ok = ok && mv_process_turn(ctx, self, -4) == MV_OK;
    if (mv_key_down(MV_KEY_RIGHT)) ok = ok && mv_process_turn(ctx, self, 4) == MV_OK;
    if (mv_key_down(MV_KEY_UP)) {
        ok = ok && mv_process_advance(ctx, self, 3, NULL) == MV_OK && stay_on_screen(ctx, self);
        MvDrawPoint flame[] = {
            corner(ctx, self, 150, 14), corner(ctx, self, 180, 28), corner(ctx, self, 210, 14),
        };
        ok = ok && mv_process_draw_polyline(ctx, self, flame, 3, 0, 3, ORANGE) == MV_OK;
    }
    if (mv_key_pressed(MV_KEY_SPACE)) {
        double x, y, angle;
        ok = ok && mv_process_position(ctx, self, &x, &y) == MV_OK &&
            mv_process_angle(ctx, self, &angle) == MV_OK &&
            spawn(ctx, id, 0, shot_step, x, y, angle, 1, 3);
    }

    /* The corner at the back is inside the outline, so the polygon is concave. */
    MvDrawPoint hull[] = {
        corner(ctx, self, 0, 18), corner(ctx, self, 140, 18),
        corner(ctx, self, 180, 8), corner(ctx, self, 220, 18),
    };
    ok = ok && mv_process_draw_polygon(ctx, self, hull, 4, 1, 1, CYAN) == MV_OK;
    return ok ? MV_STEP_YIELD : MV_STEP_ERROR;
}

static MvStepResult
game_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)user;
    MvProcessRef self;
    size_t rocks, ships;
    char text[32];
    snprintf(text, sizeof text, "Score: %d", score);
    if (!begin_step(ctx, id, &self) ||
        mv_process_draw_text(ctx, self, text, 20, 20, 20, WHITE) != MV_OK ||
        mv_process_find(ctx, ROCK, NULL, 0, &rocks) != MV_OK ||
        mv_process_find(ctx, SHIP, NULL, 0, &ships) != MV_OK)
        return MV_STEP_ERROR;
    const char *message = !rocks ? "You win!" : !ships ? "Game over" : NULL;
    if (message && mv_process_draw_text_aligned(ctx, self, message, WIDTH / 2, 220, 40,
                                                MV_TEXT_ALIGN_CENTER, WHITE) != MV_OK)
        return MV_STEP_ERROR;
    return MV_STEP_YIELD;
}

int
main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    if (!ctx) return 1;
    if (!mv_window_open(WIDTH, HEIGHT, "Vector asteroids")) {
        mv_context_destroy(ctx);
        return 1;
    }

    MvProcessId id;
    int ok = mv_process_spawn(ctx, 0, 0, game_step, NULL, NULL, &id) == MV_OK &&
        spawn(ctx, 0, SHIP, ship_step, WIDTH / 2.0, HEIGHT / 2.0, -90, 1, 12);
    for (int i = 0; ok && i < 4; ++i)
        ok = spawn(ctx, 0, ROCK, rock_step, 80 + i * 160, i % 2 ? 400 : 80, 35 + i * 90, 1, ROCK_RADIUS);

    double previous = mv_platform_time();
    int quit = 0;
    while (ok && !quit && !mv_window_should_close()) {
        double now = mv_platform_time();
        unsigned steps;
        ok = mv_context_advance(ctx, now - previous, &steps) == MV_OK;
        previous = now;
        for (unsigned i = 0; ok && !quit && i < steps; ++i) {
            mv_input_tick();
            quit = mv_window_escape_down() || mv_key_pressed(MV_KEY_ESCAPE);
            if (!quit) ok = mv_process_tick(ctx) == MV_OK;
        }
        mv_window_begin(BLACK);
        ok = mv_window_draw_process_graphics(ctx) && ok;
        mv_window_end();
    }

    mv_context_destroy(ctx);
    mv_window_close();
    return ok ? 0 : 1;
}
