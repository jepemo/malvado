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
#include <math.h>
#include <stdlib.h>
#include "../core/process.h"
#include "../core/process_graphics.h"
#include "malvado/platform.h"
#include "render_internal.h"

/* Implemented by the selected image backend. */
int malvado_image_indexed_palette_size(const MvImage *image, size_t *out);
MvResult malvado_image_palette_lease(MvImage *image, MvPalette *palette, int acquire);

int
mv_image_region_valid(const MvImage *image, MvImageRegion region, MvImageTransform transform)
{
    int width = mv_image_width(image);
    int height = mv_image_height(image);
    if (!image || region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x >= width || region.y >= height ||
        region.width > width - region.x || region.height > height - region.y)
        return 0;
    if (!isfinite(transform.x) || !isfinite(transform.y) ||
        fabs(transform.x) > FLT_MAX / 16 || fabs(transform.y) > FLT_MAX / 16 ||
        !isfinite(transform.pivot_x) || !isfinite(transform.pivot_y) ||
        !isfinite(transform.scale) || !isfinite(transform.rotation) || transform.scale <= 0)
        return 0;
    return isfinite(region.width * transform.scale) &&
           isfinite(region.height * transform.scale) &&
           isfinite(transform.pivot_x * transform.scale) &&
           isfinite(transform.pivot_y * transform.scale);
}

typedef struct {
    MvImageGraphic graphic;
    void *owner;
    MvResourceDestroy release;
    size_t count;
    MvCollisionShape shape;
    MvPalette *palette;
    int whole, dynamic_center;
    MvImageGraphic frames[];
} OwnedImageGraph;

static MvImage *
graph_image_at(OwnedImageGraph *graph, size_t index)
{
    return graph->count ? graph->frames[index].image : graph->graphic.image;
}

static void
graph_palette_leases(OwnedImageGraph *graph, MvPalette *palette, int acquire, size_t count)
{
    for (size_t i=0;i<count;++i)
        (void)malvado_image_palette_lease(graph_image_at(graph,i),palette,acquire);
}

static void
release_image_graph(void *data)
{
    OwnedImageGraph *graph = data;
    if (graph->palette) graph_palette_leases(graph,graph->palette,0,graph->count ? graph->count : 1);
    if (graph->count) {
        for (size_t i = 0; i < graph->count; ++i) mv_image_destroy(graph->frames[i].image);
    } else mv_image_destroy(graph->graphic.image);
    if (graph->palette) mv_palette_release(graph->palette);
    /* Release the lifetime owner after the final native texture use. */
    if (graph->release) graph->release(graph->owner);
    free(graph);
}

static MvResult
process_image_set(MvContext *ctx, MvProcessRef process, MvImageGraphic graphic,
                  void *owner, MvResourceDestroy release, int whole, int dynamic_center)
{
    if ((owner != NULL) != (release != NULL)) return MV_INVALID_ARGUMENT;
    void *previous;
    MvResult result = malvado_process_visual_get(ctx, process, &previous);
    if (result != MV_OK) return result;
    MvCollisionShape shape;
    MvImageTransform transform = {0, 0, (float)graphic.pivot_x, (float)graphic.pivot_y, 1, 0};
    if (!mv_image_region_valid(graphic.image, graphic.region, transform) ||
        !mv_graphic_sprite(graphic.region.width, graphic.region.height,
                           graphic.pivot_x, graphic.pivot_y, &shape))
        return MV_INVALID_ARGUMENT;
    OwnedImageGraph *owned = malloc(sizeof(*owned));
    if (!owned) return MV_OUT_OF_MEMORY;
    if (!mv_image_retain(graphic.image)) { free(owned); return MV_OVERFLOW; }
    *owned = (OwnedImageGraph){.graphic = graphic, .owner = owner, .release = release,
        .whole = whole, .dynamic_center = dynamic_center};
    result = malvado_process_visual_set(ctx, process, shape, owned, release_image_graph);
    if (result != MV_OK) {
        /* A failed assignment does not take the lifetime owner. */
        mv_image_destroy(graphic.image);
        free(owned);
    }
    return result;
}

MvResult
mv_process_image_set_owned(MvContext *ctx, MvProcessRef process, MvImageGraphic graphic,
                           void *owner, MvResourceDestroy release)
{
    return process_image_set(ctx, process, graphic, owner, release, 0, 0);
}

MvResult
malvado_process_image_set_reloadable(MvContext *ctx, MvProcessRef process,
                                     MvImageGraphic graphic, int dynamic_center)
{
    return process_image_set(ctx, process, graphic, NULL, NULL, 1, dynamic_center != 0);
}

MvResult
mv_process_image_set(MvContext *ctx, MvProcessRef process, MvImageGraphic graphic)
{
    return mv_process_image_set_owned(ctx, process, graphic, NULL, NULL);
}

MvResult
mv_process_image_get(MvContext *ctx, MvProcessRef process, MvImageGraphic *out, int *present)
{
    if (!out || !present) return MV_INVALID_ARGUMENT;
    void *data;
    MvResult result = malvado_process_visual_get(ctx, process, &data);
    if (result != MV_OK) return result;
    if (data) *out = ((OwnedImageGraph *)data)->graphic;
    *present = data != NULL;
    return MV_OK;
}

int
malvado_process_image_reload_dynamic(MvContext *ctx, MvProcessRef process, int *dynamic_center)
{
    if (!dynamic_center) return 0;
    void *data;
    if (malvado_process_visual_get(ctx, process, &data) != MV_OK || !data) return 0;
    *dynamic_center = ((OwnedImageGraph *)data)->dynamic_center;
    return 1;
}

/* Validate every descriptor before changing any graph. Whole-image descriptors
 * follow accepted dimensions; explicit regions remain fixed when still valid. */
const char *
malvado_image_graph_reload(void *data, MvImage *image, int old_width, int old_height,
                           int width, int height, MvCollisionShape *shape, int apply)
{
    OwnedImageGraph *graph = data;
    (void)old_width;
    (void)old_height;
    if (graph->count) {
        for (size_t i = 0; i < graph->count; ++i)
            if (graph->frames[i].image == image)
                return "image animations are not supported by live image reload";
        return NULL;
    }
    MvImageGraphic *graphic = &graph->graphic;
    if (graphic->image != image) return NULL;
    int whole = graph->whole;
    if (!whole && (graphic->region.x < 0 || graphic->region.y < 0 ||
        graphic->region.x >= width || graphic->region.y >= height ||
        graphic->region.width > width - graphic->region.x ||
        graphic->region.height > height - graphic->region.y))
        return "an explicit image region is outside the replacement dimensions";
    MvImageGraphic candidate = *graphic;
    if (whole) {
        candidate.region.width = width;
        candidate.region.height = height;
    }
    if (graph->dynamic_center && whole) {
        candidate.pivot_x = width / 2.0;
        candidate.pivot_y = height / 2.0;
    }
    MvCollisionShape candidate_shape;
    if (!mv_graphic_sprite(candidate.region.width, candidate.region.height,
                           candidate.pivot_x, candidate.pivot_y, &candidate_shape))
        return "replacement image geometry is invalid";
    if (apply) {
        *graphic = candidate;
        *shape = candidate_shape;
    }
    return NULL;
}

MvResult
mv_process_image_palette_set(MvContext *ctx, MvProcessRef process, MvPalette *palette)
{
    void *data;
    MvResult result = malvado_process_visual_get(ctx, process, &data);
    if (result != MV_OK) return result;
    /* Clearing an override is valid for any live process with no image graph. */
    if (!data) return palette ? MV_INVALID_ARGUMENT : MV_OK;
    OwnedImageGraph *graph = data;
    if (graph->palette == palette) return MV_OK;
    if (palette) {
        size_t image_size, palette_size;
        if (!malvado_image_indexed_palette_size(graph->graphic.image, &image_size) ||
            mv_palette_size(palette, &palette_size) != MV_OK || image_size != palette_size)
            return MV_INVALID_ARGUMENT;
        for (size_t i = 0; i < graph->count; ++i) {
            size_t frame_size;
            if (!malvado_image_indexed_palette_size(graph->frames[i].image, &frame_size) ||
                frame_size != palette_size) return MV_INVALID_ARGUMENT;
        }
        size_t count=graph->count ? graph->count : 1;
        size_t acquired=0;
        for (;acquired<count;++acquired) {
            result=malvado_image_palette_lease(graph_image_at(graph,acquired),palette,1);
            if (result!=MV_OK) {
                graph_palette_leases(graph,palette,0,acquired);
                return result;
            }
        }
        result = mv_palette_retain(palette);
        if (result != MV_OK) {
            graph_palette_leases(graph,palette,0,acquired);
            return result;
        }
    }
    MvPalette *old = graph->palette;
    graph->palette = palette;
    if (old) {
        graph_palette_leases(graph,old,0,graph->count ? graph->count : 1);
        mv_palette_release(old);
    }
    return MV_OK;
}

MvResult
mv_process_image_palette_get(MvContext *ctx, MvProcessRef process, MvPalette **out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    void *data;
    MvResult result = malvado_process_visual_get(ctx, process, &data);
    if (result != MV_OK) return result;
    *out = data ? ((OwnedImageGraph *)data)->palette : NULL;
    return MV_OK;
}

static int
select_image_frame(void *data, size_t index, MvCollisionShape *shape)
{
    OwnedImageGraph *graph = data;
    if (index >= graph->count) return 0;
    MvImageGraphic frame = graph->frames[index];
    *shape = graph->shape;
    graph->graphic = frame;
    return 1;
}

MvResult
mv_process_image_animation_bind_owned(MvContext *ctx, MvProcessRef process,
    MvAnimation *definition, const MvImageGraphic *frames, size_t count,
    unsigned tick_rate, void *owner, MvResourceDestroy release)
{
    if ((owner != NULL) != (release != NULL) || !definition || !frames || !count ||
        count != mv_animation_count(definition) || !tick_rate || tick_rate > 1000000)
        return MV_INVALID_ARGUMENT;
    void *previous;
    MvResult result = malvado_process_visual_get(ctx, process, &previous);
    if (result != MV_OK) return result;
    double left = 0, top = 0, right = 0, bottom = 0;
    for (size_t i = 0; i < count; ++i) {
        MvImageGraphic frame = frames[i];
        MvCollisionShape shape;
        MvImageTransform transform = {0,0,(float)frame.pivot_x,(float)frame.pivot_y,1,0};
        if (!mv_image_region_valid(frame.image, frame.region, transform) ||
            !mv_graphic_sprite(frame.region.width, frame.region.height, frame.pivot_x, frame.pivot_y, &shape))
            return MV_INVALID_ARGUMENT;
        double x = -frame.pivot_x, y = -frame.pivot_y;
        double end_x = frame.region.width - frame.pivot_x;
        double end_y = frame.region.height - frame.pivot_y;
        if (!i || x < left) left = x;
        if (!i || y < top) top = y;
        if (!i || end_x > right) right = end_x;
        if (!i || end_y > bottom) bottom = end_y;
    }
    OwnedImageGraph *owned = calloc(1, sizeof(*owned) + count * sizeof(*owned->frames));
    if (!owned) return MV_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; ++i) {
        if (!mv_image_retain(frames[i].image)) {
            for (size_t j = 0; j < i; ++j) mv_image_destroy(owned->frames[j].image);
            free(owned);
            return MV_OVERFLOW;
        }
        owned->frames[i] = frames[i];
    }
    owned->shape = (MvCollisionShape){.kind = MV_COLLISION_RECT,
        .width = right - left, .height = bottom - top,
        .offset_x = (right + left) / 2, .offset_y = (bottom + top) / 2};
    owned->count = count;
    owned->owner = owner;
    owned->release = release;
    result = malvado_process_visual_animation_set(ctx, process, definition, tick_rate,
        owned, release_image_graph, select_image_frame);
    if (result != MV_OK) {
        owned->release = NULL;
        release_image_graph(owned);
    }
    return result;
}

MvResult
mv_process_image_animation_set_owned(MvContext *ctx, MvProcessRef process,
    const MvImageAnimationFrame *frames, size_t count, int loop, unsigned tick_rate,
    void *owner, MvResourceDestroy release)
{
    if ((owner != NULL) != (release != NULL) || !frames || !count || count > 8192 ||
        (loop != 0 && loop != 1) || !tick_rate || tick_rate > 1000000)
        return MV_INVALID_ARGUMENT;
    void *previous;
    MvResult result = malvado_process_visual_get(ctx, process, &previous);
    if (result != MV_OK) return result;
    for (size_t i = 0; i < count; ++i)
        if (!frames[i].duration_us || frames[i].duration_us > 3600000000ULL)
            return MV_INVALID_ARGUMENT;
    MvAnimationFrame *timing = malloc(count * sizeof(*timing));
    MvImageGraphic *graphics = malloc(count * sizeof(*graphics));
    if (!timing || !graphics) {
        free(timing);
        free(graphics);
        return MV_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < count; ++i) {
        timing[i] = (MvAnimationFrame){(int)i + 1, frames[i].duration_us};
        graphics[i] = frames[i].graphic;
    }
    MvAnimation *animation = mv_animation_create(timing, count, loop);
    free(timing);
    if (!animation) {
        free(graphics);
        return MV_OUT_OF_MEMORY;
    }
    result = mv_process_image_animation_bind_owned(ctx, process, animation, graphics,
        count, tick_rate, owner, release);
    free(graphics);
    mv_animation_destroy(animation);
    return result;
}

MvResult
mv_process_image_animation_set(MvContext *ctx, MvProcessRef process,
    const MvImageAnimationFrame *frames, size_t count, int loop, unsigned tick_rate)
{
    return mv_process_image_animation_set_owned(ctx, process, frames, count, loop, tick_rate, NULL, NULL);
}


typedef struct ImageCommand {
    MvImage *image;
    MvImageRegion region;
    MvImageTransform transform;
    void *owner;
    MvResourceDestroy release;
    MvContext *ctx;
    int whole, dynamic_center;
    struct ImageCommand *next_reload;
    struct ImageCommand **previous_reload;
} ImageCommand;

/* Weak index of Lua image commands. Commands own themselves and unlink
 * on process/command/context cleanup; this index never pins an image/context. */
static ImageCommand *reload_commands;
static int reload_tracking;

void
malvado_image_reload_tracking(int enabled)
{
    reload_tracking = enabled != 0;
}

int
malvado_image_reload_tracking_enabled(void)
{
    return reload_tracking;
}

static int
draw_image_command(const void *data)
{
    const ImageCommand *command = data;
    return mv_image_draw_region(command->image, command->region, command->transform);
}

static void
release_image_command(void *data)
{
    ImageCommand *command = data;
    if (command->previous_reload) {
        *command->previous_reload = command->next_reload;
        if (command->next_reload)
            command->next_reload->previous_reload = command->previous_reload;
    }
    mv_image_destroy(command->image);
    if (command->release) command->release(command->owner);
    free(command);
}

static MvResult
process_draw_image(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform,
    void *owner, MvResourceDestroy release, int whole, int dynamic_center)
{
    if ((owner != NULL) != (release != NULL) || !mv_image_region_valid(image, region, transform))
        return MV_INVALID_ARGUMENT;
    size_t count;
    MvResult result = mv_process_draw_count(ctx, process, &count);
    if (result != MV_OK) return result;
    ImageCommand *command = malloc(sizeof(*command));
    if (!command) return MV_OUT_OF_MEMORY;
    if (!mv_image_retain(image)) { free(command); return MV_OVERFLOW; }
    *command = (ImageCommand){.image = image, .region = region, .transform = transform,
        .owner = owner, .release = release, .ctx = reload_tracking ? ctx : NULL,
        .whole = whole, .dynamic_center = dynamic_center};
    if (command->ctx) {
        command->next_reload = reload_commands;
        command->previous_reload = &reload_commands;
        if (reload_commands)
            reload_commands->previous_reload = &command->next_reload;
        reload_commands = command;
    }
    result = malvado_process_draw_owned(ctx, process, (MvStoredDraw){
        .kind = MV_STORED_CUSTOM, .data = command,
        .destroy = release_image_command, .draw = draw_image_command});
    if (result != MV_OK) {
        command->release = NULL;
        release_image_command(command);
    }
    return result;
}

MvResult
mv_process_draw_image_region_owned(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform,
    void *owner, MvResourceDestroy release)
{
    return process_draw_image(ctx, process, image, region, transform, owner, release, 0, 0);
}

MvResult
malvado_process_draw_image_reloadable(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform,
    int whole, int dynamic_center)
{
    return process_draw_image(ctx, process, image, region, transform, NULL, NULL,
        whole != 0, dynamic_center != 0);
}

const char *
malvado_image_commands_reload(MvContext *ctx, MvImage *image,
    int old_width, int old_height, int width, int height, int apply)
{
    (void)old_width;
    (void)old_height;
    for (ImageCommand *command = reload_commands; command; command = command->next_reload) {
        if (command->ctx != ctx || command->image != image) continue;
        if (!apply) {
            if (!command->whole &&
                (command->region.x < 0 || command->region.y < 0 ||
                 command->region.x >= width || command->region.y >= height ||
                 command->region.width > width - command->region.x ||
                 command->region.height > height - command->region.y))
                return "an explicit retained draw region is outside the replacement dimensions";
            continue;
        }
        if (command->whole) {
            command->region.width = width;
            command->region.height = height;
        }
        if (command->whole && command->dynamic_center) {
            command->transform.pivot_x = width / 2.0f;
            command->transform.pivot_y = height / 2.0f;
        }
    }
    return NULL;
}

typedef struct {
    MvContext *ctx;
    MvImage *image;
    int old_width, old_height, width, height, apply;
} ImageReloadConsumers;

static const char *
visit_image_graph(void *data, MvCollisionShape *shape, void *user)
{
    ImageReloadConsumers *reload = user;
    return malvado_image_graph_reload(data, reload->image, reload->old_width,
        reload->old_height, reload->width, reload->height, shape, reload->apply);
}

const char *
malvado_image_consumers_reload(MvContext *ctx, MvImage *image,
    int old_width, int old_height, int width, int height, int apply)
{
    ImageReloadConsumers reload = {ctx, image, old_width, old_height, width, height, apply};
    const char *error = malvado_graphics_visual_visit(ctx, visit_image_graph, &reload);
    if (error) return error;
    return malvado_image_commands_reload(ctx, image, old_width, old_height,
        width, height, apply);
}

MvResult
mv_process_draw_image_region(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform)
{
    return mv_process_draw_image_region_owned(ctx, process, image, region, transform, NULL, NULL);
}
