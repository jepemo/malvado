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

#include "camera_internal.h"
#include "process_manager.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct MvCameraNode {
    struct MvCameraNode *next;
    uint64_t id;
    MvCamera value;
} MvCameraNode;

typedef struct {
    uint64_t camera_id;
    MvCameraViewport region;
    float scroll_x, scroll_y;
} MvProcessView;

struct MvProcessViewNode {
    MvProcessViewNode *next;
    MvProcessId id;
    MvProcessView view;
};

void
malvado_camera_registry_init(MvCameraRegistry *registry)
{
    *registry = (MvCameraRegistry){.main = {.zoom = 1}, .last_id = MALVADO_MAIN_CAMERA_ID};
}

void
malvado_camera_registry_destroy(MvCameraRegistry *registry)
{
    while (registry->cameras) {
        MvCameraNode *node = registry->cameras;
        registry->cameras = node->next;
        free(node);
    }
    while (registry->views) {
        MvProcessViewNode *node = registry->views;
        registry->views = node->next;
        free(node);
    }
}

static int
coordinate_valid(double value)
{
    return isfinite(value) && fabs(value) <= FLT_MAX / 64;
}

static double
camera_scale(const MvCamera *camera)
{
    return camera->zoom == 0 ? 1 : camera->zoom;
}

static int
zoom_valid(double zoom)
{
    return isfinite(zoom) && zoom >= MV_CAMERA_MIN_ZOOM && zoom <= MV_CAMERA_MAX_ZOOM;
}

static int
camera_valid(const MvCamera *camera)
{
    if (!camera || !coordinate_valid(camera->x) || !coordinate_valid(camera->y) ||
        (camera->zoom != 0 && !zoom_valid(camera->zoom)))
        return 0;
    const MvCameraViewport *view = &camera->viewport;
    return (view->width == 0 && view->height == 0 && view->x == 0 && view->y == 0) ||
           (view->width > 0 && view->height > 0);
}

static MvCameraRegistry *
camera_registry_for_ref(MvContext *ctx, MvCameraRef reference)
{
    MvRuntimeId runtime;
    if (!reference.id || mv_context_runtime_id(ctx, &runtime) != MV_OK ||
        reference.runtime.high != runtime.high || reference.runtime.low != runtime.low ||
        reference.runtime.sequence != runtime.sequence)
        return NULL;
    return malvado_process_camera_registry(ctx);
}

static MvResult
camera_value(MvContext *ctx, MvCameraRef reference, MvCamera **out)
{
    MvCameraRegistry *registry = camera_registry_for_ref(ctx, reference);
    if (!registry) return MV_INVALID_ARGUMENT;
    if (reference.id == MALVADO_MAIN_CAMERA_ID) {
        *out = &registry->main;
        return MV_OK;
    }
    for (MvCameraNode *node = registry->cameras; node; node = node->next) {
        if (node->id == reference.id) {
            *out = &node->value;
            return MV_OK;
        }
    }
    return MV_NOT_FOUND;
}

MvResult
mv_camera_main(MvContext *ctx, MvCameraRef *out)
{
    MvRuntimeId runtime;
    if (!out || !malvado_process_camera_registry(ctx) ||
        mv_context_runtime_id(ctx, &runtime) != MV_OK) return MV_INVALID_ARGUMENT;
    *out = (MvCameraRef){runtime, MALVADO_MAIN_CAMERA_ID};
    return MV_OK;
}

MvResult
mv_camera_create(MvContext *ctx, MvCamera value, MvCameraRef *out)
{
    MvRuntimeId runtime;
    if (!out || !camera_valid(&value) || mv_context_runtime_id(ctx, &runtime) != MV_OK)
        return MV_INVALID_ARGUMENT;
    if (value.zoom == 0) value.zoom = 1;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    MvCameraRegistry *registry = malvado_process_camera_registry(ctx);
    if (!registry) return MV_INVALID_ARGUMENT;
    /* UINT64_MAX is reserved for screen-space process selection. */
    if (registry->last_id == UINT64_MAX - 1) return MV_OVERFLOW;
    MvCameraNode *node = malloc(sizeof(*node));
    if (!node) return MV_OUT_OF_MEMORY;
    *node = (MvCameraNode){registry->cameras, ++registry->last_id, value};
    registry->cameras = node;
    *out = (MvCameraRef){runtime, node->id};
    return MV_OK;
}

MvResult
mv_camera_get(MvContext *ctx, MvCameraRef reference, MvCamera *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvCamera *value;
    MvResult result = camera_value(ctx, reference, &value);
    if (result == MV_OK) *out = *value;
    return result;
}

MvResult
mv_camera_put(MvContext *ctx, MvCameraRef reference, MvCamera value)
{
    if (!camera_valid(&value)) return MV_INVALID_ARGUMENT;
    if (value.zoom == 0) value.zoom = 1;
    MvCamera *destination;
    MvResult result = camera_value(ctx, reference, &destination);
    if (result == MV_OK) *destination = value;
    return result;
}

MvResult
mv_camera_close(MvContext *ctx, MvCameraRef reference)
{
    MvCameraRegistry *registry = camera_registry_for_ref(ctx, reference);
    if (!registry || reference.id == MALVADO_MAIN_CAMERA_ID) return MV_INVALID_ARGUMENT;
    if (reference.id > registry->last_id) return MV_NOT_FOUND;
    MvCameraNode **link = &registry->cameras;
    while (*link && (*link)->id != reference.id) link = &(*link)->next;
    if (*link) {
        MvCameraNode *node = *link;
        *link = node->next;
        free(node);
    }
    return MV_OK;
}

static MvProcessViewNode **
view_link(MvCameraRegistry *registry, MvProcessId id)
{
    MvProcessViewNode **link = &registry->views;
    while (*link && (*link)->id != id) link = &(*link)->next;
    return link;
}

static void
view_remove(MvProcessViewNode **link)
{
    MvProcessViewNode *node = *link;
    if (!node) return;
    *link = node->next;
    free(node);
}

void
malvado_process_view_retire(MvCameraRegistry *registry, MvProcessId id)
{
    view_remove(view_link(registry, id));
}

static int
view_is_default(MvProcessView view)
{
    return !view.camera_id && !view.region.width &&
           view.scroll_x == 0 && !signbit(view.scroll_x) &&
           view.scroll_y == 0 && !signbit(view.scroll_y);
}

static MvResult
view_camera_id(MvContext *ctx, const MvCameraRef *camera, uint64_t *id)
{
    *id = 0;
    if (!camera) return MV_OK;
    if (!camera->id && !camera->runtime.high && !camera->runtime.low && !camera->runtime.sequence) {
        *id = UINT64_MAX;
        return MV_OK;
    }
    MvCamera *value;
    MvResult result = camera_value(ctx, *camera, &value);
    if (result == MV_OK && camera->id != MALVADO_MAIN_CAMERA_ID) *id = camera->id;
    return result;
}

static int
region_valid(const MvCameraViewport *region)
{
    return !region || (region->width > 0 && region->height > 0);
}

static int
scroll_valid(float x, float y)
{
    return isfinite(x) && isfinite(y) && fabsf(x) <= FLT_MAX / 16 && fabsf(y) <= FLT_MAX / 16;
}

static MvProcessViewNode *
view_create(MvProcessView view)
{
    MvProcessViewNode *node = malloc(sizeof(*node));
    if (node) *node = (MvProcessViewNode){.view = view};
    return node;
}

MvResult
malvado_process_view_prepare(MvContext *ctx, const MvCameraRef *camera,
                             const MvCameraViewport *region, float x, float y,
                             MvProcessViewNode **out)
{
    if (!malvado_process_camera_registry(ctx) || !region_valid(region) || !scroll_valid(x, y))
        return MV_INVALID_ARGUMENT;
    MvProcessView view = {.scroll_x = x, .scroll_y = y};
    MvResult result = view_camera_id(ctx, camera, &view.camera_id);
    if (result != MV_OK) return result;
    if (region) view.region = *region;
    if (view_is_default(view)) {
        *out = NULL;
        return MV_OK;
    }
    MvProcessViewNode *node = view_create(view);
    if (!node) return MV_OUT_OF_MEMORY;
    *out = node;
    return MV_OK;
}

void
malvado_process_view_install(MvContext *ctx, MvProcessId id, MvProcessViewNode *node)
{
    if (!node) return;
    MvCameraRegistry *registry = malvado_process_camera_registry(ctx);
    node->id = id;
    node->next = registry->views;
    registry->views = node;
}

void
malvado_process_view_discard(MvProcessViewNode *node)
{
    free(node);
}

static MvResult
live_view_link(MvContext *ctx, MvProcessRef reference, MvProcessViewNode ***out)
{
    MvProcessId id;
    MvResult result = malvado_process_resolve_live(ctx, reference, &id);
    if (result == MV_OK) {
        MvCameraRegistry *registry = malvado_process_camera_registry(ctx);
        if (!registry) return MV_INVALID_ARGUMENT;
        *out = view_link(registry, id);
    }
    return result;
}

static MvProcessView
view_read(const MvProcessViewNode *node)
{
    return node ? node->view : (MvProcessView){0};
}

static MvResult
view_store(MvContext *ctx, MvProcessId id, MvProcessViewNode **link, MvProcessView view)
{
    if (view_is_default(view)) view_remove(link);
    else if (*link) (*link)->view = view;
    else {
        MvProcessViewNode *node = view_create(view);
        if (!node) return MV_OUT_OF_MEMORY;
        malvado_process_view_install(ctx, id, node);
    }
    return MV_OK;
}

MvResult
mv_process_camera_set(MvContext *ctx, MvProcessRef reference, const MvCameraRef *camera)
{
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    result = view_camera_id(ctx, camera, &view.camera_id);
    return result == MV_OK ? view_store(ctx, reference.id, link, view) : result;
}

static MvCameraRef
view_camera_ref(MvProcessRef reference, MvProcessView view)
{
    if (view.camera_id == UINT64_MAX) return (MvCameraRef){0};
    return (MvCameraRef){reference.runtime, view.camera_id ? view.camera_id : MALVADO_MAIN_CAMERA_ID};
}

MvResult
mv_process_camera_get(MvContext *ctx, MvProcessRef reference, MvCameraRef *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result == MV_OK) *out = view_camera_ref(reference, view_read(*link));
    return result;
}

static MvResult
view_camera_resolve(MvContext *ctx, MvProcessRef reference, MvProcessView view, MvCamera *out)
{
    MvCameraRef camera = view_camera_ref(reference, view);
    if (!camera.id) { *out = (MvCamera){0}; return MV_OK; }
    return mv_camera_get(ctx, camera, out);
}

MvResult
mv_process_camera_resolve(MvContext *ctx, MvProcessRef reference, MvCamera *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    return result == MV_OK ? view_camera_resolve(ctx, reference, view_read(*link), out) : result;
}

MvResult
mv_process_region_set(MvContext *ctx, MvProcessRef reference, const MvCameraViewport *region)
{
    if (!region_valid(region)) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    view.region = region ? *region : (MvCameraViewport){0};
    return view_store(ctx, reference.id, link, view);
}

MvResult
mv_process_region_get(MvContext *ctx, MvProcessRef reference, MvCameraViewport *region, int *present)
{
    if (!region || !present || present == &region->x || present == &region->y ||
        present == &region->width || present == &region->height) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    *present = view.region.width != 0;
    if (*present) *region = view.region;
    return MV_OK;
}

MvResult
mv_process_scroll_set(MvContext *ctx, MvProcessRef reference, float x, float y)
{
    if (!scroll_valid(x, y)) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    view.scroll_x = x;
    view.scroll_y = y;
    return view_store(ctx, reference.id, link, view);
}

MvResult
mv_process_scroll_get(MvContext *ctx, MvProcessRef reference, float *x, float *y)
{
    if (!x || !y || x == y) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    *x = view.scroll_x;
    *y = view.scroll_y;
    return MV_OK;
}

MvResult
mv_process_view_clip(MvContext *ctx, MvProcessRef reference, const MvCameraViewport *host,
                     int width, int height, MvCameraViewport *out)
{
    if (!out || width <= 0 || height <= 0 || !region_valid(host)) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    MvCamera camera;
    result = view_camera_resolve(ctx, reference, view, &camera);
    if (result != MV_OK) return result;
    MvCameraViewport clipped;
    int visible = mv_camera_clip(&camera, view.region.width ? &view.region : NULL, width, height, &clipped);
    if (visible < 0) return MV_INVALID_ARGUMENT;
    if (visible && host) {
        MvCamera intersection = {.viewport = clipped};
        if (mv_camera_clip(&intersection, host, width, height, &clipped) < 0)
            return MV_INVALID_ARGUMENT;
    }
    *out = clipped;
    return MV_OK;
}

MvResult
mv_process_view_offset(MvContext *ctx, MvProcessRef reference, double *x, double *y)
{
    if (!x || !y || x == y) return MV_INVALID_ARGUMENT;
    MvProcessViewNode **link;
    MvResult result = live_view_link(ctx, reference, &link);
    if (result != MV_OK) return result;
    MvProcessView view = view_read(*link);
    MvCamera camera;
    result = view_camera_resolve(ctx, reference, view, &camera);
    if (result != MV_OK) return result;
    return mv_camera_project(&camera, 0, 0, view.scroll_x, view.scroll_y, x, y) ? MV_OK : MV_INVALID_ARGUMENT;
}

int
mv_camera_init(MvCamera *camera, double x, double y, const MvCameraViewport *viewport)
{
    MvCamera value = {.x = x, .y = y, .zoom = 1};
    if (viewport) {
        if (viewport->width <= 0 || viewport->height <= 0)
            return 0;
        value.viewport = *viewport;
    }
    if (!camera || !camera_valid(&value))
        return 0;
    *camera = value;
    return 1;
}

int
mv_camera_set(MvCamera *camera, double x, double y)
{
    if (!camera_valid(camera) || !coordinate_valid(x) || !coordinate_valid(y))
        return 0;
    camera->x = x;
    camera->y = y;
    return 1;
}

int
mv_camera_move(MvCamera *camera, double dx, double dy)
{
    if (!camera_valid(camera) || !coordinate_valid(dx) || !coordinate_valid(dy))
        return 0;
    return mv_camera_set(camera, camera->x + dx, camera->y + dy);
}

int
mv_camera_set_zoom(MvCamera *camera, double zoom)
{
    if (!camera_valid(camera) || !zoom_valid(zoom)) return 0;
    camera->zoom = zoom;
    return 1;
}

int
mv_camera_zoom(const MvCamera *camera, double *out)
{
    if (!camera_valid(camera) || !out) return 0;
    *out = camera_scale(camera);
    return 1;
}

int
mv_camera_project(const MvCamera *camera, double world_x, double world_y,
                  double scroll_x, double scroll_y, double *screen_x, double *screen_y)
{
    if (!camera_valid(camera) || !screen_x || !screen_y || screen_x == screen_y ||
        !coordinate_valid(world_x) || !coordinate_valid(world_y) ||
        !isfinite(scroll_x) || !isfinite(scroll_y) ||
        fabs(scroll_x) > FLT_MAX / 16 || fabs(scroll_y) > FLT_MAX / 16)
        return 0;
    double zoom = camera_scale(camera);
    double residual_x, residual_y;
    double center_x = malvado_camera_center(camera->x, scroll_x, &residual_x);
    double center_y = malvado_camera_center(camera->y, scroll_y, &residual_y);
    double x = ((world_x - center_x) - residual_x) * zoom + camera->viewport.x;
    double y = ((world_y - center_y) - residual_y) * zoom + camera->viewport.y;
    if (!isfinite(x) || !isfinite(y) || fabs(x) > FLT_MAX / 16 || fabs(y) > FLT_MAX / 16)
        return 0;
    *screen_x = x;
    *screen_y = y;
    return 1;
}

int
mv_camera_to_screen(const MvCamera *camera, double world_x, double world_y,
                    double *screen_x, double *screen_y)
{
    return mv_camera_project(camera, world_x, world_y, 0, 0, screen_x, screen_y);
}

int
mv_camera_to_world(const MvCamera *camera, double screen_x, double screen_y,
                   double *world_x, double *world_y)
{
    if (!camera_valid(camera) || !world_x || !world_y || world_x == world_y ||
        !isfinite(screen_x) || !isfinite(screen_y) ||
        fabs(screen_x) > FLT_MAX / 16 || fabs(screen_y) > FLT_MAX / 16)
        return 0;
    double zoom = camera_scale(camera);
    double x = camera->x + (screen_x - camera->viewport.x) / zoom;
    double y = camera->y + (screen_y - camera->viewport.y) / zoom;
    if (!coordinate_valid(x) || !coordinate_valid(y)) return 0;
    *world_x = x;
    *world_y = y;
    return 1;
}

int
mv_camera_center(MvCamera *camera, double target_x, double target_y,
                 int window_width, int window_height)
{
    if (!camera_valid(camera) || !coordinate_valid(target_x) || !coordinate_valid(target_y) ||
        window_width <= 0 || window_height <= 0)
        return 0;
    int width = camera->viewport.width ? camera->viewport.width : window_width;
    int height = camera->viewport.height ? camera->viewport.height : window_height;
    double zoom = camera_scale(camera);
    return mv_camera_set(camera, target_x - width / (2.0 * zoom),
                         target_y - height / (2.0 * zoom));
}


MvResult
mv_camera_follow_step(MvCamera *camera, MvContext *ctx, MvProcessRef *target,
                      int window_width, int window_height)
{
    if (!camera_valid(camera) || !ctx || !target || window_width <= 0 || window_height <= 0)
        return MV_INVALID_ARGUMENT;
    if (!target->id) {
        if (target->runtime.high || target->runtime.low || target->runtime.sequence)
            return MV_INVALID_ARGUMENT;
        return MV_OK;
    }
    double x, y;
    MvResult result = mv_process_position(ctx, *target, &x, &y);
    if (result == MV_NOT_FOUND) {
        *target = (MvProcessRef){0};
        return MV_OK;
    }
    if (result != MV_OK)
        return result;
    if (!mv_camera_center(camera, x, y, window_width, window_height))
        return MV_INVALID_ARGUMENT;
    return MV_OK;
}

int
mv_camera_clip(const MvCamera *camera, const MvCameraViewport *region,
               int screen_width, int screen_height, MvCameraViewport *out)
{
    if (!camera_valid(camera) || !out || screen_width <= 0 || screen_height <= 0 ||
        (region && (region->width <= 0 || region->height <= 0)))
        return -1;
    int64_t left = 0, top = 0, right = screen_width, bottom = screen_height;
    const MvCameraViewport *clips[] = {&camera->viewport, region};
    for (size_t i = 0; i < 2; ++i) {
        const MvCameraViewport *clip = clips[i];
        if (!clip || !clip->width) continue;
        if (left < clip->x) left = clip->x;
        if (top < clip->y) top = clip->y;
        int64_t clip_right = (int64_t)clip->x + clip->width;
        int64_t clip_bottom = (int64_t)clip->y + clip->height;
        if (right > clip_right) right = clip_right;
        if (bottom > clip_bottom) bottom = clip_bottom;
    }
    *out = (MvCameraViewport){0};
    if (right <= left || bottom <= top) return 0;
    *out = (MvCameraViewport){(int)left, (int)top, (int)(right - left), (int)(bottom - top)};
    return 1;
}
