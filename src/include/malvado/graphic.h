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

#ifndef MALVADO_GRAPHIC_H
#define MALVADO_GRAPHIC_H
#include "malvado/collision.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Copied colors and primitive graphics need no platform or resource owner. */
typedef struct { MvCollisionShape shape; MvColor color; } MvGraphic;
/* Assign a canonical rectangle/circle with copied color. No resource retention.
 * A new process has no primitive graphic. Get always writes present on success;
 * when absent, graphic is unchanged. Outputs must be non-NULL. Clear is
 * idempotent. Foreign/invalid inputs return MV_INVALID_ARGUMENT; dead processes
 * return MV_NOT_FOUND. Failure preserves state and outputs. Owner-thread only.
 * Fixed colliders remain independent; new processes derive colliders from this
 * primitive by default. A platform image graph replaces this primitive: get
 * reports absent while an image is selected. Set replaces either graph kind;
 * clear releases either kind. Automatic animation is not part of this service. */
MvResult mv_process_graphic_set(MvContext *ctx, MvProcessRef process, MvGraphic graphic);
MvResult mv_process_graphic_get(MvContext *ctx, MvProcessRef process, MvGraphic *graphic, int *present);
MvResult mv_process_graphic_clear(MvContext *ctx, MvProcessRef process);

enum {
    MV_TEXT_ALIGN_LEFT = 0,
    MV_TEXT_ALIGN_CENTER = 1,
    MV_TEXT_ALIGN_RIGHT = 2
};
/* Text alignment uses measured nonnegative pixel width and MV_TEXT_ALIGN_*.
 * Center uses integer width/2. Saturate the result
 * to the int coordinate range. Return 1 on success; invalid width/alignment or
 * NULL output returns 0 without modifying output. No backend or owner needed. */
int mv_text_aligned_x(int x, int width, int alignment, int *out);

/* Per-process drawing commands. Append copies values and text in call order.
 * Box dimensions and circle radius must be positive; filled is 0 or 1. Box
 * exclusive far edges (x + width, y + height) and circle bounds must fit int.
 * Line endpoints are pixel centers. Thickness is in world pixels and must
 * be finite and in FLT_MIN..FLT_MAX/16. Equal endpoints draw a centered square.
 * Text is a NUL-terminated string;
 * size is passed unchanged to the built-in renderer (raylib uses a minimum of
 * 10 pixels, including for nonpositive values).
 * Commands use world coordinates, not the graph's position/rotation/scale.
 * They do not change graph selection or collision geometry. They survive ticks,
 * sleep and freeze until explicit clear or process cleanup. Language hosts clear
 * immediately before actual activation, including low-cadence activations.
 * Count writes only on success. Clear is idempotent. Owner-thread only.
 * Invalid/foreign arguments return MV_INVALID_ARGUMENT; dead processes return
 * MV_NOT_FOUND. Allocation failure returns MV_OUT_OF_MEMORY. Failure preserves
 * the previous list and caller ownership. No backend is needed for collection. */
MvResult mv_process_draw_box(MvContext *ctx, MvProcessRef process,
    int x, int y, int width, int height, int filled, MvColor color);
MvResult mv_process_draw_circle(MvContext *ctx, MvProcessRef process,
    int x, int y, int radius, int filled, MvColor color);
MvResult mv_process_draw_line(MvContext *ctx, MvProcessRef process,
    int x1, int y1, int x2, int y2, double thickness, MvColor color);
/* One polygon, polyline or Bezier point in integer world coordinates. */
typedef struct { int x, y; } MvDrawPoint;
#define MV_DRAW_MAX_POINTS 256
/* Vector shapes. Each one is one command. A color with alpha paints each pixel
 * of one command once, also where its stroke crosses itself. Separate commands
 * blend with each other. The functions check and copy all values, and never keep
 * a caller array.
 * Fills use integer corners, like a box. Lines, polylines, Beziers, and triangle
 * and polygon outlines run through pixel centers, like a line. Circles, ellipses,
 * arcs and sectors are centered on (x, y). An outline is centered on the edge and
 * grows equally on both sides. The edge of a rectangle runs through the centers
 * of its border pixels. Filled and closed are 0 or 1. Thickness has the limits
 * of a line, and is checked also for a filled shape. Joins are beveled. Only a
 * rectangle with radius 0 has square outline corners.
 * Angles are finite degrees, clockwise from the right. Curves use at most 256
 * segments and stay within 0.25 pixels up to a radius of about 3200 pixels. A
 * larger curve can be less exact. */
MvResult mv_process_draw_point(MvContext *ctx, MvProcessRef process,
    int x, int y, MvColor color);
/* Radius is the corner radius. It is finite, 0 or more, and limited to half the
 * smaller side. Radius 0 with filled 1 or thickness 1 gives the same result as
 * mv_process_draw_box. */
MvResult mv_process_draw_rect(MvContext *ctx, MvProcessRef process, int x, int y,
    int width, int height, double radius, int filled, double thickness, MvColor color);
/* Filled 1 or thickness 1 gives the same result as mv_process_draw_circle. */
MvResult mv_process_draw_circle_styled(MvContext *ctx, MvProcessRef process,
    int x, int y, int radius, int filled, double thickness, MvColor color);
/* Accept either winding. Triangles follow the polygon rules, so a flat triangle
 * is invalid. */
MvResult mv_process_draw_triangle(MvContext *ctx, MvProcessRef process, int x1, int y1,
    int x2, int y2, int x3, int y3, int filled, double thickness, MvColor color);
/* Angle turns the ellipse around its center. A circle with the larger radius
 * must fit int coordinates. */
MvResult mv_process_draw_ellipse(MvContext *ctx, MvProcessRef process, int x, int y,
    int radius_x, int radius_y, double angle, int filled, double thickness, MvColor color);
/* A simple convex or concave polygon with 3..MV_DRAW_MAX_POINTS points, closed
 * automatically, in either winding. Points along a straight edge are valid.
 * Repeated points (also a repeated first point at the end), edges that touch or
 * cross, zero area, and a bounding box side of 2^30 or more are invalid. */
MvResult mv_process_draw_polygon(MvContext *ctx, MvProcessRef process,
    const MvDrawPoint *points, size_t count, int filled, double thickness, MvColor color);
/* 2..MV_DRAW_MAX_POINTS points. The line can cross itself. Repeated neighbors
 * count as one point. If all points are equal, draw a centered square. A closed
 * polyline needs 3 points after that merge. Open ends are flat. */
MvResult mv_process_draw_polyline(MvContext *ctx, MvProcessRef process,
    const MvDrawPoint *points, size_t count, int closed, double thickness, MvColor color);
/* Sweep is in -360..360. Positive is clockwise. Zero is checked, but adds no
 * command. A full turn is a closed circle without a seam. An outlined sector
 * includes its two radial edges, except for a full turn. */
MvResult mv_process_draw_arc(MvContext *ctx, MvProcessRef process, int x, int y,
    int radius, double start, double sweep, double thickness, MvColor color);
MvResult mv_process_draw_sector(MvContext *ctx, MvProcessRef process, int x, int y,
    int radius, double start, double sweep, int filled, double thickness, MvColor color);
/* Three (quadratic) or four (cubic) points, with both ends included. The center
 * of the curve uses at most 128 segments. The target error is 0.25 pixels, but a
 * very large or sharply bent curve can be less exact. If all points are equal,
 * draw a centered square. */
MvResult mv_process_draw_bezier(MvContext *ctx, MvProcessRef process,
    const MvDrawPoint *points, size_t count, double thickness, MvColor color);
MvResult mv_process_draw_text(MvContext *ctx, MvProcessRef process,
    const char *text, int x, int y, int size, MvColor color);
/* The original entry point uses MV_TEXT_ALIGN_LEFT. Alignment changes only x. */
MvResult mv_process_draw_text_aligned(MvContext *ctx, MvProcessRef process,
    const char *text, int x, int y, int size, int alignment, MvColor color);
MvResult mv_process_draw_count(MvContext *ctx, MvProcessRef process, size_t *out);
MvResult mv_process_draw_clear(MvContext *ctx, MvProcessRef process);

/* Backend-independent graphic geometry. Dimensions must be finite and in
 * FLT_MIN..FLT_MAX/16. Rectangles accept center (top_left=0) or top-left (1)
 * pivots. Circles are centered. Return 1 on success, 0 for invalid input.
 * Failure leaves out unchanged. Values own no resources and can be copied. */
int mv_graphic_rect(double width, double height, int top_left, MvCollisionShape *out);
int mv_graphic_circle(double radius, MvCollisionShape *out);
/* Copied local sprite rectangle from positive pixel dimensions and a pivot in
 * cropped-image coordinates. Pivots must be finite with magnitude at most FLT_MAX/16, including
 * outside the rectangle. Original-canvas trim adjustment belongs to the importer.
 * Return 1, or 0 without changing out for invalid pivots, NULL or nonpositive dimensions.
 * No image, backend, process or resource is required or retained. */
int mv_graphic_sprite(int width, int height, double pivot_x, double pivot_y, MvCollisionShape *out);
#ifdef __cplusplus
}
#endif
#endif
