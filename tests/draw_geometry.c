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
#include <float.h>
#include <limits.h>
#include <math.h>
#include "draw_geometry.h"

#define COUNT(array) (sizeof(array) / sizeof(*(array)))
static const MvColor color = {1, 2, 3, 4};
static const double pi = 3.14159265358979323846;

/* The largest product in turn(), to allow for its rounding error. */
static double
turn_scale(const double *t)
{
    return fabs((t[2] - t[0]) * (t[5] - t[1])) +
           fabs((t[3] - t[1]) * (t[4] - t[0]));
}

/* Twice the signed area. Negative is counter-clockwise on the screen. */
static double
turn(const double *t)
{
    return (t[2] - t[0]) * (t[5] - t[1]) - (t[3] - t[1]) * (t[4] - t[0]);
}

static const MvDrawMesh *
mesh_of(const MvStoredDraw *command, int stroke)
{
    assert(command->kind == MV_STORED_MESH && command->data && command->destroy);
    assert(command->color.r == 1 && command->color.a == 4);
    const MvDrawMesh *mesh = command->data;
    assert(mesh->stroke == stroke && mesh->count <= MV_DRAW_MAX_TRIANGLES);
    for (size_t i = 0; i < mesh->count; ++i) {
        for (int k = 0; k < 6; ++k) assert(isfinite(mesh->points[6 * i + k]));
        assert(turn(mesh->points + 6 * i) <= 1e-12 * turn_scale(mesh->points + 6 * i));
    }
    return mesh;
}

static double
area(const MvDrawMesh *mesh)
{
    double total = 0;
    for (size_t i = 0; i < mesh->count; ++i) total -= turn(mesh->points + 6 * i) / 2;
    return total;
}

/* Count the triangles that contain a point. Points on an edge count too. */
static int
layers(const MvDrawMesh *mesh, double x, double y)
{
    int total = 0;
    for (size_t i = 0; i < mesh->count; ++i) {
        const double *t = mesh->points + 6 * i;
        int inside = 1;
        for (int k = 0; k < 3; ++k) {
            int n = (k + 1) % 3;
            double first = (t[2 * n] - t[2 * k]) * (y - t[2 * k + 1]);
            double second = (t[2 * n + 1] - t[2 * k + 1]) * (x - t[2 * k]);
            inside &= first - second <= 16 * DBL_EPSILON * (fabs(first) + fabs(second) + 1);
        }
        total += inside;
    }
    return total;
}

typedef struct { double left, top, right, bottom; } Box;

static Box
bounds(const MvDrawMesh *mesh)
{
    Box box = {INFINITY, INFINITY, -INFINITY, -INFINITY};
    for (size_t i = 0; i < mesh->count * 6; i += 2) {
        box.left = fmin(box.left, mesh->points[i]);
        box.right = fmax(box.right, mesh->points[i]);
        box.top = fmin(box.top, mesh->points[i + 1]);
        box.bottom = fmax(box.bottom, mesh->points[i + 1]);
    }
    return box;
}

static void
assert_box(Box box, double left, double top, double right, double bottom, double tolerance)
{
    assert(fabs(box.left - left) <= tolerance && fabs(box.top - top) <= tolerance);
    assert(fabs(box.right - right) <= tolerance && fabs(box.bottom - bottom) <= tolerance);
}

static void
release(MvStoredDraw *command)
{
    if (command->destroy) command->destroy(command->data);
    *command = (MvStoredDraw){0};
}

static void
styles(void)
{
    MvStoredDraw c = {.size = 77};
    const double invalid[] = {0, -1, NAN, INFINITY, FLT_MIN / 2.0, FLT_MAX};
    const MvDrawPoint points[] = {{0, 0}, {9, 0}, {9, 9}};
    for (size_t i = 0; i < COUNT(invalid); ++i) for (int filled = 0; filled < 2; ++filled) {
        double t = invalid[i];
        assert(malvado_prepare_rect(&c, 0, 0, 5, 5, 0, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_circle(&c, 0, 0, 5, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_triangle(&c, 0, 0, 5, 0, 5, 5, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_ellipse(&c, 0, 0, 5, 5, 0, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_polygon(&c, points, 3, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_sector(&c, 0, 0, 5, 0, 90, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_polyline(&c, points, 3, filled, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_arc(&c, 0, 0, 5, 0, 0, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_bezier(&c, points, 3, t, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_line(&c, 0, 0, 1, 1, t, color) == MV_INVALID_ARGUMENT);
    }
    for (int flag = -1; flag < 3; flag += 3) {
        assert(malvado_prepare_rect(&c, 0, 0, 5, 5, 0, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_circle(&c, 0, 0, 5, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_triangle(&c, 0, 0, 5, 0, 5, 5, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_ellipse(&c, 0, 0, 5, 5, 0, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_polygon(&c, points, 3, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_sector(&c, 0, 0, 5, 0, 90, flag, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_polyline(&c, points, 3, flag, 1, color) == MV_INVALID_ARGUMENT);
    }
    assert(c.size == 77);
    /* The largest valid thickness still gives finite triangles. */
    assert(malvado_prepare_polyline(&c, points, 3, 1, FLT_MAX / 16, color) == MV_OK);
    (void)mesh_of(&c, 1);
    release(&c);
}

/* Old inputs keep the old command kinds, and so the old pixels. */
static void
points_and_rects(void)
{
    MvStoredDraw c;
    assert(malvado_prepare_point(&c, INT_MIN, INT_MAX - 1, color) == MV_OK);
    assert(c.kind == MV_STORED_BOX && c.x == INT_MIN && c.y == INT_MAX - 1);
    assert(c.width == 1 && c.height == 1 && c.filled == 1 && !c.data);
    assert(malvado_prepare_point(&c, INT_MAX, 0, color) == MV_INVALID_ARGUMENT);

    for (int filled = 0; filled < 2; ++filled) {
        assert(malvado_prepare_rect(&c, 1, 2, 30, 20, 0, filled, 1, color) == MV_OK);
        assert(c.kind == MV_STORED_BOX && c.width == 30 && c.height == 20 && c.filled == filled);
        assert(malvado_prepare_rect(&c, 1, 2, 1, 20, 99, filled, 1, color) == MV_OK);
        assert(c.kind == MV_STORED_BOX);
    }
    assert(malvado_prepare_rect(&c, 1, 2, 30, 20, 0, 1, 7, color) == MV_OK && c.kind == MV_STORED_BOX);
    assert(malvado_prepare_rect(&c, 0, 0, 0, 1, 0, 1, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_rect(&c, INT_MAX, 0, 1, 1, 0, 1, 1, color) == MV_INVALID_ARGUMENT);
    const double radii[] = {-1, NAN, INFINITY};
    for (size_t i = 0; i < COUNT(radii); ++i)
        assert(malvado_prepare_rect(&c, 0, 0, 5, 5, radii[i], 1, 1, color) == MV_INVALID_ARGUMENT);

    /* Thickness 5 grows 2 pixels outside and 2 pixels inside the 1-pixel border. */
    assert(malvado_prepare_rect(&c, 10, 20, 30, 40, 0, 0, 5, color) == MV_OK);
    const MvDrawMesh *mesh = mesh_of(&c, 0);
    assert_box(bounds(mesh), 8, 18, 42, 62, 0);
    assert(area(mesh) == 34 * 44 - 24 * 34);
    assert(layers(mesh, 8.4, 18.3) == 1 && layers(mesh, 12.9, 40.2) == 1);
    assert(!layers(mesh, 13.1, 40.2) && !layers(mesh, 36.9, 40.2) && layers(mesh, 37.1, 40.2) == 1);
    release(&c);
    /* Without a hole, the outline is one filled rectangle. */
    assert(malvado_prepare_rect(&c, 10, 20, 4, 40, 0, 0, 3, color) == MV_OK);
    mesh = mesh_of(&c, 0);
    assert(mesh->count == 2 && area(mesh) == 6 * 42);
    release(&c);

    /* A large corner radius becomes half the smaller side. */
    const double rounded[] = {10, 50};
    for (size_t i = 0; i < COUNT(rounded); ++i) {
        assert(malvado_prepare_rect(&c, 0, 0, 40, 20, rounded[i], 1, 1, color) == MV_OK);
        mesh = mesh_of(&c, 0);
        assert_box(bounds(mesh), 0, 0, 40, 20, 1e-5);
        double expected = 20 * 20 + pi * 100;
        /* The curve error is at most 0.25 pixels along the round border. */
        assert(area(mesh) < expected && area(mesh) > expected - 0.25 * 20 * pi);
        assert(!layers(mesh, 1, 1) && !layers(mesh, 39, 19) && layers(mesh, 20.1, 0.2));
        release(&c);
    }
    assert(malvado_prepare_rect(&c, 0, 0, 40, 20, 6, 0, 3, color) == MV_OK);
    mesh = mesh_of(&c, 1);
    assert_box(bounds(mesh), -1, -1, 41, 21, 1e-5);
    assert(!layers(mesh, 0, 0) && !layers(mesh, 20, 10) && layers(mesh, 20.1, -0.9));
    release(&c);
    /* Four corners with the most segments still fit in one stroke. */
    assert(malvado_prepare_rect(&c, 0, 0, 1000000, 1000000, 500000, 0, 3, color) == MV_OK);
    (void)mesh_of(&c, 1);
    release(&c);
}

static void
circles_and_ellipses(void)
{
    MvStoredDraw c;
    for (int filled = 0; filled < 2; ++filled) {
        assert(malvado_prepare_circle(&c, 5, 6, 7, filled, 1, color) == MV_OK);
        assert(c.kind == MV_STORED_CIRCLE && c.radius == 7 && c.filled == filled);
        assert(malvado_prepare_circle(&c, 0, 0, 0, filled, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_circle(&c, INT_MAX, 0, 1, filled, 1, color) == MV_INVALID_ARGUMENT);
    }
    assert(malvado_prepare_circle(&c, 5, 6, 7, 1, 3, color) == MV_OK && c.kind == MV_STORED_CIRCLE);
    assert(malvado_prepare_circle(&c, 50, 60, 20, 0, 6, color) == MV_OK);
    const MvDrawMesh *mesh = mesh_of(&c, 1);
    assert_box(bounds(mesh), 27, 37, 73, 83, 0.25);
    for (int angle = 0; angle < 360; ++angle) {
        double x = cos(angle * pi / 180), y = sin(angle * pi / 180);
        assert(layers(mesh, 50 + 22.7 * x, 60 + 22.7 * y) && !layers(mesh, 50 + 23.1 * x, 60 + 23.1 * y));
        assert(layers(mesh, 50 + 17.1 * x, 60 + 17.1 * y) && !layers(mesh, 50 + 16.7 * x, 60 + 16.7 * y));
    }
    release(&c);

    assert(malvado_prepare_ellipse(&c, 100, 50, 40, 10, 0, 1, 1, color) == MV_OK);
    mesh = mesh_of(&c, 0);
    assert_box(bounds(mesh), 60, 40, 140, 60, 1e-5);
    assert(area(mesh) < pi * 400 && area(mesh) > pi * 400 * 0.97);
    release(&c);
    /* Positive angles are clockwise, so 30 degrees lowers the right end. */
    assert(malvado_prepare_ellipse(&c, 0, 0, 40, 10, 30 + 720, 1, 1, color) == MV_OK);
    mesh = mesh_of(&c, 0);
    assert(layers(mesh, 36 * cos(pi / 6), 36 * sin(pi / 6)) &&
           !layers(mesh, 36 * cos(pi / 6), -36 * sin(pi / 6)));
    release(&c);
    /* A thick outline keeps the round ends of a thin ellipse. */
    assert(malvado_prepare_ellipse(&c, 0, 0, 80, 4, 0, 0, 12, color) == MV_OK);
    assert_box(bounds(mesh_of(&c, 1)), -86, -10, 86, 10, 0.3);
    release(&c);
    assert(malvado_prepare_ellipse(&c, 0, 0, 0, 4, 0, 1, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_ellipse(&c, 0, 0, 4, -1, 0, 1, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_ellipse(&c, 0, INT_MAX, 4, 4, 0, 1, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_ellipse(&c, 0, 0, 4, 4, NAN, 1, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_ellipse(&c, 0, 0, 4, 4, INFINITY, 1, 1, color) == MV_INVALID_ARGUMENT);
}

static void
triangles(void)
{
    MvStoredDraw c;
    for (int winding = 0; winding < 2; ++winding) {
        assert(malvado_prepare_triangle(&c, 0, 0, winding ? 10 : 0, winding ? 0 : 10,
            winding ? 0 : 10, winding ? 10 : 0, 1, 1, color) == MV_OK);
        const MvDrawMesh *mesh = mesh_of(&c, 0);
        assert(mesh->count == 1 && area(mesh) == 50 && layers(mesh, 2, 2) && !layers(mesh, 8, 8));
        release(&c);
    }
    for (int filled = 0; filled < 2; ++filled) {
        assert(malvado_prepare_triangle(&c, 0, 0, 5, 5, 10, 10, filled, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_triangle(&c, 0, 0, 5, 5, 0, 0, filled, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_triangle(&c, 3, 3, 3, 3, 3, 3, filled, 1, color) == MV_INVALID_ARGUMENT);
    }
    assert(malvado_prepare_triangle(&c, 0, 0, 10, 0, 0, 10, 0, 2, color) == MV_OK);
    const MvDrawMesh *mesh = mesh_of(&c, 1);
    assert(layers(mesh, 5, 0.5) && layers(mesh, 0.5, 5) && !layers(mesh, 3.5, 3.5));
    release(&c);
}

/* Compare triangles with the exact area, and check that none overlap. */
static void
fills(const MvDrawPoint *points, size_t count)
{
    double expected = 0;
    for (size_t i = 0; i < count; ++i) {
        MvDrawPoint a = points[i], b = points[(i + 1) % count];
        expected += ((double)a.x * b.y - (double)b.x * a.y) / 2;
    }
    MvDrawPoint copy[MV_DRAW_MAX_POINTS];
    for (int reverse = 0; reverse < 2; ++reverse) {
        for (size_t i = 0; i < count; ++i) copy[i] = points[reverse ? count - 1 - i : i];
        MvStoredDraw c;
        assert(malvado_prepare_polygon(&c, copy, count, 1, 1, color) == MV_OK);
        const MvDrawMesh *mesh = mesh_of(&c, 0);
        assert(mesh->count == count - 2);
        assert(fabs(area(mesh) - fabs(expected)) <= 1e-6 * fabs(expected));
        Box box = bounds(mesh);
        for (double x = box.left + 0.137; x < box.right && x < box.left + 200; x += 1.731)
            for (double y = box.top + 0.219; y < box.bottom && y < box.top + 200; y += 1.917)
                assert(layers(mesh, x, y) <= 1);
        release(&c);
        assert(malvado_prepare_polygon(&c, copy, count, 0, 3, color) == MV_OK);
        (void)mesh_of(&c, 1);
        release(&c);
    }
}

static void
rejects(const MvDrawPoint *points, size_t count)
{
    MvStoredDraw c = {.size = 77};
    for (int filled = 0; filled < 2; ++filled)
        assert(malvado_prepare_polygon(&c, points, count, filled, 1, color) == MV_INVALID_ARGUMENT);
    assert(c.size == 77);
}

static void
polygons(void)
{
    const MvDrawPoint convex[] = {{100, 50}, {150, 100}, {130, 150}, {70, 150}, {50, 100}};
    const MvDrawPoint concave[] = {{0, 0}, {40, 0}, {40, 40}, {20, 10}, {0, 40}};
    const MvDrawPoint flat_points[] = {{0, 0}, {10, 0}, {20, 0}, {20, 20}, {10, 20}, {0, 20}, {0, 10}};
    const MvDrawPoint split_side[] = {{0, 0}, {10, 0}, {20, 0}, {0, 20}};
    const MvDrawPoint comb[] = {{0, 0}, {70, 0}, {70, 50}, {60, 50}, {60, 10}, {50, 10}, {50, 50},
        {40, 50}, {40, 10}, {30, 10}, {30, 50}, {20, 50}, {20, 10}, {10, 10}, {10, 50}, {0, 50}};
    const int big = (1 << 30) - 1;
    const MvDrawPoint large[] = {{INT_MIN, INT_MIN}, {INT_MIN + big, INT_MIN}, {INT_MIN + big, INT_MIN + big},
        {INT_MIN, INT_MIN + big}};
    fills(convex, COUNT(convex));
    fills(concave, COUNT(concave));
    fills(flat_points, COUNT(flat_points));
    fills(split_side, COUNT(split_side));
    fills(comb, COUNT(comb));
    fills(large, COUNT(large));

    MvDrawPoint star[MV_DRAW_MAX_POINTS + 1];
    for (int i = 0; i <= MV_DRAW_MAX_POINTS; ++i) {
        double radius = i % 2 ? 9000 : 4000, angle = i * 2 * pi / MV_DRAW_MAX_POINTS;
        star[i] = (MvDrawPoint){(int)(radius * cos(angle)), (int)(radius * sin(angle))};
    }
    fills(star, MV_DRAW_MAX_POINTS);
    star[256] = (MvDrawPoint){8000, -10};
    rejects(star, MV_DRAW_MAX_POINTS + 1);

    const MvDrawPoint bow_tie[] = {{0, 0}, {10, 10}, {10, 0}, {0, 10}};
    const MvDrawPoint repeated[] = {{0, 0}, {10, 0}, {10, 0}, {10, 10}};
    const MvDrawPoint closed[] = {{0, 0}, {10, 0}, {10, 10}, {0, 0}};
    const MvDrawPoint spike[] = {{0, 0}, {10, 0}, {10, 10}, {10, 20}, {10, 5}, {0, 5}};
    const MvDrawPoint touch[] = {{0, 0}, {20, 0}, {20, 20}, {10, 0}, {0, 20}};
    const MvDrawPoint shared_corner[] = {{0, 0}, {10, 10}, {20, 0}, {20, 20}, {10, 10}, {0, 20}};
    const MvDrawPoint line[] = {{0, 0}, {5, 0}, {10, 0}, {15, 0}};
    const MvDrawPoint overlap[] = {{0, 0}, {30, 0}, {30, 10}, {20, 0}, {10, 0}, {0, 10}};
    const MvDrawPoint wide[] = {{0, 0}, {1 << 30, 0}, {0, 10}};
    rejects(bow_tie, COUNT(bow_tie));
    rejects(repeated, COUNT(repeated));
    rejects(closed, COUNT(closed));
    rejects(spike, COUNT(spike));
    rejects(touch, COUNT(touch));
    rejects(shared_corner, COUNT(shared_corner));
    rejects(line, COUNT(line));
    rejects(overlap, COUNT(overlap));
    rejects(wide, COUNT(wide));
    rejects(convex, 2);
    rejects(convex, 0);
    rejects(NULL, 3);
}

static void
polylines(void)
{
    MvStoredDraw c;
    const MvDrawPoint path[] = {{0, 0}, {20, 0}, {20, 20}};
    assert(malvado_prepare_polyline(&c, path, 3, 0, 4, color) == MV_OK);
    const MvDrawMesh *mesh = mesh_of(&c, 1);
    /* Flat ends, a beveled corner, and two layers inside the corner. */
    assert(mesh->count == 9);
    assert(!layers(mesh, 0.4, 0.5) && layers(mesh, 0.6, 0.4) == 1 && !layers(mesh, 20, 20.6));
    assert(layers(mesh, 21.2, -0.2) == 1 && !layers(mesh, 22.4, -1.4) && layers(mesh, 19.1, 1.8) == 2);
    release(&c);
    assert(malvado_prepare_polyline(&c, path, 3, 1, 4, color) == MV_OK);
    mesh = mesh_of(&c, 1);
    assert(mesh->count == 15 && layers(mesh, 10.6, 10.4));
    release(&c);

    /* Repeated neighbors do not change the stroke. */
    const MvDrawPoint repeated[] = {{0, 0}, {0, 0}, {20, 0}, {20, 0}, {20, 20}, {20, 20}, {0, 0}};
    assert(malvado_prepare_polyline(&c, repeated, 6, 0, 4, color) == MV_OK);
    assert(mesh_of(&c, 1)->count == 9);
    release(&c);
    assert(malvado_prepare_polyline(&c, repeated, 7, 1, 4, color) == MV_OK);
    assert(mesh_of(&c, 1)->count == 15);
    release(&c);
    const MvDrawPoint equal[] = {{3, 4}, {3, 4}, {3, 4}}, two[] = {{3, 4}, {9, 4}, {3, 4}};
    assert(malvado_prepare_polyline(&c, equal, 3, 0, 4, color) == MV_OK);
    assert(c.kind == MV_STORED_LINE && c.x == 3 && c.y2 == 4 && c.thickness == 4);
    assert(malvado_prepare_polyline(&c, equal, 3, 1, 4, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_polyline(&c, two, 3, 1, 4, color) == MV_INVALID_ARGUMENT);
    /* A full fold has no join. */
    assert(malvado_prepare_polyline(&c, two, 3, 0, 4, color) == MV_OK);
    mesh = mesh_of(&c, 1);
    assert(mesh->count == 8);
    assert_box(bounds(mesh), 3.5, 2.5, 9.5, 6.5, 0);
    release(&c);

    MvDrawPoint many[MV_DRAW_MAX_POINTS + 1];
    for (int i = 0; i <= MV_DRAW_MAX_POINTS; ++i) many[i] = (MvDrawPoint){i * 73 % 200, i * i % 199};
    assert(malvado_prepare_polyline(&c, many, MV_DRAW_MAX_POINTS, 1, 5, color) == MV_OK);
    assert(mesh_of(&c, 1)->count <= MV_DRAW_MAX_TRIANGLES);
    release(&c);
    assert(malvado_prepare_polyline(&c, many, MV_DRAW_MAX_POINTS + 1, 0, 5, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_polyline(&c, many, 1, 0, 5, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_polyline(&c, NULL, 2, 0, 5, color) == MV_INVALID_ARGUMENT);
    const MvDrawPoint far_away[] = {{INT_MIN, INT_MIN}, {INT_MAX, INT_MAX}, {INT_MIN, INT_MAX}};
    assert(malvado_prepare_polyline(&c, far_away, 3, 1, 1, color) == MV_OK);
    (void)mesh_of(&c, 1);
    release(&c);
}

/* Return if the arc or sector covers a point at an angle and distance. */
static int
covers(const MvStoredDraw *command, double angle, double distance)
{
    return layers(command->data, 100 + distance * cos(angle * pi / 180), 100 + distance * sin(angle * pi / 180)) > 0;
}

static void
arcs_and_sectors(void)
{
    MvStoredDraw c;
    /* Start, sweep, one angle inside, and two angles outside. */
    const double cases[][5] = {{0, 90, 45, 100, 350}, {0, -90, 315, 10, 260}, {350, 120, 355, 340, 120},
        {-10, 120, 100, 340, 120}, {710, 120, 0, 340, 120}, {90, -180, 0, 100, 260}, {10, 350, 180, 5, 5}};
    for (size_t i = 0; i < COUNT(cases); ++i) {
        const double *v = cases[i];
        assert(malvado_prepare_arc(&c, 100, 100, 60, v[0], v[1], 4, color) == MV_OK);
        (void)mesh_of(&c, 1);
        assert(covers(&c, v[2], 60) && !covers(&c, v[2], 55) && !covers(&c, v[2], 63));
        assert(!covers(&c, v[3], 60) && !covers(&c, v[4], 60));
        release(&c);
        assert(malvado_prepare_sector(&c, 100, 100, 60, v[0], v[1], 1, 1, color) == MV_OK);
        double expected = pi * 3600 * fabs(v[1]) / 360, actual = area(mesh_of(&c, 0));
        assert(actual < expected && actual > expected * 0.98);
        assert(covers(&c, v[2], 30) && !covers(&c, v[3], 30) && !covers(&c, v[4], 30));
        release(&c);
        assert(malvado_prepare_sector(&c, 100, 100, 60, v[0], v[1], 0, 4, color) == MV_OK);
        (void)mesh_of(&c, 1);
        assert(covers(&c, v[2], 60) && covers(&c, v[0], 30) && covers(&c, v[0] + v[1], 30));
        assert(!covers(&c, v[2], 30) || i == 6);
        release(&c);
    }
    for (int side = -360; side <= 360; side += 720) {
        assert(malvado_prepare_arc(&c, 100, 100, 60, 25, side, 4, color) == MV_OK);
        size_t count = mesh_of(&c, 1)->count;
        for (int angle = 0; angle < 360; ++angle) assert(covers(&c, angle, 61.7) && !covers(&c, angle, 62.1));
        release(&c);
        assert(malvado_prepare_sector(&c, 100, 100, 60, 25, side, 0, 4, color) == MV_OK);
        assert(mesh_of(&c, 1)->count == count && !covers(&c, 25, 30) && !covers(&c, 0, 0));
        release(&c);
        assert(malvado_prepare_sector(&c, 100, 100, 60, 25, side, 1, 4, color) == MV_OK);
        assert(area(mesh_of(&c, 0)) > pi * 3600 * 0.98);
        release(&c);
    }
    assert(malvado_prepare_arc(&c, 0, 0, 5, 45, 0, 1, color) == MV_OK);
    assert(c.kind == MV_STORED_MESH && !c.data && !c.destroy);
    for (int filled = 0; filled < 2; ++filled) {
        assert(malvado_prepare_sector(&c, 0, 0, 5, 45, 0, filled, 1, color) == MV_OK && !c.data);
        assert(malvado_prepare_sector(&c, 0, 0, 0, 45, 0, filled, 1, color) == MV_INVALID_ARGUMENT);
    }
    const double sweeps[] = {360.001, -361, NAN, INFINITY}, starts[] = {NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < COUNT(sweeps); ++i) {
        assert(malvado_prepare_arc(&c, 0, 0, 5, 0, sweeps[i], 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_sector(&c, 0, 0, 5, 0, sweeps[i], 1, 1, color) == MV_INVALID_ARGUMENT);
    }
    for (size_t i = 0; i < COUNT(starts); ++i) {
        assert(malvado_prepare_arc(&c, 0, 0, 5, starts[i], 0, 1, color) == MV_INVALID_ARGUMENT);
        assert(malvado_prepare_sector(&c, 0, 0, 5, starts[i], 9, 1, 1, color) == MV_INVALID_ARGUMENT);
    }
    /* Extreme sizes, tiny sweeps and large start angles stay bounded. */
    const double extremes[][3] = {{INT_MAX, 360, 1}, {INT_MAX, 359.999, 9}, {1, 1e-300, 1}, {1, 5e-324, 1},
        {1, 359.9, 1e6}, {1, -360, FLT_MAX / 16}, {40000, 359.999, 1}};
    for (size_t i = 0; i < COUNT(extremes); ++i) for (int filled = 0; filled < 2; ++filled) {
        const double *v = extremes[i];
        assert(malvado_prepare_arc(&c, 0, 0, (int)v[0], 1e300, v[1], v[2], color) == MV_OK);
        (void)mesh_of(&c, 1);
        release(&c);
        assert(malvado_prepare_sector(&c, 0, 0, (int)v[0], 1e300, v[1], filled, v[2], color) == MV_OK);
        (void)mesh_of(&c, !filled);
        release(&c);
    }
}

/* A filled curve must cover all points that are 0.26 pixels inside its edge. */
static void
check_curve(const MvDrawMesh *mesh, double x, double y, double radius, double start, double sweep)
{
    for (int i = 1; i < 500; ++i) {
        double angle = (start + sweep * i / 500) * acos(-1) / 180;
        assert(layers(mesh, x + (radius - 0.26) * cos(angle), y + (radius - 0.26) * sin(angle)));
    }
}

static void
curve_tolerance(void)
{
    MvStoredDraw c;
    const int radii[] = {30, 2000, 3200};
    const double sweeps[] = {0.5, 2.8, 10, 90, 359};
    for (size_t r = 0; r < COUNT(radii); ++r) {
        for (size_t i = 0; i < COUNT(sweeps); ++i) for (int side = -1; side < 2; side += 2) {
            assert(malvado_prepare_sector(&c, 0, 0, radii[r], 20, side * sweeps[i], 1, 1, color) == MV_OK);
            check_curve(mesh_of(&c, 0), 0, 0, radii[r], 20, side * sweeps[i]);
            release(&c);
        }
        assert(malvado_prepare_rect(&c, 0, 0, 7000, 7000, radii[r], 1, 1, color) == MV_OK);
        check_curve(mesh_of(&c, 0), 7000 - radii[r], 7000 - radii[r], radii[r], 0, 90);
        release(&c);
    }
    /* The largest outlines stay inside the triangle limit. */
    assert(malvado_prepare_rect(&c, 0, 0, INT_MAX, INT_MAX, 1e9, 0, 3, color) == MV_OK);
    (void)mesh_of(&c, 1);
    release(&c);
    for (int side = -1; side < 2; side += 2) {
        assert(malvado_prepare_sector(&c, 0, 0, INT_MAX, 0, side * 359.0, 0, 3, color) == MV_OK);
        (void)mesh_of(&c, 1);
        release(&c);
        assert(malvado_prepare_arc(&c, 0, 0, INT_MAX, 0, side * 359.0, 3, color) == MV_OK);
        (void)mesh_of(&c, 1);
        release(&c);
    }
}

static void
beziers(void)
{
    MvStoredDraw c;
    const MvDrawPoint cubic[] = {{50, 100}, {100, 10}, {200, 190}, {250, 100}};
    const MvDrawPoint quadratic[] = {{0, 0}, {50, 100}, {100, 0}};
    assert(malvado_prepare_bezier(&c, cubic, 4, 3, color) == MV_OK);
    const MvDrawMesh *mesh = mesh_of(&c, 1);
    for (int i = 1; i < 200; ++i) {
        double t = i / 200.0, u = 1 - t;
        double x = u * u * u * 50 + 3 * u * u * t * 100 + 3 * u * t * t * 200 + t * t * t * 250;
        double y = u * u * u * 100 + 3 * u * u * t * 10 + 3 * u * t * t * 190 + t * t * t * 100;
        assert(layers(mesh, x + 0.5, y + 0.5));
    }
    assert(!layers(mesh, 100.5, 10.5) && !layers(mesh, 200.5, 190.5));
    release(&c);
    assert(malvado_prepare_bezier(&c, quadratic, 3, 2, color) == MV_OK);
    mesh = mesh_of(&c, 1);
    assert(layers(mesh, 50.5, 50.5) && layers(mesh, 0.7, 1) && layers(mesh, 100.3, 1) && !layers(mesh, 50.5, 90));
    release(&c);
    const MvDrawPoint equal[] = {{5, 5}, {5, 5}, {5, 5}, {5, 5}}, back[] = {{0, 0}, {9, 0}, {0, 0}};
    assert(malvado_prepare_bezier(&c, equal, 4, 2, color) == MV_OK && c.kind == MV_STORED_LINE);
    assert(malvado_prepare_bezier(&c, back, 3, 2, color) == MV_OK);
    (void)mesh_of(&c, 1);
    release(&c);
    const MvDrawPoint extreme[] = {{INT_MIN, INT_MAX}, {INT_MAX, INT_MIN}, {INT_MIN, INT_MIN}, {INT_MAX, INT_MAX}};
    assert(malvado_prepare_bezier(&c, extreme, 4, 2, color) == MV_OK);
    assert(mesh_of(&c, 1)->count <= 128 * 5);
    release(&c);
    /* The limit of 128 segments makes this large curve less exact: about 3.05 pixels. */
    const MvDrawPoint large[] = {{0, 0}, {50000, 100000}, {100000, 0}};
    const double middle = 63.5 / 128, x = 100000 * middle + 0.5, y = 200000 * middle * (1 - middle) + 0.5;
    assert(malvado_prepare_bezier(&c, large, 3, 5, color) == MV_OK);
    assert(mesh_of(&c, 1)->count <= 128 * 5 && !layers(c.data, x, y));
    release(&c);
    assert(malvado_prepare_bezier(&c, large, 3, 7, color) == MV_OK);
    assert(layers(mesh_of(&c, 1), x, y));
    release(&c);
    for (size_t count = 0; count < 7; ++count)
        if (count != 3 && count != 4)
            assert(malvado_prepare_bezier(&c, cubic, count, 1, color) == MV_INVALID_ARGUMENT);
    assert(malvado_prepare_bezier(&c, NULL, 3, 1, color) == MV_INVALID_ARGUMENT);
}

int
main(void)
{
    styles();
    points_and_rects();
    circles_and_ellipses();
    triangles();
    polygons();
    polylines();
    arcs_and_sectors();
    curve_tolerance();
    beziers();
    return 0;
}
