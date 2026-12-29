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
#include "draw_geometry.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define RADIANS (3.14159265358979323846 / 180.0)
#define CURVE_TOLERANCE 0.25
#define MAX_CURVE_SEGMENTS 256
#define MAX_BEZIER_SEGMENTS 128
/* These limits also leave room for the center and radial edges of a sector, and
 * for four corners and the straight edges of a rectangle. */
#define MAX_SECTOR_SEGMENTS (MAX_CURVE_SEGMENTS - 2)
#define MAX_CORNER_SEGMENTS (MAX_CURVE_SEGMENTS / 4 - 1)
#define MAX_PATH_POINTS (MAX_CURVE_SEGMENTS + 1)
#define POLYGON_SIZE_LIMIT (INT64_C(1) << 30)

typedef struct { double x, y; } Vec;
typedef struct {
    size_t count;
    Vec points[MAX_PATH_POINTS];
} Path;
typedef struct {
    size_t count;
    float points[MV_DRAW_MAX_TRIANGLES * 6];
} Triangles;

static int
thickness_valid(double thickness)
{
    return isfinite(thickness) && thickness >= FLT_MIN && thickness <= FLT_MAX / 16;
}

static int
style_valid(int filled, double thickness)
{
    return (filled == 0 || filled == 1) && thickness_valid(thickness);
}

static int
circle_valid(int x, int y, int radius)
{
    return radius > 0 && (int64_t)x + radius <= INT_MAX && (int64_t)x - radius >= INT_MIN &&
           (int64_t)y + radius <= INT_MAX && (int64_t)y - radius >= INT_MIN;
}

static int
arc_valid(int x, int y, int radius, double start, double sweep, double thickness)
{
    return circle_valid(x, y, radius) && isfinite(start) && fabs(sweep) <= 360 &&
           thickness_valid(thickness);
}

static void
add_point(Path *path, double x, double y)
{
    path->points[path->count++] = (Vec){x, y};
}

static void
add_triangle(Triangles *triangles, Vec a, Vec b, Vec c)
{
    float ax = (float)a.x, ay = (float)a.y, bx = (float)b.x, by = (float)b.y;
    float cx = (float)c.x, cy = (float)c.y;
    double area = ((double)bx - ax) * ((double)cy - ay) - ((double)by - ay) * ((double)cx - ax);
    if (area == 0) return;
    const float clockwise[] = {ax, ay, cx, cy, bx, by};
    const float counter_clockwise[] = {ax, ay, bx, by, cx, cy};
    memcpy(triangles->points + 6 * triangles->count++,
           area > 0 ? clockwise : counter_clockwise, sizeof(clockwise));
}

static MvResult
store_mesh(MvStoredDraw *command, const Triangles *triangles, int stroke, MvColor color)
{
    size_t bytes = triangles->count * 6 * sizeof(float);
    MvDrawMesh *mesh = malloc(sizeof(*mesh) + bytes);
    if (!mesh) return MV_OUT_OF_MEMORY;
    mesh->count = triangles->count;
    mesh->stroke = stroke;
    memcpy(mesh->points, triangles->points, bytes);
    *command = (MvStoredDraw){.kind = MV_STORED_MESH, .color = color, .data = mesh, .destroy = free};
    return MV_OK;
}

static MvResult
empty_mesh(MvStoredDraw *command, MvColor color)
{
    *command = (MvStoredDraw){.kind = MV_STORED_MESH, .color = color};
    return MV_OK;
}

/* The path must be convex, or a sector that starts at its center. */
static MvResult
store_fan(MvStoredDraw *command, const Path *path, MvColor color)
{
    Triangles triangles;
    triangles.count = 0;
    for (size_t i = 1; i + 1 < path->count; ++i)
        add_triangle(&triangles, path->points[0], path->points[i], path->points[i + 1]);
    return store_mesh(command, &triangles, 0, color);
}

/* Repeated neighbors have no direction. The tolerance only removes rounding
 * noise from curve ends: input points are integers. */
static int
same_point(Vec a, Vec b)
{
    return hypot(b.x - a.x, b.y - a.y) < 1e-6;
}

static void
merge_points(Path *path, int closed)
{
    size_t count = 0;
    for (size_t i = 0; i < path->count; ++i)
        if (!count || !same_point(path->points[count - 1], path->points[i]))
            path->points[count++] = path->points[i];
    while (closed && count > 1 && same_point(path->points[count - 1], path->points[0])) --count;
    path->count = count;
}

/* Each segment is a rectangle that includes both path points, so its triangles
 * share full edges with the joins. */
static void
add_segment(Triangles *triangles, Vec a, Vec b, Vec side)
{
    Vec corners[] = {
        {a.x - side.x, a.y - side.y}, {b.x - side.x, b.y - side.y}, b,
        {b.x + side.x, b.y + side.y}, {a.x + side.x, a.y + side.y}
    };
    for (size_t i = 0; i < 4; ++i)
        add_triangle(triangles, a, corners[i], corners[i + 1]);
}

/* Fill the outer corner. A straight line or a full fold needs no join. */
static void
add_bevel(Triangles *triangles, Vec point, Vec before, Vec after)
{
    double turn = before.x * after.y - before.y * after.x;
    double scale = hypot(before.x, before.y) * hypot(after.x, after.y);
    if (fabs(turn) <= 1e-12 * scale) return;
    double side = turn > 0 ? -1 : 1;
    add_triangle(triangles, point, (Vec){point.x + before.x * side, point.y + before.y * side},
                 (Vec){point.x + after.x * side, point.y + after.y * side});
}

static MvResult
store_stroke(MvStoredDraw *command, Path *path, int closed, double thickness, MvColor color)
{
    Triangles triangles;
    triangles.count = 0;
    merge_points(path, closed);
    size_t count = path->count;
    if (count < 3) closed = 0;
    size_t segments = closed ? count : count ? count - 1 : 0;
    Vec sides[MAX_PATH_POINTS]; /* Half the thickness, at 90 degrees to each segment. */
    for (size_t i = 0; i < segments; ++i) {
        Vec a = path->points[i], b = path->points[(i + 1) % count];
        double scale = thickness / 2 / hypot(b.x - a.x, b.y - a.y);
        sides[i] = (Vec){(a.y - b.y) * scale, (b.x - a.x) * scale};
        add_segment(&triangles, a, b, sides[i]);
    }
    for (size_t i = closed ? 0 : 1; i < segments; ++i)
        add_bevel(&triangles, path->points[i], sides[(i + segments - 1) % segments], sides[i]);
    return store_mesh(command, &triangles, 1, color);
}

/* Segments that keep a circular arc of this radius inside the tolerance. */
static double
arc_segments(double radius, double sweep)
{
    if (radius <= CURVE_TOLERANCE) return 1;
    /* A tiny sweep can round to 0. */
    return fmax(ceil(fabs(sweep) * RADIANS / (2 * acos(1 - CURVE_TOLERANCE / radius))), 1);
}

typedef struct { double x, y, radius_x, radius_y, angle; } Ellipse;

/* A full turn uses a multiple of 4 segments, to include the end of each axis,
 * and does not repeat its first point. */
static void
add_arc(Path *path, Ellipse shape, double start, double sweep, double segments, double limit)
{
    int full = fabs(sweep) == 360;
    if (full) segments = 4 * ceil(segments / 4);
    size_t count = (size_t)fmin(segments, full ? MAX_CURVE_SEGMENTS : limit);
    double cosine = cos(shape.angle * RADIANS), sine = sin(shape.angle * RADIANS);
    for (size_t i = 0; i < count + !full; ++i) {
        double angle = (start + sweep * (double)i / (double)count) * RADIANS;
        double x = shape.radius_x * cos(angle), y = shape.radius_y * sin(angle);
        add_point(path, shape.x + x * cosine - y * sine, shape.y + x * sine + y * cosine);
    }
}

static void
add_circular_arc(Path *path, double x, double y, double radius, double start, double sweep,
                 double thickness, double limit)
{
    add_arc(path, (Ellipse){x, y, radius, radius, 0}, start, sweep,
            arc_segments(radius + thickness / 2, sweep), limit);
}

static void
add_rounded_rect(Path *path, Vec from, Vec to, double radius, double thickness)
{
    add_circular_arc(path, to.x - radius, to.y - radius, radius, 0, 90, thickness, MAX_CORNER_SEGMENTS);
    add_circular_arc(path, from.x + radius, to.y - radius, radius, 90, 90, thickness, MAX_CORNER_SEGMENTS);
    add_circular_arc(path, from.x + radius, from.y + radius, radius, 180, 90, thickness, MAX_CORNER_SEGMENTS);
    add_circular_arc(path, to.x - radius, from.y + radius, radius, 270, 90, thickness, MAX_CORNER_SEGMENTS);
}

/* Square corners. The path runs through the centers of the outline pixels. */
static MvResult
store_frame(MvStoredDraw *command, Vec from, Vec to, double thickness, MvColor color)
{
    double half = thickness / 2;
    Vec outer[] = {{from.x - half, from.y - half}, {to.x + half, from.y - half},
                   {to.x + half, to.y + half}, {from.x - half, to.y + half}};
    Vec inner[] = {{from.x + half, from.y + half}, {to.x - half, from.y + half},
                   {to.x - half, to.y - half}, {from.x + half, to.y - half}};
    Triangles triangles;
    triangles.count = 0;
    if (inner[0].x >= inner[2].x || inner[0].y >= inner[2].y) {
        add_triangle(&triangles, outer[0], outer[1], outer[2]);
        add_triangle(&triangles, outer[0], outer[2], outer[3]);
    } else {
        for (size_t i = 0; i < 4; ++i) {
            size_t next = (i + 1) % 4;
            add_triangle(&triangles, outer[i], outer[next], inner[next]);
            add_triangle(&triangles, outer[i], inner[next], inner[i]);
        }
    }
    return store_mesh(command, &triangles, 0, color);
}

static int64_t
cross(MvDrawPoint a, MvDrawPoint b, MvDrawPoint c)
{
    return ((int64_t)b.x - a.x) * ((int64_t)c.y - a.y) - ((int64_t)b.y - a.y) * ((int64_t)c.x - a.x);
}

static int
sign(int64_t value)
{
    return (value > 0) - (value < 0);
}

static int
ranges_touch(int a, int b, int c, int d)
{
    int low = a < b ? a : b, high = a < b ? b : a;
    return (c >= low || d >= low) && (c <= high || d <= high);
}

static int
edges_touch(MvDrawPoint a, MvDrawPoint b, MvDrawPoint c, MvDrawPoint d)
{
    int ab_c = sign(cross(a, b, c)), ab_d = sign(cross(a, b, d));
    if (!ab_c && !ab_d)
        return ranges_touch(a.x, b.x, c.x, d.x) && ranges_touch(a.y, b.y, c.y, d.y);
    return ab_c != ab_d && sign(cross(c, d, a)) != sign(cross(c, d, b));
}

/* Reject a repeated point and a spike, which turns back on a straight line. */
static int
corner_valid(MvDrawPoint a, MvDrawPoint b, MvDrawPoint c)
{
    int64_t forward = ((int64_t)b.x - a.x) * ((int64_t)c.x - b.x) +
                      ((int64_t)b.y - a.y) * ((int64_t)c.y - b.y);
    return cross(a, b, c) != 0 || forward > 0;
}

static int
polygon_valid(const MvDrawPoint *points, size_t count)
{
    if (!points || count < 3 || count > MV_DRAW_MAX_POINTS) return 0;
    MvDrawPoint low = points[0], high = points[0];
    for (size_t i = 1; i < count; ++i) {
        if (points[i].x < low.x) low.x = points[i].x;
        if (points[i].y < low.y) low.y = points[i].y;
        if (points[i].x > high.x) high.x = points[i].x;
        if (points[i].y > high.y) high.y = points[i].y;
    }
    /* This limit keeps every product below inside 64 bits. */
    if ((int64_t)high.x - low.x >= POLYGON_SIZE_LIMIT ||
        (int64_t)high.y - low.y >= POLYGON_SIZE_LIMIT)
        return 0;
    for (size_t i = 0; i < count; ++i) {
        MvDrawPoint a = points[i], b = points[(i + 1) % count];
        if (!corner_valid(a, b, points[(i + 2) % count])) return 0;
        for (size_t j = i + 2; j < count; ++j) {
            if (i == 0 && j == count - 1) continue; /* These edges share a corner. */
            if (edges_touch(a, b, points[j], points[(j + 1) % count])) return 0;
        }
    }
    return 1;
}

/* The corner at the leftmost, then topmost, point is always convex. */
static int
polygon_winding(const MvDrawPoint *points, size_t count)
{
    size_t first = 0;
    for (size_t i = 1; i < count; ++i)
        if (points[i].x < points[first].x ||
            (points[i].x == points[first].x && points[i].y < points[first].y))
            first = i;
    return sign(cross(points[(first + count - 1) % count], points[first],
                      points[(first + 1) % count]));
}

static int
is_ear(const MvDrawPoint *points, size_t count, size_t corner, int winding)
{
    size_t before = (corner + count - 1) % count, after = (corner + 1) % count;
    MvDrawPoint a = points[before], b = points[corner], c = points[after];
    if (sign(cross(a, b, c)) != winding) return 0;
    for (size_t i = 0; i < count; ++i) {
        if (i == before || i == corner || i == after) continue;
        if (sign(cross(a, b, points[i])) != -winding && sign(cross(b, c, points[i])) != -winding &&
            sign(cross(c, a, points[i])) != -winding)
            return 0;
    }
    return 1;
}

/* Ear clipping. A point on a cut is not allowed, so triangles share full edges. */
static MvResult
store_polygon(MvStoredDraw *command, const MvDrawPoint *points, size_t count, MvColor color)
{
    Triangles triangles;
    MvDrawPoint left[MV_DRAW_MAX_POINTS];
    int winding = polygon_winding(points, count);
    triangles.count = 0;
    memcpy(left, points, count * sizeof(*points));
    while (count >= 3) {
        size_t corner = 0;
        while (corner < count && !is_ear(left, count, corner, winding)) ++corner;
        if (corner == count) return MV_INVALID_ARGUMENT; /* Not possible for a valid polygon. */
        MvDrawPoint a = left[(corner + count - 1) % count], b = left[corner];
        MvDrawPoint c = left[(corner + 1) % count];
        add_triangle(&triangles, (Vec){a.x, a.y}, (Vec){b.x, b.y}, (Vec){c.x, c.y});
        memmove(left + corner, left + corner + 1, (count - corner - 1) * sizeof(*left));
        --count;
    }
    return store_mesh(command, &triangles, 0, color);
}

static void
add_pixel_centers(Path *path, const MvDrawPoint *points, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        add_point(path, points[i].x + 0.5, points[i].y + 0.5);
}

MvResult
malvado_prepare_point(MvStoredDraw *command, int x, int y, MvColor color)
{
    return malvado_prepare_rect(command, x, y, 1, 1, 0, 1, 1, color);
}

MvResult
malvado_prepare_line(MvStoredDraw *command, int x1, int y1, int x2, int y2,
                     double thickness, MvColor color)
{
    if (!thickness_valid(thickness)) return MV_INVALID_ARGUMENT;
    *command = (MvStoredDraw){.kind = MV_STORED_LINE, .x = x1, .y = y1, .x2 = x2, .y2 = y2,
        .thickness = (float)thickness, .color = color};
    return MV_OK;
}

MvResult
malvado_prepare_rect(MvStoredDraw *command, int x, int y, int width, int height,
                     double radius, int filled, double thickness, MvColor color)
{
    if (width <= 0 || height <= 0 || (int64_t)x + width > INT_MAX ||
        (int64_t)y + height > INT_MAX || !isfinite(radius) || radius < 0 ||
        !style_valid(filled, thickness))
        return MV_INVALID_ARGUMENT;
    radius = fmin(radius, fmin(width, height) / 2.0);
    /* The outline path is half a pixel inside the filled shape. */
    if (!filled) radius = fmax(radius - 0.5, 0);
    if (width == 1 || height == 1) radius = 0;
    if (radius == 0 && (filled || thickness == 1)) {
        *command = (MvStoredDraw){.kind = MV_STORED_BOX, .x = x, .y = y, .width = width,
            .height = height, .filled = filled, .color = color};
        return MV_OK;
    }
    Path path = {0};
    if (filled) {
        add_rounded_rect(&path, (Vec){x, y}, (Vec){(double)x + width, (double)y + height}, radius, 0);
        return store_fan(command, &path, color);
    }
    Vec from = {x + 0.5, y + 0.5}, to = {(double)x + width - 0.5, (double)y + height - 0.5};
    if (radius == 0) return store_frame(command, from, to, thickness, color);
    add_rounded_rect(&path, from, to, radius, thickness);
    return store_stroke(command, &path, 1, thickness, color);
}

MvResult
malvado_prepare_circle(MvStoredDraw *command, int x, int y, int radius,
                       int filled, double thickness, MvColor color)
{
    if (!circle_valid(x, y, radius) || !style_valid(filled, thickness))
        return MV_INVALID_ARGUMENT;
    if (filled || thickness == 1) {
        *command = (MvStoredDraw){.kind = MV_STORED_CIRCLE, .x = x, .y = y, .radius = radius,
            .filled = filled, .color = color};
        return MV_OK;
    }
    return malvado_prepare_arc(command, x, y, radius, 0, 360, thickness, color);
}

MvResult
malvado_prepare_triangle(MvStoredDraw *command, int x1, int y1, int x2, int y2,
                         int x3, int y3, int filled, double thickness, MvColor color)
{
    const MvDrawPoint points[] = {{x1, y1}, {x2, y2}, {x3, y3}};
    return malvado_prepare_polygon(command, points, 3, filled, thickness, color);
}

MvResult
malvado_prepare_ellipse(MvStoredDraw *command, int x, int y, int radius_x, int radius_y,
                        double angle, int filled, double thickness, MvColor color)
{
    if (!circle_valid(x, y, radius_x) || !circle_valid(x, y, radius_y) || !isfinite(angle) ||
        !style_valid(filled, thickness))
        return MV_INVALID_ARGUMENT;
    Path path = {0};
    double large = fmax(radius_x, radius_y), small = fmin(radius_x, radius_y);
    double segments = arc_segments(large, 360);
    /* The ends of a thin ellipse turn quickly. A thick outline needs more segments. */
    if (!filled)
        segments = fmax(arc_segments(large + thickness / 2, 360),
                        arc_segments(thickness / 2, 360) * large / small);
    add_arc(&path, (Ellipse){x, y, radius_x, radius_y, fmod(angle, 360)}, 0, 360, segments,
            MAX_CURVE_SEGMENTS);
    return filled ? store_fan(command, &path, color)
                  : store_stroke(command, &path, 1, thickness, color);
}

MvResult
malvado_prepare_polygon(MvStoredDraw *command, const MvDrawPoint *points, size_t count,
                        int filled, double thickness, MvColor color)
{
    if (!style_valid(filled, thickness) || !polygon_valid(points, count))
        return MV_INVALID_ARGUMENT;
    if (filled) return store_polygon(command, points, count, color);
    Path path = {0};
    add_pixel_centers(&path, points, count);
    return store_stroke(command, &path, 1, thickness, color);
}

MvResult
malvado_prepare_polyline(MvStoredDraw *command, const MvDrawPoint *points, size_t count,
                         int closed, double thickness, MvColor color)
{
    if (!points || count < 2 || count > MV_DRAW_MAX_POINTS || (closed != 0 && closed != 1) ||
        !thickness_valid(thickness))
        return MV_INVALID_ARGUMENT;
    Path path = {0};
    add_pixel_centers(&path, points, count);
    merge_points(&path, closed);
    if (closed && path.count < 3) return MV_INVALID_ARGUMENT;
    if (path.count == 1)
        return malvado_prepare_line(command, points[0].x, points[0].y, points[0].x, points[0].y,
                                    thickness, color);
    return store_stroke(command, &path, closed, thickness, color);
}

MvResult
malvado_prepare_arc(MvStoredDraw *command, int x, int y, int radius, double start,
                    double sweep, double thickness, MvColor color)
{
    if (!arc_valid(x, y, radius, start, sweep, thickness)) return MV_INVALID_ARGUMENT;
    if (sweep == 0) return empty_mesh(command, color);
    Path path = {0};
    add_circular_arc(&path, x, y, radius, fmod(start, 360), sweep, thickness,
                     MAX_CURVE_SEGMENTS);
    return store_stroke(command, &path, fabs(sweep) == 360, thickness, color);
}

MvResult
malvado_prepare_sector(MvStoredDraw *command, int x, int y, int radius, double start,
                       double sweep, int filled, double thickness, MvColor color)
{
    if (filled != 0 && filled != 1) return MV_INVALID_ARGUMENT;
    if (!arc_valid(x, y, radius, start, sweep, thickness)) return MV_INVALID_ARGUMENT;
    if (sweep == 0) return empty_mesh(command, color);
    Path path = {0};
    /* A full turn has no radial edges. */
    if (fabs(sweep) != 360) add_point(&path, x, y);
    add_circular_arc(&path, x, y, radius, fmod(start, 360), sweep, filled ? 0 : thickness,
                     MAX_SECTOR_SEGMENTS);
    return filled ? store_fan(command, &path, color)
                  : store_stroke(command, &path, 1, thickness, color);
}

/* The error of n equal steps is at most degree * (degree - 1) * bend / (8 * n * n). */
static double
bezier_segments(const MvDrawPoint *points, size_t count, double thickness)
{
    double bend = 0, degree = (double)count - 1;
    for (size_t i = 0; i + 2 < count; ++i)
        bend = fmax(bend, hypot((double)points[i].x - 2.0 * points[i + 1].x + points[i + 2].x,
                                (double)points[i].y - 2.0 * points[i + 1].y + points[i + 2].y));
    double segments = ceil(sqrt(degree * (degree - 1) * bend / (8 * CURVE_TOLERANCE)));
    return fmin(fmax(segments, arc_segments(thickness / 2, 360)), MAX_BEZIER_SEGMENTS);
}

static Vec
bezier_point(const MvDrawPoint *points, size_t count, double t)
{
    Vec work[4];
    for (size_t i = 0; i < count; ++i)
        work[i] = (Vec){points[i].x + 0.5, points[i].y + 0.5};
    for (size_t left = count - 1; left; --left)
        for (size_t i = 0; i < left; ++i)
            work[i] = (Vec){work[i].x * (1 - t) + work[i + 1].x * t,
                            work[i].y * (1 - t) + work[i + 1].y * t};
    return work[0];
}

MvResult
malvado_prepare_bezier(MvStoredDraw *command, const MvDrawPoint *points, size_t count,
                       double thickness, MvColor color)
{
    if (!points || (count != 3 && count != 4) || !thickness_valid(thickness))
        return MV_INVALID_ARGUMENT;
    Path path = {0};
    size_t segments = (size_t)bezier_segments(points, count, thickness);
    for (size_t i = 0; i <= segments; ++i) {
        Vec point = bezier_point(points, count, (double)i / (double)segments);
        add_point(&path, point.x, point.y);
    }
    merge_points(&path, 0);
    if (path.count == 1)
        return malvado_prepare_line(command, points[0].x, points[0].y, points[0].x, points[0].y,
                                    thickness, color);
    return store_stroke(command, &path, 0, thickness, color);
}
