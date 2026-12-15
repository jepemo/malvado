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

#ifndef MALVADO_COLLISION_H
#define MALVADO_COLLISION_H

#include <stddef.h>
#include "malvado/malvado.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { double x, y, width, height; } MvRect;

/* Local geometry is centered at (offset_x, offset_y). Rectangles use width
 * and height; circles use radius. The transform scales and rotates the offset
 * around the origin before translating it into world space. */
typedef enum { MV_COLLISION_CIRCLE, MV_COLLISION_RECT } MvCollisionKind;
typedef struct {
    MvCollisionKind kind;
    double width, height, radius;
    double offset_x, offset_y;
} MvCollisionShape;
typedef struct { double x, y, angle, scale; } MvCollisionTransform;

typedef struct { double x, y; } MvCollisionPoint;
typedef struct {
    int hit;
    size_t id;
    double fraction, distance, point_x, point_y, normal_x, normal_y;
} MvCollisionRayHit;
typedef struct { uint64_t type; MvProcessRef exclude; } MvCollisionFilter;

/* Return 1 for overlap, 0 for separation or tangency, and -1 for invalid
 * geometry or transform. World centers and bounding half-extents must not exceed
 * DBL_MAX / 16 in magnitude. Rotation is clockwise in screen space. */
int mv_collision_overlap(MvCollisionShape a, MvCollisionTransform transform_a,
                         MvCollisionShape b, MvCollisionTransform transform_b);
/* Test a finite segment. Return 1 on hit, 0 on miss and -1 on invalid input
 * or when the contact cannot be represented reliably.
 * Segment endpoints are included. A hit writes a fraction in [0,1], point,
 * and outward unit normal. A segment starting strictly inside reports fraction
 * 0 and zero normal. At a rectangle corner, the local X face takes priority.
 * Output is unchanged on miss or error. */
int mv_collision_raycast(MvCollisionShape shape, MvCollisionTransform transform,
                         MvCollisionPoint start, MvCollisionPoint end,
                         MvCollisionRayHit *out);
/* Return 1 when the point is inside or on the boundary, 0 when outside,
 * and -1 for invalid geometry or point coordinates. */
int mv_collision_contains(MvCollisionShape shape, MvCollisionTransform transform,
                          MvCollisionPoint point);

/* New processes derive colliders from their native primitive graph and current
 * x/y, angle and scale. No graph means no collider. Bind a copied local override
 * to use another shape with those properties; NULL restores graph selection.
 * Binding validates current selected geometry/transform before committing.
 * Fixed set below instead copies an independent shape/transform. Re-set a fixed
 * collider to move it. Clear disables all selection until bind or set.
 * Failed changes preserve the previous selection. Dead/foreign references are
 * errors. Owner-thread only, no allocation or retained pointers. */
MvResult mv_process_collider_bind(MvContext *ctx, MvProcessRef process,
                                  const MvCollisionShape *override);
MvResult mv_process_collider_set(MvContext *ctx, MvProcessRef process,
                                 MvCollisionShape shape, MvCollisionTransform transform);
MvResult mv_process_collider_clear(MvContext *ctx, MvProcessRef process);
/* Compare two live processes; self-comparison and missing colliders return 0.
 * Invalid bound source/target transforms return MV_INVALID_ARGUMENT without
 * changing output. Bound transforms refresh on queries, never on drawing. */
MvResult mv_process_collider_test(MvContext *ctx, MvProcessRef a, MvProcessRef b, int *overlap);
/* Find the first collision in creation order, or write an all-zero reference
 * if none exists. Type 0 selects all types. No allocation is performed. */
MvResult mv_process_collider_first(MvContext *ctx, MvProcessRef source, uint64_t type,
                                  MvProcessRef *out);
/* Copy up to capacity colliding process references in creation order. Type 0
 * selects all types. total receives the full count. A missing source collider
 * returns no results. Sleeping and frozen processes are included. Invalid bound
 * sources fail without changing outputs; invalid bound candidates are skipped. */
MvResult mv_process_collider_find(MvContext *ctx, MvProcessRef source, uint64_t type,
                                  MvProcessRef *out, size_t capacity, size_t *total);
/* Query explicit geometry against live process colliders. The filter's type 0
 * selects all types. A fully zero exclude reference excludes nothing; a live
 * same-context reference excludes that process. Dead same-context refs are
 * harmless; malformed or foreign refs are invalid. Return MV_OK and copy up
 * to capacity results in creation order; total is the full count. On error no
 * output or total is changed. Invalid candidates are skipped. */
MvResult mv_process_query(MvContext *ctx, MvCollisionShape shape,
                          MvCollisionTransform transform, MvCollisionFilter filter,
                          MvProcessRef *out, size_t capacity, size_t *total);
/* Raycast every eligible live process collider. Returns MV_OK on hit and
 * MV_NOT_FOUND on miss. The result is nearest, with creation order breaking
 * ties. Invalid colliders are skipped, but an unreliable contact with a valid
 * collider returns MV_INVALID_ARGUMENT. Outputs are unchanged on miss or error. */
MvResult mv_process_raycast(MvContext *ctx, MvCollisionPoint start,
                            MvCollisionPoint end, MvCollisionFilter filter,
                            MvProcessRef *process, MvCollisionRayHit *out);

/* A world owns its rectangles. IDs are one-based and follow insertion order.
 * Create returns NULL on allocation failure; destroy accepts NULL. */
typedef struct MvCollisionWorld MvCollisionWorld;
typedef struct { size_t id; MvRect rect; } MvCollisionWorldRect;
MvCollisionWorld *mv_collision_world_create(void);
void mv_collision_world_destroy(MvCollisionWorld *world);
/* Return 1 and write the ID, or 0 on invalid input, allocation failure, or
 * exhaustion of IDs or the internal mutation counter. IDs never exceed INT_MAX
 * and are never reused, even after removal.
 * On failure, the world and output are unchanged. */
int mv_collision_world_add_rect(MvCollisionWorld *world, MvRect rect, size_t *id);
/* Return 1 and write the first overlapping ID, 0 for none, or -1 on invalid
 * input. Output is unchanged when no hit or on error. */
int mv_collision_world_query(const MvCollisionWorld *world, MvCollisionShape shape,
                             MvCollisionTransform transform, size_t *id);
/* These operations return 1 for an existing ID, 0 for an absent ID, or -1
 * for an error. IDs outside [1, INT_MAX] are invalid. Get copies the rectangle
 * only on success. Update validates a complete replacement and preserves its
 * ID; an unchanged rectangle is a successful no-op. Remove is idempotent. */
int mv_collision_world_update_rect(MvCollisionWorld *world, size_t id, MvRect rect);
int mv_collision_world_remove_rect(MvCollisionWorld *world, size_t id);
int mv_collision_world_get_rect(const MvCollisionWorld *world, size_t id, MvRect *out);
/* Copy up to capacity stored rectangles in ascending stable ID order. total
 * receives the full count. A NULL buffer is allowed only at capacity zero,
 * which counts without allocating. Return MV_OK, MV_INVALID_ARGUMENT, or
 * MV_OUT_OF_MEMORY. Invalid arguments and allocation failure leave both
 * output storage and total unchanged. */
MvResult mv_collision_world_rects(const MvCollisionWorld *world, MvCollisionWorldRect *out,
                                  size_t capacity, size_t *total);
/* Copy matching IDs in ascending ID order. total is the full match count. A
 * short buffer receives a prefix. Return MV_OK, MV_INVALID_ARGUMENT, or
 * MV_OUT_OF_MEMORY. Outputs are unchanged on error. */
MvResult mv_collision_world_overlap_all(const MvCollisionWorld *world, MvCollisionShape shape,
                                        MvCollisionTransform transform, size_t *out,
                                        size_t capacity, size_t *total);
int mv_collision_world_raycast(const MvCollisionWorld *world, MvCollisionPoint start,
                               MvCollisionPoint end, MvCollisionRayHit *out);

typedef struct {
    int hit;
    size_t id;
    double fraction, normal_x, normal_y;
} MvCollisionSweep;
/* Sweep a circle or rectangle against world rectangles. Returns 1 on success, -1 on
 * invalid inputs, unsupported shapes, initial overlap, or insufficient numeric
 * precision for a circle against a candidate. On failure the
 * output is unchanged. A hit fraction is in [0,1]; without a hit it is 1. */
int mv_collision_world_sweep(const MvCollisionWorld *world, MvCollisionShape shape,
                             MvCollisionTransform transform, double dx, double dy,
                             MvCollisionSweep *out);

/* Move a shape by the permitted fraction. Return 1 on success, -1 on error.
 * The transform and result are unchanged on error. A hit fraction can be
 * reduced by a few representable steps to avoid numerical overlap. */
int mv_collision_world_move(const MvCollisionWorld *world, MvCollisionShape shape,
                            MvCollisionTransform *transform, double dx, double dy,
                            MvCollisionSweep *out);

/* Authoritative read-only obstacle visitor. visit receives each stored
 * obstacle as a copied rect with its one-based insertion ID, in the world's
 * internal ascending left-edge order. Return 0 from visit to stop the walk
 * early; any other value continues with the next obstacle. user is passed
 * through unchanged. Return the number of obstacles offered, or -1 for a
 * NULL world or visitor. The walk allocates nothing, retains no pointer and
 * does not modify the world or its query results. The callback must not
 * modify or destroy the world while the walk is in progress. */
typedef int (*MvCollisionObstacleVisitor)(size_t id, MvRect rect, void *user);
int mv_collision_world_visit(const MvCollisionWorld *world,
                              MvCollisionObstacleVisitor visit, void *user);

/* Contextual world operations use the live process x/y, angle and scale.
 * shape is borrowed for this call; NULL means no collider. Query writes a
 * one-based world ID or 0. Move atomically commits x/y and the sweep result.
 * With no shape, move applies the full displacement and returns no hit.
 * dx/dy must be finite and at most DBL_MAX/16 in magnitude. Geometry, numeric
 * limits and initial overlap follow the world operations above. Invalid input
 * returns MV_INVALID_ARGUMENT; dead processes return MV_NOT_FOUND. Failure
 * preserves position and outputs. Foreign references are invalid. Owner-thread
 * only; no allocation, callbacks, ownership transfer or process activation.
 * These calls do not change explicitly registered process colliders. */
MvResult mv_process_world_query(MvContext *ctx, MvProcessRef process,
                                const MvCollisionWorld *world,
                                const MvCollisionShape *shape, size_t *out);
MvResult mv_process_world_move(MvContext *ctx, MvProcessRef process,
                               const MvCollisionWorld *world,
                               const MvCollisionShape *shape, double dx, double dy,
                               MvCollisionSweep *out);

/* Use the process's selected collider: primitive graph, bound local override,
 * fixed registration, or disabled/absent. No collider means no query hit and
 * free movement. Bound selection follows current process properties. A fixed
 * selection queries its registered transform; selected movement translates both
 * that transform and native x/y by the permitted displacement, preserving their
 * offset. Other visual-property writes still leave fixed colliders independent.
 * Move commits process position, collider destination and result atomically.
 * Query writes a one-based ID or zero. Invalid selected geometry, numeric
 * limits, initial overlap or NULL inputs return MV_INVALID_ARGUMENT. Dead
 * processes return MV_NOT_FOUND; foreign references are invalid. Failure
 * preserves positions, selection and outputs. Same displacement limits as the
 * explicit-shape operations above. Owner-thread only; no allocation, callbacks,
 * process activation or retained world. */
MvResult mv_process_world_query_selected(MvContext *ctx, MvProcessRef process,
                                         const MvCollisionWorld *world, size_t *out);
MvResult mv_process_world_move_selected(MvContext *ctx, MvProcessRef process,
                                        const MvCollisionWorld *world,
                                        double dx, double dy, MvCollisionSweep *out);

/* Return 1 for intersection, 0 for none, or -1 for invalid input. */
int mv_rect_overlaps(MvRect a, MvRect b);
int mv_rect_contains(MvRect rect, double x, double y);

#ifdef __cplusplus
}
#endif
#endif
