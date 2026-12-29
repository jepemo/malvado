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
#ifndef MALVADO_DRAW_GEOMETRY_H
#define MALVADO_DRAW_GEOMETRY_H
#include <stddef.h>
#include "process.h"

/* Triangles are counter-clockwise on the screen, with positive Y down. */
typedef struct {
    size_t count;
    int stroke; /* Triangles can overlap. The renderer must paint a pixel once. */
    double points[]; /* x1, y1, x2, y2, x3, y3 for each triangle. */
} MvDrawMesh;

/* A stroke has 4 triangles per segment and 1 per join, for 256 segments. */
#define MV_DRAW_MAX_TRIANGLES 1280

/* Check one shape and build its command. Direct and stored drawing share these
 * functions. Success gives command->data to the caller, who releases it with
 * command->destroy if it is not NULL. A zero sweep gives a mesh with NULL data:
 * there is nothing to draw. Failure leaves the command unchanged. */
MvResult malvado_prepare_point(MvStoredDraw *command, int x, int y, MvColor color);
MvResult malvado_prepare_line(MvStoredDraw *command, int x1, int y1, int x2, int y2,
    double thickness, MvColor color);
MvResult malvado_prepare_rect(MvStoredDraw *command, int x, int y, int width, int height,
    double radius, int filled, double thickness, MvColor color);
MvResult malvado_prepare_circle(MvStoredDraw *command, int x, int y, int radius,
    int filled, double thickness, MvColor color);
MvResult malvado_prepare_triangle(MvStoredDraw *command, int x1, int y1, int x2, int y2,
    int x3, int y3, int filled, double thickness, MvColor color);
MvResult malvado_prepare_ellipse(MvStoredDraw *command, int x, int y, int radius_x,
    int radius_y, double angle, int filled, double thickness, MvColor color);
MvResult malvado_prepare_polygon(MvStoredDraw *command, const MvDrawPoint *points,
    size_t count, int filled, double thickness, MvColor color);
MvResult malvado_prepare_polyline(MvStoredDraw *command, const MvDrawPoint *points,
    size_t count, int closed, double thickness, MvColor color);
MvResult malvado_prepare_arc(MvStoredDraw *command, int x, int y, int radius,
    double start, double sweep, double thickness, MvColor color);
MvResult malvado_prepare_sector(MvStoredDraw *command, int x, int y, int radius,
    double start, double sweep, int filled, double thickness, MvColor color);
MvResult malvado_prepare_bezier(MvStoredDraw *command, const MvDrawPoint *points,
    size_t count, double thickness, MvColor color);
#endif
