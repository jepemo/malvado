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

#ifndef MALVADO_CAMERA_H
#define MALVADO_CAMERA_H

#include "malvado/malvado.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Caller-owned values, independent of Lua and graphics. A zero viewport uses
 * the full window; an explicit viewport has positive width and height. */
typedef struct { int x, y, width, height; } MvCameraViewport;
/* Powers of two keep fractional transforms exactly representable by the
 * float-based renderer. Wider scales lose useful subpixel/world precision. */
#define MV_CAMERA_MIN_ZOOM 0.0009765625 /* 1 / 1024 */
#define MV_CAMERA_MAX_ZOOM 1024.0
/* A zero zoom in a recompiled zero-initialized aggregate means the legacy
 * default 1. New cameras and the public checked setter use an explicit value. */
typedef struct { double x, y; MvCameraViewport viewport; double zoom; } MvCamera;

/* Context-owned camera identities. Main is ID 1 and cannot be closed. Explicit
 * IDs are never reused. Values own no platform resource. Context shutdown frees
 * all cameras. Closing an explicit camera is idempotent; selected processes hide
 * until reassigned. References do not retain a camera or process. */
typedef struct { MvRuntimeId runtime; uint64_t id; } MvCameraRef;
MvResult mv_camera_main(MvContext *ctx, MvCameraRef *out);
MvResult mv_camera_create(MvContext *ctx, MvCamera value, MvCameraRef *out);
MvResult mv_camera_get(MvContext *ctx, MvCameraRef camera, MvCamera *out);
MvResult mv_camera_put(MvContext *ctx, MvCameraRef camera, MvCamera value);
MvResult mv_camera_close(MvContext *ctx, MvCameraRef camera);
/* New processes use main. NULL selects main; an all-zero reference selects
 * screen space; otherwise require a live same-context camera. Get copies the
 * selection, even after explicit close. Resolve copies effective camera values
 * or returns MV_NOT_FOUND for a closed selected camera. Error outputs/state
 * are unchanged. Foreign/NULL/invalid values return MV_INVALID_ARGUMENT; ended
 * processes return MV_NOT_FOUND. Owner-thread only. Only create allocates. */
MvResult mv_process_camera_set(MvContext *ctx, MvProcessRef process, const MvCameraRef *camera);
MvResult mv_process_camera_get(MvContext *ctx, MvProcessRef process, MvCameraRef *out);
MvResult mv_process_camera_resolve(MvContext *ctx, MvProcessRef process, MvCamera *out);

/* Copied process visual descriptors. Region is screen-space, with positive
 * dimensions; NULL clears it. Scroll starts at zero and uses finite float
 * coordinates with magnitude <= FLT_MAX/16. Neither changes world coordinates,
 * colliders or scheduling. Get requires non-NULL outputs; scroll outputs must
 * be distinct; region/present storage must not overlap. Absent region leaves
 * region output unchanged and writes present=0.
 * Errors preserve outputs/state; foreign/invalid inputs are MV_INVALID_ARGUMENT,
 * dead processes are MV_NOT_FOUND. Owner-thread, no allocation or retention. */
MvResult mv_process_region_set(MvContext *ctx, MvProcessRef process, const MvCameraViewport *region);
MvResult mv_process_region_get(MvContext *ctx, MvProcessRef process, MvCameraViewport *region, int *present);
MvResult mv_process_scroll_set(MvContext *ctx, MvProcessRef process, float x, float y);
MvResult mv_process_scroll_get(MvContext *ctx, MvProcessRef process, float *x, float *y);
/* Compose selected camera, process region and optional host screen-space clip.
 * Empty intersections write a zero rectangle. Screen dimensions must be positive.
 * Offset projects world origin through selected camera and local scroll, without
 * host scroll. Apply it to drawing only. Closed cameras return MV_NOT_FOUND.
 * Errors preserve outputs; offset requires distinct non-NULL outputs.
 * Both operations require live context-bound processes. */
MvResult mv_process_view_clip(MvContext *ctx, MvProcessRef process, const MvCameraViewport *host,
                              int width, int height, MvCameraViewport *out);
MvResult mv_process_view_offset(MvContext *ctx, MvProcessRef process, double *x, double *y);

/* Initialize a camera. NULL viewport selects the full window. Coordinates must
 * be finite with magnitude <= FLT_MAX / 64; explicit viewport dimensions must
 * be positive. Return 1 on success, 0 without changing outputs on failure.
 * No allocation, retained pointers, or cleanup is required. */
int mv_camera_init(MvCamera *camera, double x, double y, const MvCameraViewport *viewport);
int mv_camera_set(MvCamera *camera, double x, double y);
int mv_camera_move(MvCamera *camera, double dx, double dy);
/* Zoom must be finite and in MV_CAMERA_MIN_ZOOM..MV_CAMERA_MAX_ZOOM. Set and
 * get are atomic; get requires a non-NULL output. Raw zoom zero reads as 1. */
int mv_camera_set_zoom(MvCamera *camera, double zoom);
int mv_camera_zoom(const MvCamera *camera, double *out);
/* Project viewport origin + (world - camera - local scroll) * zoom. The output
 * pointers must be distinct. World coordinates and inverse world outputs must
 * fit FLT_MAX / 64; screen inputs and projected outputs must fit FLT_MAX / 16.
 * Clipping is separate and failures preserve both outputs. Camera-only
 * conversions omit local scroll and do not clip. */
int mv_camera_project(const MvCamera *camera, double world_x, double world_y,
                      double scroll_x, double scroll_y, double *screen_x, double *screen_y);
int mv_camera_to_screen(const MvCamera *camera, double world_x, double world_y,
                        double *screen_x, double *screen_y);
int mv_camera_to_world(const MvCamera *camera, double screen_x, double screen_y,
                       double *world_x, double *world_y);

/* Center a target origin in the viewport, or in the supplied logical window.
 * Call from the game's existing update flow. Invalid inputs leave state intact. */
int mv_camera_center(MvCamera *camera, double target_x, double target_y,
                     int window_width, int window_height);

/* Update a caller-owned follow target after the native tick and removals.
 * target is a context-bound process reference, or all-zero for no target.
 * A live target is centered from native x/y, even when sleeping or frozen.
 * An ended target is cleared and the final camera position is preserved.
 * Return MV_OK, or MV_INVALID_ARGUMENT for NULL inputs, foreign/malformed
 * references or invalid camera/window/target geometry. Failure preserves both
 * camera and target. The context must be live on its owner thread. Nothing is
 * allocated, retained, scheduled or destroyed; copied follow references do not
 * keep processes or resources alive. An inactive target is a no-op. */
MvResult mv_camera_follow_step(MvCamera *camera, MvContext *ctx,
                               MvProcessRef *target, int window_width, int window_height);

/* Intersect viewport, optional process region and the screen. Return 1 and a
 * visible rectangle, 0 and a zero rectangle for an empty intersection, or -1
 * on invalid input without changing output. Screen dimensions must be positive.
 * A supplied region must have positive dimensions. No projection is applied. */
int mv_camera_clip(const MvCamera *camera, const MvCameraViewport *region,
                   int screen_width, int screen_height, MvCameraViewport *out);

#ifdef __cplusplus
}
#endif
#endif
