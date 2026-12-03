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

#ifndef MALVADO_COLLISION_INTERNAL_H
#define MALVADO_COLLISION_INTERNAL_H

#include "malvado/collision.h"

typedef struct {
    double x, y, half_width, half_height;
} MvCollisionBounds;

/* World-space center, local X axis, half extents, radius and AABB extents. */
typedef struct {
    MvCollisionKind kind;
    double x, y, ux, uy, hx, hy, radius, bound_x, bound_y;
} MvCollisionGeometry;

int malvado_collision_geometry(MvCollisionShape shape, MvCollisionTransform transform,
                               MvCollisionGeometry *out);
int mv_collision_bounds(MvCollisionShape shape, MvCollisionTransform transform,
                        MvCollisionBounds *bounds);

#endif
