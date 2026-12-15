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

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "malvado/collision.h"
#include "collision_internal.h"

static int
valid_rect(MvRect r)
{
    return isfinite(r.x) && isfinite(r.y) && isfinite(r.width) &&
           isfinite(r.height) && r.width > 0 && r.height > 0 &&
           isfinite(r.x + r.width) && isfinite(r.y + r.height) &&
           r.x + r.width > r.x && r.y + r.height > r.y;
}

int
mv_rect_overlaps(MvRect a, MvRect b)
{
    if (!valid_rect(a) || !valid_rect(b))
        return -1;
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}

int
mv_rect_contains(MvRect r, double x, double y)
{
    if (!valid_rect(r) || !isfinite(x) || !isfinite(y))
        return -1;
    return x >= r.x && x < r.x + r.width &&
           y >= r.y && y < r.y + r.height;
}

typedef MvCollisionGeometry WorldShape;

int
malvado_collision_geometry(MvCollisionShape shape, MvCollisionTransform transform,
                           MvCollisionGeometry *out)
{
    if ((shape.kind != MV_COLLISION_CIRCLE && shape.kind != MV_COLLISION_RECT) ||
        !isfinite(shape.offset_x) || !isfinite(shape.offset_y) ||
        !isfinite(transform.x) || !isfinite(transform.y) || !isfinite(transform.angle) ||
        !isfinite(transform.scale) || transform.scale <= 0)
        return 0;
    if (shape.kind == MV_COLLISION_CIRCLE) {
        if (!isfinite(shape.radius) || shape.radius <= 0)
            return 0;
    } else if (!isfinite(shape.width) || !isfinite(shape.height) ||
               shape.width <= 0 || shape.height <= 0) {
        return 0;
    }
    double angle = fmod(transform.angle, 360.0) * (3.14159265358979323846 / 180.0);
    double c = cos(angle), s = sin(angle);
    double ox = shape.offset_x * transform.scale, oy = shape.offset_y * transform.scale;
    *out = (WorldShape){.kind = shape.kind,
        .x = transform.x + c * ox - s * oy,
        .y = transform.y + s * ox + c * oy,
        .ux = c, .uy = s};
    if (shape.kind == MV_COLLISION_CIRCLE) {
        out->radius = shape.radius * transform.scale;
        out->bound_x = out->bound_y = out->radius;
    } else {
        out->hx = shape.width * transform.scale / 2;
        out->hy = shape.height * transform.scale / 2;
        out->bound_x = fabs(c) * out->hx + fabs(s) * out->hy;
        out->bound_y = fabs(s) * out->hx + fabs(c) * out->hy;
    }
    if (shape.kind == MV_COLLISION_RECT && (out->hx <= 0 || out->hy <= 0))
        return 0;
    return isfinite(out->x) && isfinite(out->y) &&
           fabs(out->x) <= DBL_MAX / 16 && fabs(out->y) <= DBL_MAX / 16 &&
           out->bound_x <= DBL_MAX / 16 && out->bound_y <= DBL_MAX / 16 &&
           isfinite(out->bound_x) &&
           isfinite(out->bound_y) && out->bound_x > 0 && out->bound_y > 0 &&
           isfinite(out->x + out->bound_x) && isfinite(out->x - out->bound_x) &&
           isfinite(out->y + out->bound_y) && isfinite(out->y - out->bound_y);
}

int
mv_collision_bounds(MvCollisionShape shape, MvCollisionTransform transform,
                    MvCollisionBounds *bounds)
{
    WorldShape world;
    if (!bounds || !malvado_collision_geometry(shape, transform, &world))
        return 0;
    *bounds = (MvCollisionBounds){world.x, world.y, world.bound_x, world.bound_y};
    return 1;
}

static double
projection_radius(const WorldShape *shape, double x, double y)
{
    return shape->hx * fabs(shape->ux * x + shape->uy * y) +
           shape->hy * fabs(-shape->uy * x + shape->ux * y);
}

static int
rectangles_overlap(const WorldShape *a, const WorldShape *b)
{
    double dx = b->x - a->x, dy = b->y - a->y;
    const double axes[4][2] = {{a->ux, a->uy}, {-a->uy, a->ux},
                                {b->ux, b->uy}, {-b->uy, b->ux}};
    for (int i = 0; i < 4; ++i) {
        double x = axes[i][0], y = axes[i][1];
        if (fabs(dx * x + dy * y) >= projection_radius(a, x, y) + projection_radius(b, x, y))
            return 0;
    }
    return 1;
}

static int
circle_rect_overlap(const WorldShape *circle, const WorldShape *rect)
{
    double dx = circle->x - rect->x, dy = circle->y - rect->y;
    double x = fabs(dx * rect->ux + dy * rect->uy) - rect->hx;
    double y = fabs(-dx * rect->uy + dy * rect->ux) - rect->hy;
    x = fmax(x, 0);
    y = fmax(y, 0);
    return hypot(x, y) < circle->radius;
}

int
mv_collision_overlap(MvCollisionShape a, MvCollisionTransform transform_a,
                     MvCollisionShape b, MvCollisionTransform transform_b)
{
    WorldShape first, second;
    if (!malvado_collision_geometry(a, transform_a, &first) ||
        !malvado_collision_geometry(b, transform_b, &second))
        return -1;
    double dx = second.x - first.x, dy = second.y - first.y;
    if (fabs(dx) >= first.bound_x + second.bound_x ||
        fabs(dy) >= first.bound_y + second.bound_y)
        return 0;
    if (first.kind == MV_COLLISION_CIRCLE && second.kind == MV_COLLISION_CIRCLE)
        return hypot(dx, dy) < first.radius + second.radius;
    if (first.kind == MV_COLLISION_CIRCLE)
        return circle_rect_overlap(&first, &second);
    if (second.kind == MV_COLLISION_CIRCLE)
        return circle_rect_overlap(&second, &first);
    return rectangles_overlap(&first, &second);
}

int
malvado_collision_segment(MvCollisionPoint start, MvCollisionPoint end,
                          MvCollisionSegment *out)
{
    if (!isfinite(start.x) || !isfinite(start.y) || !isfinite(end.x) || !isfinite(end.y))
        return 0;
    double dx = end.x - start.x, dy = end.y - start.y;
    double length = hypot(dx, dy);
    if (!isfinite(length) || length == 0)
        return 0;
    *out = (MvCollisionSegment){start, end, dx, dy, length};
    return 1;
}

/* Compensate for rounding in the second product before subtracting. */
static double
product_difference(double a, double b, double c, double d)
{
    double product = c * d;
    return fma(a, b, -product) - fma(c, d, -product);
}

/* Positive outside, negative inside. Factoring avoids subtracting two
 * rounded squares near the boundary. Inputs are scaled by a power of two. */
static double
circle_gap(MvCollisionPoint point, double radius)
{
    double major = fmax(fabs(point.x), fabs(point.y));
    double minor = fmin(fabs(point.x), fabs(point.y));
    if (major == radius && minor != 0)
        return fmax(minor * minor, DBL_TRUE_MIN);
    return product_difference(minor, minor, radius - major, radius + major);
}

static double
circle_point_gap(MvCollisionPoint point, double radius)
{
    int exponent;
    frexp(fmax(radius, fmax(fabs(point.x), fabs(point.y))), &exponent);
    return circle_gap((MvCollisionPoint){scalbn(point.x, -exponent), scalbn(point.y, -exponent)},
                      scalbn(radius, -exponent));
}

/* If only a few bits of the extent survive at this scale, a hit and a miss
 * may round to the same contact. Do not report either as reliable. */
static int
extent_resolved(double extent, double magnitude)
{
    return extent >= (32 * DBL_EPSILON) * magnitude;
}

static int
ray_circle(const WorldShape *circle, const MvCollisionSegment *segment,
           MvCollisionPoint start, MvCollisionPoint end, MvCollisionRayHit *hit)
{
    double start_gap = circle_point_gap(start, circle->radius);
    if (start_gap <= 0) {
        if (start_gap == 0) {
            hit->normal_x = start.x / circle->radius;
            hit->normal_y = start.y / circle->radius;
        }
        return 1;
    }

    double magnitude = fmax(segment->length, fmax(fabs(start.x), fabs(start.y)));
    magnitude = fmax(circle->radius, fmax(magnitude, fmax(fabs(end.x), fabs(end.y))));
    if (!extent_resolved(circle->radius, magnitude))
        return -1;
    int exponent;
    frexp(magnitude, &exponent);
    double r = scalbn(circle->radius, -exponent);
    MvCollisionPoint p = {scalbn(start.x, -exponent), scalbn(start.y, -exponent)};
    MvCollisionPoint q = {scalbn(end.x, -exponent), scalbn(end.y, -exponent)};
    double dx = scalbn(segment->dx, -exponent), dy = scalbn(segment->dy, -exponent);
    double length = hypot(dx, dy);
    if (length == 0)
        return -1;

    double along = product_difference(p.x, dx, -p.y, dy);
    double end_along = product_difference(q.x, dx, -q.y, dy);
    double end_gap = circle_point_gap(end, circle->radius);
    if (along >= 0 || (end_along <= 0 && end_gap > 0))
        return 0;
    if (end_along <= 0 && end_gap == 0) {
        hit->fraction = 1;
        hit->normal_x = end.x / circle->radius;
        hit->normal_y = end.y / circle->radius;
        return 1;
    }

    /* Compare the cross product to r*length before dividing. For a tangent
     * the two can be exactly equal even when the division would round up. */
    MvCollisionPoint anchor = fabs(along) < fabs(end_along) ? p : q;
    double cross = product_difference(dx, anchor.y, dy, anchor.x);
    double limit = r * length;
    if (limit == 0)
        return -1;
    if (fabs(cross) > limit)
        return end_gap < 0 ? -1 : 0;
    double perpendicular = cross / length;
    double chord = sqrt(((limit - fabs(cross)) / length) * (r + fabs(perpendicular)));
    /* This is -along/length - chord, without cancellation near the start. */
    double entry = circle_gap(p, r) / (-along / length + chord);
    hit->fraction = entry / length;
    if (!(hit->fraction > 0 && hit->fraction <= 1))
        return -1;
    hit->normal_x = (-dx * (chord / r) - dy * (perpendicular / r)) / length;
    hit->normal_y = (-dy * (chord / r) + dx * (perpendicular / r)) / length;
    return 1;
}

static MvCollisionPoint
rect_local(const WorldShape *rect, MvCollisionPoint point)
{
    return (MvCollisionPoint){
        product_difference(point.x, rect->ux, -point.y, rect->uy),
        product_difference(point.y, rect->ux, point.x, rect->uy)};
}

static void
rect_normal(const WorldShape *rect, int axis, double sign, MvCollisionRayHit *hit)
{
    hit->normal_x = sign * (axis == 0 ? rect->ux : -rect->uy);
    hit->normal_y = sign * (axis == 0 ? rect->uy : rect->ux);
}

static int
ray_rect_edges(const WorldShape *rect, MvCollisionPoint start, MvCollisionPoint end,
               const double low[2], const double high[2], MvCollisionRayHit *hit)
{
    if (!isfinite(start.x) || !isfinite(start.y))
        return -1;
    if (start.x >= low[0] && start.x <= high[0] && start.y >= low[1] && start.y <= high[1]) {
        if (start.x == low[0] || start.x == high[0])
            rect_normal(rect, 0, start.x == low[0] ? -1 : 1, hit);
        else if (start.y == low[1] || start.y == high[1])
            rect_normal(rect, 1, start.y == low[1] ? -1 : 1, hit);
        return 1;
    }

    const double a[2] = {start.x, start.y}, b[2] = {end.x, end.y};
    double first[2] = {-INFINITY, -INFINITY}, last[2] = {INFINITY, INFINITY};
    double sign[2];
    for (int i = 0; i < 2; ++i) {
        if (!isfinite(b[i]))
            return -1;
        if ((a[i] < low[i] && b[i] < low[i]) || (a[i] > high[i] && b[i] > high[i]))
            return 0;
        double delta = b[i] - a[i];
        double span = high[i] - low[i];
        if (!isfinite(delta) || !extent_resolved(span, fmax(span, fabs(delta))))
            return -1;
        sign[i] = delta > 0 ? -1 : 1;
        if (delta != 0) {
            first[i] = ((delta > 0 ? low[i] : high[i]) - a[i]) / delta;
            last[i] = ((delta > 0 ? high[i] : low[i]) - a[i]) / delta;
        }
    }
    double enter = fmax(first[0], first[1]);
    if (enter > fmin(last[0], last[1]) || enter > 1)
        return 0;
    if (!(enter > 0))
        return -1;
    hit->fraction = enter;
    /* X wins at corners, even when the segment follows or leaves its face. */
    if (enter == first[0])
        rect_normal(rect, 0, sign[0], hit);
    else if (enter == last[0])
        rect_normal(rect, 0, -sign[0], hit);
    else if (a[0] == b[0] && (a[0] == low[0] || a[0] == high[0]))
        rect_normal(rect, 0, a[0] == low[0] ? -1 : 1, hit);
    else
        rect_normal(rect, 1, sign[1], hit);
    return 1;
}

static int
ray_rect(const WorldShape *rect, MvCollisionPoint start, MvCollisionPoint end,
         MvCollisionRayHit *hit)
{
    const double low[2] = {-rect->hx, -rect->hy}, high[2] = {rect->hx, rect->hy};
    return ray_rect_edges(rect, rect_local(rect, start), rect_local(rect, end), low, high, hit);
}

static int
segment_outside_axis(double start, double end, double center, double extent)
{
    /* Round outward. Leave room for the error in a rotated AABB's extent. */
    extent += (4 * DBL_EPSILON) * extent;
    return fmax(start, end) < nextafter(center - extent, -INFINITY) ||
           fmin(start, end) > nextafter(center + extent, INFINITY);
}

static int
ray_hit_position(const MvCollisionSegment *segment, MvCollisionRayHit *hit)
{
    double t = hit->fraction;
    hit->distance = t * segment->length;
    if (t <= 0.5) {
        hit->point_x = fma(t, segment->dx, segment->start.x);
        hit->point_y = fma(t, segment->dy, segment->start.y);
    } else {
        hit->point_x = fma(t - 1, segment->dx, segment->end.x);
        hit->point_y = fma(t - 1, segment->dy, segment->end.y);
    }
    return isfinite(hit->point_x) && isfinite(hit->point_y) && (t == 0 || hit->distance > 0);
}

int
malvado_collision_raycast(const MvCollisionGeometry *geometry,
                          const MvCollisionSegment *segment, MvCollisionRayHit *out)
{
    MvCollisionPoint start = segment->start, end = segment->end;
    if (segment_outside_axis(start.x, end.x, geometry->x, geometry->bound_x) ||
        segment_outside_axis(start.y, end.y, geometry->y, geometry->bound_y))
        return 0;
    MvCollisionPoint a = {start.x - geometry->x, start.y - geometry->y};
    MvCollisionPoint b = {end.x - geometry->x, end.y - geometry->y};
    if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(b.x) || !isfinite(b.y))
        return -1;

    MvCollisionRayHit hit = {.hit = 1};
    int rc = geometry->kind == MV_COLLISION_CIRCLE ? ray_circle(geometry, segment, a, b, &hit) :
                                                    ray_rect(geometry, a, b, &hit);
    if (rc != 1)
        return rc;
    double t = hit.fraction;
    double normal_length = hypot(hit.normal_x, hit.normal_y);
    if (!ray_hit_position(segment, &hit) ||
        ((t > 0 || normal_length != 0) && fabs(normal_length - 1) > 32 * DBL_EPSILON))
        return -1;
    if (normal_length != 0) {
        hit.normal_x /= normal_length;
        hit.normal_y /= normal_length;
    }
    if (t > 0) {
        /* World coordinates can round a valid local contact off the surface. */
        MvCollisionPoint p = {hit.point_x - geometry->x, hit.point_y - geometry->y};
        const double tolerance = 1.0 / 1024;
        if (geometry->kind == MV_COLLISION_CIRCLE) {
            if (hypot(p.x / geometry->radius - hit.normal_x,
                      p.y / geometry->radius - hit.normal_y) > tolerance)
                return -1;
        } else {
            p = rect_local(geometry, p);
            double x = fabs(p.x / geometry->hx), y = fabs(p.y / geometry->hy);
            if (x > 1 + tolerance || y > 1 + tolerance || fmax(x, y) < 1 - tolerance)
                return -1;
        }
    }
    *out = hit;
    return 1;
}

int
mv_collision_raycast(MvCollisionShape shape, MvCollisionTransform transform,
                     MvCollisionPoint start, MvCollisionPoint end, MvCollisionRayHit *out)
{
    MvCollisionSegment segment;
    WorldShape geometry;
    if (!out || !malvado_collision_segment(start, end, &segment) ||
        !malvado_collision_geometry(shape, transform, &geometry))
        return -1;
    return malvado_collision_raycast(&geometry, &segment, out);
}

int
mv_collision_contains(MvCollisionShape shape, MvCollisionTransform transform,
                      MvCollisionPoint point)
{
    WorldShape geometry;
    if (!isfinite(point.x) || !isfinite(point.y) ||
        !malvado_collision_geometry(shape, transform, &geometry)) return -1;
    double dx = point.x - geometry.x, dy = point.y - geometry.y;
    if (!isfinite(dx) || !isfinite(dy)) return -1;
    if (shape.kind == MV_COLLISION_CIRCLE)
        return circle_point_gap((MvCollisionPoint){dx, dy}, geometry.radius) <= 0;
    MvCollisionPoint local = rect_local(&geometry, (MvCollisionPoint){dx, dy});
    double x = local.x;
    double y = local.y;
    if (!isfinite(x) || !isfinite(y)) return -1;
    return fabs(x) <= geometry.hx && fabs(y) <= geometry.hy;
}

typedef struct {
    MvRect rect;
    size_t id;
} WorldRect;

struct MvCollisionWorld {
    WorldRect *rects;
    size_t count, capacity;
    size_t next_id;
    uint64_t revision;
};

#ifdef MALVADO_TEST_WORLD_COUNTERS
/* Test-only access to otherwise unreachable exhaustion states. */
void malvado_test_world_counters(MvCollisionWorld *world, size_t high_id, uint64_t revision)
{
    world->next_id = high_id;
    world->revision = revision;
}

uint64_t malvado_test_world_revision(const MvCollisionWorld *world)
{
    return world->revision;
}
#endif

static MvCollisionShape
world_rect_shape(MvRect rect)
{
    return (MvCollisionShape){.kind = MV_COLLISION_RECT, .width = rect.width, .height = rect.height};
}

static MvCollisionTransform
world_rect_transform(MvRect rect)
{
    return (MvCollisionTransform){rect.x + rect.width / 2, rect.y + rect.height / 2, 0, 1};
}

static int
world_rect_geometry(MvRect rect, WorldShape *geometry)
{
    return valid_rect(rect) && malvado_collision_geometry(world_rect_shape(rect),
                                                          world_rect_transform(rect), geometry);
}

static int
valid_world_id(size_t id)
{
    return id > 0 && id <= INT_MAX;
}

/* A saturated revision would make mutation indistinguishable to cache users.
 * Reject the next state change instead of wrapping or reusing a revision. */
static int
world_revision_can_advance(const MvCollisionWorld *world)
{
    return world->revision != UINT64_MAX;
}

MvCollisionWorld *
mv_collision_world_create(void)
{
    return calloc(1, sizeof(MvCollisionWorld));
}

void
mv_collision_world_destroy(MvCollisionWorld *world)
{
    if (!world)
        return;
    free(world->rects);
    free(world);
}

int
mv_collision_world_add_rect(MvCollisionWorld *world, MvRect rect, size_t *id)
{
    if (!world || !id || world->next_id >= INT_MAX ||
        !world_revision_can_advance(world))
        return 0;
    WorldShape bounds;
    if (!world_rect_geometry(rect, &bounds))
        return 0;
    if (world->count == world->capacity) {
        size_t capacity = world->capacity ? world->capacity * 2 : 16;
        if (capacity < world->capacity || capacity > SIZE_MAX / sizeof(*world->rects))
            return 0;
        WorldRect *rects = realloc(world->rects, capacity * sizeof(*rects));
        if (!rects)
            return 0;
        world->rects = rects;
        world->capacity = capacity;
    }
    size_t position = world->count;
    while (position && world->rects[position - 1].rect.x > rect.x) {
        world->rects[position] = world->rects[position - 1];
        --position;
    }
    world->rects[position] = (WorldRect){rect, world->next_id + 1};
    *id = ++world->next_id;
    ++world->count;
    ++world->revision;
    return 1;
}

int
mv_collision_world_get_rect(const MvCollisionWorld *world, size_t id, MvRect *out)
{
    if (!world || !valid_world_id(id) || !out)
        return -1;
    for (size_t i = 0; i < world->count; ++i) {
        if (world->rects[i].id == id) {
            *out = world->rects[i].rect;
            return 1;
        }
    }
    return 0;
}

static int
compare_world_id(const void *left, const void *right)
{
    const WorldRect *a = left, *b = right;
    return (a->id > b->id) - (a->id < b->id);
}

MvResult
mv_collision_world_rects(const MvCollisionWorld *world, MvCollisionWorldRect *out,
                         size_t capacity, size_t *total)
{
    if (!world || !total || (capacity && !out))
        return MV_INVALID_ARGUMENT;
    if (!capacity || !world->count) {
        *total = world->count;
        return MV_OK;
    }
    WorldRect *copy = malloc(world->count * sizeof(*copy));
    if (!copy)
        return MV_OUT_OF_MEMORY;
    memcpy(copy, world->rects, world->count * sizeof(*copy));
    qsort(copy, world->count, sizeof(*copy), compare_world_id);
    size_t amount = world->count < capacity ? world->count : capacity;
    for (size_t i = 0; i < amount; ++i)
        out[i] = (MvCollisionWorldRect){copy[i].id, copy[i].rect};
    *total = world->count;
    free(copy);
    return MV_OK;
}

static void
sort_world(MvCollisionWorld *world)
{
    for (size_t i = 1; i < world->count; ++i) {
        WorldRect item = world->rects[i];
        size_t j = i;
        while (j && world->rects[j - 1].rect.x > item.rect.x) {
            world->rects[j] = world->rects[j - 1];
            --j;
        }
        world->rects[j] = item;
    }
}

int
mv_collision_world_update_rect(MvCollisionWorld *world, size_t id, MvRect rect)
{
    WorldShape geometry;
    if (!world || !valid_world_id(id) || !world_rect_geometry(rect, &geometry))
        return -1;
    for (size_t i = 0; i < world->count; ++i) {
        if (world->rects[i].id != id)
            continue;
        MvRect old = world->rects[i].rect;
        if (rect.x != old.x || rect.y != old.y || rect.width != old.width || rect.height != old.height) {
            if (!world_revision_can_advance(world))
                return -1;
            world->rects[i].rect = rect;
            sort_world(world);
            ++world->revision;
        }
        return 1;
    }
    return 0;
}

int
mv_collision_world_remove_rect(MvCollisionWorld *world, size_t id)
{
    if (!world || !valid_world_id(id))
        return -1;
    for (size_t i = 0; i < world->count; ++i) {
        if (world->rects[i].id != id)
            continue;
        if (!world_revision_can_advance(world))
            return -1;
        memmove(world->rects + i, world->rects + i + 1,
                (world->count - i - 1) * sizeof(*world->rects));
        --world->count;
        ++world->revision;
        return 1;
    }
    return 0;
}

/* Keep both overlap queries on the legacy strict broadphase and predicate. */
static const WorldRect *
next_world_overlap(const MvCollisionWorld *world, MvCollisionShape shape,
                   MvCollisionTransform transform, const WorldShape *bounds, size_t *cursor)
{
    while (*cursor < world->count) {
        const WorldRect *item = &world->rects[(*cursor)++];
        MvRect rect = item->rect;
        if (rect.x >= bounds->x + bounds->bound_x)
            break;
        if (rect.x + rect.width <= bounds->x - bounds->bound_x ||
            rect.y >= bounds->y + bounds->bound_y ||
            rect.y + rect.height <= bounds->y - bounds->bound_y)
            continue;
        if (mv_collision_overlap(shape, transform, world_rect_shape(rect), world_rect_transform(rect)) == 1)
            return item;
    }
    return NULL;
}

static int
compare_ids(const void *left, const void *right)
{
    const size_t *a = left, *b = right;
    return (*a > *b) - (*a < *b);
}

MvResult
mv_collision_world_overlap_all(const MvCollisionWorld *world, MvCollisionShape shape,
                               MvCollisionTransform transform, size_t *out,
                               size_t capacity, size_t *total)
{
    WorldShape bounds;
    if (!world || !total || (capacity && !out) ||
        !malvado_collision_geometry(shape, transform, &bounds))
        return MV_INVALID_ARGUMENT;
    size_t count = 0, cursor = 0;
    while (next_world_overlap(world, shape, transform, &bounds, &cursor))
        ++count;
    if (!capacity || !count) {
        *total = count;
        return MV_OK;
    }
    size_t *ordered = malloc(count * sizeof(*ordered));
    if (!ordered)
        return MV_OUT_OF_MEMORY;
    const WorldRect *item;
    cursor = 0;
    size_t i = 0;
    while ((item = next_world_overlap(world, shape, transform, &bounds, &cursor)))
        ordered[i++] = item->id;
    qsort(ordered, count, sizeof(*ordered), compare_ids);
    size_t amount = count < capacity ? count : capacity;
    memcpy(out, ordered, amount * sizeof(*ordered));
    *total = count;
    free(ordered);
    return MV_OK;
}

int
mv_collision_world_raycast(const MvCollisionWorld *world, MvCollisionPoint start,
                           MvCollisionPoint end, MvCollisionRayHit *out)
{
    MvCollisionSegment segment;
    if (!world || !out || !malvado_collision_segment(start, end, &segment))
        return -1;
    MvCollisionRayHit best = {0};
    const WorldShape axes = {.ux = 1};
    for (size_t i = 0; i < world->count; ++i) {
        WorldRect item = world->rects[i];
        const double low[2] = {item.rect.x, item.rect.y};
        const double high[2] = {item.rect.x + item.rect.width, item.rect.y + item.rect.height};
        if (fmax(start.x, end.x) < low[0])
            break;
        if (fmin(start.x, end.x) > high[0] ||
            fmax(start.y, end.y) < low[1] || fmin(start.y, end.y) > high[1])
            continue;
        MvCollisionRayHit hit = {.hit = 1};
        int rc = ray_rect_edges(&axes, start, end, low, high, &hit);
        if (rc < 0)
            return -1;
        if (rc) {
            if (!ray_hit_position(&segment, &hit))
                return -1;
            if (hit.fraction > 0) {
                double tx = (high[0] - low[0]) / 1024, ty = (high[1] - low[1]) / 1024;
                if (hit.point_x < low[0] - tx || hit.point_x > high[0] + tx ||
                    hit.point_y < low[1] - ty || hit.point_y > high[1] + ty ||
                    (hit.normal_x && fabs(hit.point_x - (hit.normal_x < 0 ? low[0] : high[0])) > tx) ||
                    (hit.normal_y && fabs(hit.point_y - (hit.normal_y < 0 ? low[1] : high[1])) > ty))
                    return -1;
            }
        }
        if (rc && (!best.hit || hit.fraction < best.fraction ||
                   (hit.fraction == best.fraction && item.id < best.id))) {
            best = hit;
            best.id = item.id;
        }
    }
    if (best.hit)
        *out = best;
    return best.hit;
}

int
mv_collision_world_query(const MvCollisionWorld *world, MvCollisionShape shape,
                         MvCollisionTransform transform, size_t *id)
{
    WorldShape bounds;
    if (!world || !id || !malvado_collision_geometry(shape, transform, &bounds))
        return -1;
    size_t first = SIZE_MAX;
    size_t cursor = 0;
    const WorldRect *item;
    while ((item = next_world_overlap(world, shape, transform, &bounds, &cursor))) {
        if (item->id < first)
            first = item->id;
    }
    if (first == SIZE_MAX)
        return 0;
    *id = first;
    return 1;
}

static int
sweep_rectangles(const WorldShape *moving, const WorldShape *obstacle,
                 double dx, double dy, double *time, double *normal_x, double *normal_y)
{
    const double axes[4][2] = {{moving->ux, moving->uy}, {-moving->uy, moving->ux},
                                {1, 0}, {0, 1}};
    double enter = -INFINITY, exit = INFINITY, nx = 0, ny = 0;
    for (int i = 0; i < 4; ++i) {
        double x = axes[i][0], y = axes[i][1];
        double distance = (moving->x - obstacle->x) * x + (moving->y - obstacle->y) * y;
        double radius = projection_radius(moving, x, y) + projection_radius(obstacle, x, y);
        double velocity = dx * x + dy * y;
        if (velocity == 0) {
            if (fabs(distance) >= radius)
                return 0;
            continue;
        }
        double first = (-radius - distance) / velocity;
        double last = (radius - distance) / velocity;
        if (first > last) {
            double swap = first;
            first = last;
            last = swap;
        }
        if (first > enter) {
            enter = first;
            nx = velocity > 0 ? -x : x;
            ny = velocity > 0 ? -y : y;
        }
        if (last < exit)
            exit = last;
        if (enter >= exit)
            return 0;
    }
    if (enter < 0 || enter > 1 || exit <= 0)
        return 0;
    *time = enter;
    *normal_x = nx;
    *normal_y = ny;
    return 1;
}

static void
sweep_circle_face(double time, double along, double low, double high,
                  double nx, double ny, double *best, double *normal_x, double *normal_y)
{
    if (time >= 0 && time <= 1 && time < *best && along >= low && along <= high) {
        *best = time;
        *normal_x = nx;
        *normal_y = ny;
    }
}

static int
sweep_circle_rect(const WorldShape *circle, MvRect rect, double dx, double dy,
                  double *time, double *normal_x, double *normal_y)
{
    double best = INFINITY, nx = 0, ny = 0;
    double right = rect.x + rect.width, bottom = rect.y + rect.height;
    if ((dy == 0 && (circle->y == rect.y - circle->radius ||
                     circle->y == bottom + circle->radius)) ||
        (dx == 0 && (circle->x == rect.x - circle->radius ||
                     circle->x == right + circle->radius)))
        return 0;
    if (dx > 0) {
        double t = (rect.x - circle->radius - circle->x) / dx;
        sweep_circle_face(t, circle->y + t * dy, rect.y, bottom, -1, 0, &best, &nx, &ny);
    } else if (dx < 0) {
        double t = (right + circle->radius - circle->x) / dx;
        sweep_circle_face(t, circle->y + t * dy, rect.y, bottom, 1, 0, &best, &nx, &ny);
    }
    if (dy > 0) {
        double t = (rect.y - circle->radius - circle->y) / dy;
        sweep_circle_face(t, circle->x + t * dx, rect.x, right, 0, -1, &best, &nx, &ny);
    } else if (dy < 0) {
        double t = (bottom + circle->radius - circle->y) / dy;
        sweep_circle_face(t, circle->x + t * dx, rect.x, right, 0, 1, &best, &nx, &ny);
    }
    const double corners[4][2] = {{rect.x, rect.y}, {right, rect.y},
                                  {rect.x, bottom}, {right, bottom}};
    for (int i = 0; i < 4; ++i) {
        double x = circle->x - corners[i][0], y = circle->y - corners[i][1];
        double scale = fmax(circle->radius, fmax(fmax(fabs(x), fabs(y)), fmax(fabs(dx), fabs(dy))));
        double px = x / scale, py = y / scale, vx = dx / scale, vy = dy / scale;
        double radius = circle->radius / scale;
        double a = vx * vx + vy * vy;
        double b = px * vx + py * vy;
        double c = px * px + py * py - radius * radius;
        double discriminant = b * b - a * c;
        if (a == 0 || b >= 0 || discriminant <= 0)
            continue;
        double t = c / (-b + sqrt(discriminant));
        if (t < 0 || t > 1 || t >= best)
            continue;
        double hit_x = x + t * dx, hit_y = y + t * dy;
        if ((i % 2 == 0 ? hit_x > 0 : hit_x < 0) ||
            (i < 2 ? hit_y > 0 : hit_y < 0))
            continue;
        double length = hypot(hit_x, hit_y);
        if (length == 0)
            continue;
        best = t;
        nx = hit_x / length;
        ny = hit_y / length;
    }
    if (!isfinite(best))
        return 0;
    *time = best;
    *normal_x = nx;
    *normal_y = ny;
    return 1;
}

int
mv_collision_world_sweep(const MvCollisionWorld *world, MvCollisionShape shape,
                         MvCollisionTransform transform, double dx, double dy,
                         MvCollisionSweep *out)
{
    WorldShape start, end;
    if (!world || !out || !isfinite(dx) || !isfinite(dy) ||
        fabs(dx) > DBL_MAX / 16 || fabs(dy) > DBL_MAX / 16 ||
        !malvado_collision_geometry(shape, transform, &start))
        return -1;
    MvCollisionTransform destination = transform;
    destination.x += dx;
    destination.y += dy;
    if (!malvado_collision_geometry(shape, destination, &end))
        return -1;
    size_t overlapping;
    int initial = mv_collision_world_query(world, shape, transform, &overlapping);
    if (initial != 0)
        return -1;
    MvCollisionSweep result = {.fraction = 1};
    double left = fmin(start.x, end.x) - start.bound_x;
    double right = fmax(start.x, end.x) + start.bound_x;
    double top = fmin(start.y, end.y) - start.bound_y;
    double bottom = fmax(start.y, end.y) + start.bound_y;
    for (size_t i = 0; i < world->count; ++i) {
        WorldRect item = world->rects[i];
        if (item.rect.x > right)
            break;
        if (item.rect.x + item.rect.width < left || item.rect.y > bottom ||
            item.rect.y + item.rect.height < top)
            continue;
        MvCollisionShape obstacle_shape = {.kind = MV_COLLISION_RECT, .width = item.rect.width,
                                          .height = item.rect.height};
        MvCollisionTransform obstacle_transform = {item.rect.x + item.rect.width / 2,
                                                   item.rect.y + item.rect.height / 2, 0, 1};
        WorldShape obstacle;
        if (!malvado_collision_geometry(obstacle_shape, obstacle_transform, &obstacle))
            return -1;
        double time, nx, ny;
        if (shape.kind == MV_COLLISION_CIRCLE) {
            double range = fmax(fmax(fabs(dx), fabs(dy)),
                                fmax(fmax(fabs(start.x - item.rect.x), fabs(start.y - item.rect.y)),
                                     fmax(item.rect.width, item.rect.height)));
            if (range > 0 && start.radius / range < 8 * sqrt(DBL_EPSILON))
                return -1;
        }
        int hit = shape.kind == MV_COLLISION_CIRCLE ?
                  sweep_circle_rect(&start, item.rect, dx, dy, &time, &nx, &ny) :
                  sweep_rectangles(&start, &obstacle, dx, dy, &time, &nx, &ny);
        if (hit &&
            (!result.hit || time < result.fraction || (time == result.fraction && item.id < result.id))) {
            result = (MvCollisionSweep){1, item.id, time, nx, ny};
        }
    }
    *out = result;
    return 1;
}

int
mv_collision_world_move(const MvCollisionWorld *world, MvCollisionShape shape,
                        MvCollisionTransform *transform, double dx, double dy,
                        MvCollisionSweep *out)
{
    if (!transform || !out)
        return -1;
    MvCollisionSweep result;
    if (mv_collision_world_sweep(world, shape, *transform, dx, dy, &result) < 0)
        return -1;
    MvCollisionTransform position = *transform;
    for (int attempt = 0; attempt < 8; ++attempt) {
        position.x = transform->x + dx * result.fraction;
        position.y = transform->y + dy * result.fraction;
        size_t hit;
        int overlapping = mv_collision_world_query(world, shape, position, &hit);
        if (overlapping == 0) {
            *transform = position;
            *out = result;
            return 1;
        }
        if (overlapping < 0 || !result.hit || result.fraction <= 0)
            return -1;
        result.fraction = nextafter(result.fraction, 0);
    }
    return -1;
}

int
mv_collision_world_visit(const MvCollisionWorld *world,
                         MvCollisionObstacleVisitor visit, void *user)
{
    if (!world || !visit)
        return -1;
    /* The world stores at most INT_MAX rectangles; the count fits an int. */
    int offered = 0;
    for (size_t i = 0; i < world->count; ++i) {
        if (!visit(world->rects[i].id, world->rects[i].rect, user))
            break;
        ++offered;
    }
    return offered;
}
