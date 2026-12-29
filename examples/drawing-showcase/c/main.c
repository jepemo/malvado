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

#include "malvado/platform.h"
#include "malvado/graphic.h"

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static const MvColor BLACK = {0, 0, 0, 255};
static const MvColor WHITE = {255, 255, 255, 255};
static const MvColor GRAY = {128, 128, 128, 255};
static const MvColor RED = {255, 0, 0, 255};
static const MvColor GREEN = {0, 255, 0, 255};
static const MvColor BLUE = {0, 0, 255, 255};
static const MvColor CYAN = {0, 255, 255, 255};
static const MvColor ORANGE = {255, 165, 0, 255};
static const MvColor SEE_THROUGH_RED = {255, 0, 0, 128};
static const MvColor SEE_THROUGH_CYAN = {0, 255, 255, 128};

static const char *const LABELS[] = {
    "Points and lines", "Rounded rectangles", "Circle and ellipse", "Triangles",
    "Concave polygon", "Open and closed lines", "One command, one layer", "Two commands blend",
    "Clockwise is positive", "Sectors", "Quadratic Bezier", "Cubic Bezier",
};
static const MvDrawPoint ARROW[] = {
    {20, 200}, {80, 200}, {80, 170}, {140, 215}, {80, 260}, {80, 230}, {20, 230},
};
static const MvDrawPoint ZIGZAG[] = {{180, 200}, {200, 170}, {220, 200}, {240, 170}, {260, 200}, {280, 170}};
static const MvDrawPoint LOOP[] = {{190, 220}, {290, 220}, {240, 265}};
static const MvDrawPoint CROSSING[] = {{345, 170}, {455, 260}, {455, 170}, {345, 260}};
static const MvDrawPoint QUADRATIC[] = {{340, 400}, {400, 300}, {460, 400}};
static const MvDrawPoint CUBIC[] = {{500, 400}, {500, 310}, {620, 410}, {620, 320}};

static MvStepResult
showcase_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)user;
    MvProcessRef self;
    /* A C process clears its old commands itself. */
    if (mv_process_ref_create(ctx, id, &self) != MV_OK ||
        mv_process_draw_clear(ctx, self) != MV_OK)
        return MV_STEP_ERROR;
    /* MV_OK is 0, so one failed call makes this value nonzero. */
    int failed = 0;
    for (int i = 0; i < (int)COUNT(LABELS); ++i)
        failed |= mv_process_draw_text(ctx, self, LABELS[i], 20 + i % 4 * 160, 130 + i / 4 * 150, 10, WHITE);

    for (int i = 0; i < 10; ++i) failed |= mv_process_draw_point(ctx, self, 20 + i * 12, 20, WHITE);
    failed |= mv_process_draw_line(ctx, self, 20, 40, 140, 40, 1, WHITE);
    failed |= mv_process_draw_line(ctx, self, 20, 60, 140, 60, 4, WHITE);
    failed |= mv_process_draw_line(ctx, self, 20, 85, 140, 105, 8, CYAN);

    /* The last three values are filled, thickness and color. */
    failed |= mv_process_draw_rect(ctx, self, 180, 15, 120, 45, 12, 1, 1, BLUE);
    failed |= mv_process_draw_rect(ctx, self, 180, 75, 120, 40, 12, 0, 5, CYAN);

    failed |= mv_process_draw_circle_styled(ctx, self, 365, 65, 30, 0, 6, ORANGE);
    failed |= mv_process_draw_ellipse(ctx, self, 435, 65, 40, 16, 60, 1, 1, GREEN);

    failed |= mv_process_draw_triangle(ctx, self, 495, 110, 530, 20, 565, 110, 1, 1, RED);
    failed |= mv_process_draw_triangle(ctx, self, 575, 20, 625, 20, 600, 110, 0, 4, WHITE);

    failed |= mv_process_draw_polygon(ctx, self, ARROW, COUNT(ARROW), 1, 1, ORANGE);
    failed |= mv_process_draw_polygon(ctx, self, ARROW, COUNT(ARROW), 0, 3, WHITE);

    failed |= mv_process_draw_polyline(ctx, self, ZIGZAG, COUNT(ZIGZAG), 0, 3, CYAN);
    failed |= mv_process_draw_polyline(ctx, self, LOOP, COUNT(LOOP), 1, 6, GREEN);

    /* The line has the same see-through color where it crosses itself. */
    failed |= mv_process_draw_rect(ctx, self, 340, 205, 120, 20, 0, 1, 1, WHITE);
    failed |= mv_process_draw_polyline(ctx, self, CROSSING, COUNT(CROSSING), 0, 14, SEE_THROUGH_RED);

    /* These are two commands, so the second circle blends with the first. */
    failed |= mv_process_draw_circle(ctx, self, 535, 215, 35, 1, SEE_THROUGH_CYAN);
    failed |= mv_process_draw_circle(ctx, self, 585, 215, 35, 1, SEE_THROUGH_CYAN);

    /* Angle 0 points right. A positive sweep is clockwise. */
    failed |= mv_process_draw_arc(ctx, self, 80, 360, 40, 0, 120, 8, CYAN);
    failed |= mv_process_draw_arc(ctx, self, 80, 360, 40, 0, -120, 8, ORANGE);

    failed |= mv_process_draw_sector(ctx, self, 240, 360, 45, -90, 270, 1, 1, GREEN);
    failed |= mv_process_draw_sector(ctx, self, 240, 360, 45, 180, 90, 0, 3, WHITE);

    /* The thin gray lines show the control points. */
    failed |= mv_process_draw_polyline(ctx, self, QUADRATIC, COUNT(QUADRATIC), 0, 1, GRAY);
    failed |= mv_process_draw_bezier(ctx, self, QUADRATIC, COUNT(QUADRATIC), 6, CYAN);
    failed |= mv_process_draw_polyline(ctx, self, CUBIC, COUNT(CUBIC), 0, 1, GRAY);
    failed |= mv_process_draw_bezier(ctx, self, CUBIC, COUNT(CUBIC), 6, ORANGE);
    return failed ? MV_STEP_ERROR : MV_STEP_YIELD;
}

int
main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    if (!ctx) return 1;
    if (!mv_window_open(640, 450, "Drawing showcase")) {
        mv_context_destroy(ctx);
        return 1;
    }

    MvProcessId id;
    int ok = mv_process_spawn(ctx, 0, 0, showcase_step, NULL, NULL, &id) == MV_OK;
    while (ok && mv_process_count(ctx) && !mv_window_should_close() && !mv_window_escape_down()) {
        ok = mv_process_tick(ctx) == MV_OK;
        mv_window_begin(BLACK);
        ok = mv_window_draw_process_graphics(ctx) && ok;
        mv_window_end();
    }

    mv_context_destroy(ctx);
    mv_window_close();
    return ok ? 0 : 1;
}
