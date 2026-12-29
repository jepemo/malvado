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
#ifndef MALVADO_CAMERA_INTERNAL_H
#define MALVADO_CAMERA_INTERNAL_H

#include <math.h>
#include "malvado/camera.h"

enum { MALVADO_MAIN_CAMERA_ID = 1 };

/* Exact sum as a rounded center and its residual. Subtract the larger
 * operand first to preserve the smaller term beyond the center's precision. */
static inline double
malvado_camera_center(double camera, double scroll, double *residual)
{
    double center = camera + scroll;
    *residual = fabs(camera) >= fabs(scroll)
        ? scroll - (center - camera)
        : camera - (center - scroll);
    return center;
}

typedef struct MvProcessViewNode MvProcessViewNode;

/* Embedded in the standard composition for the lifetime of the context. */
typedef struct MvCameraRegistry {
    MvCamera main;
    struct MvCameraNode *cameras;
    MvProcessViewNode *views;
    uint64_t last_id;
} MvCameraRegistry;

MvCameraRegistry *malvado_process_camera_registry(MvContext *ctx);
void malvado_camera_registry_init(MvCameraRegistry *registry);
void malvado_camera_registry_destroy(MvCameraRegistry *registry);
void malvado_process_view_retire(MvCameraRegistry *registry, MvProcessId id);

/* Prepare an optional detached node. Install it once for a newly spawned ID,
 * or discard it if spawn fails. Neither operation allocates. */
MvResult malvado_process_view_prepare(MvContext *ctx, const MvCameraRef *camera,
                                      const MvCameraViewport *region, float x, float y,
                                      MvProcessViewNode **out);
void malvado_process_view_install(MvContext *ctx, MvProcessId id, MvProcessViewNode *node);
void malvado_process_view_discard(MvProcessViewNode *node);

#endif
