/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | |  _ \ / _  |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_| \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "process_graphics.h"
#include "process.h"
#include "animation_internal.h"
#include "collision_internal.h"
#include "malvado/graphic.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    COLLIDER_GRAPH,
    COLLIDER_FIXED,
    COLLIDER_DISABLED,
    COLLIDER_LOCAL
} ColliderMode;

typedef struct {
    void *data;
    MvResourceDestroy destroy;
    MvVisualSample sample;
} Visual;

typedef struct {
    MvProcessId id;
    int has_graphic;
    MvGraphic graphic;
    Visual visual;
    MvAnimation *animation;
    MvAnimationState clock;
    unsigned rate;
    uint64_t assigned_tick;
    ColliderMode collider_mode;
    MvCollisionShape collider;
    MvCollisionTransform fixed_transform;
} GraphicsState;

struct MvProcessGraphics {
    /* The sorted index can move without moving the nodes. */
    GraphicsState **nodes;
    size_t count, capacity;
};

static size_t
lower_bound(const MvProcessGraphics *service, MvProcessId id)
{
    size_t lo = 0, hi = service->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (service->nodes[mid]->id < id) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static GraphicsState *
lookup(const MvProcessGraphics *service, MvProcessId id)
{
    if (!service) return NULL;
    size_t index = lower_bound(service, id);
    return index < service->count && service->nodes[index]->id == id ?
        service->nodes[index] : NULL;
}

static MvResult
ensure_state(MvContext *ctx, MvProcessId id, GraphicsState **out)
{
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    if (!*slot) {
        *slot = calloc(1, sizeof(**slot));
        if (!*slot) return MV_OUT_OF_MEMORY;
    }
    MvProcessGraphics *service = *slot;
    size_t index = lower_bound(service, id);
    if (index < service->count && service->nodes[index]->id == id) {
        *out = service->nodes[index];
        return MV_OK;
    }
    if (service->count == service->capacity) {
        if (service->capacity > SIZE_MAX / 2 / sizeof(*service->nodes)) return MV_OVERFLOW;
        size_t capacity = service->capacity ? service->capacity * 2 : 16;
        GraphicsState **nodes = realloc(service->nodes, capacity * sizeof(*nodes));
        if (!nodes) return MV_OUT_OF_MEMORY;
        service->nodes = nodes;
        service->capacity = capacity;
    }
    GraphicsState *state = calloc(1, sizeof(*state));
    if (!state) return MV_OUT_OF_MEMORY;
    state->id = id;
    memmove(service->nodes + index + 1, service->nodes + index,
            (service->count - index) * sizeof(*service->nodes));
    service->nodes[index] = state;
    ++service->count;
    *out = state;
    return MV_OK;
}

static MvResult
resolve_state(MvContext *ctx, MvProcessRef ref, GraphicsState **out)
{
    MvProcessId id;
    MvResult result = malvado_process_resolve_live(ctx, ref, &id);
    if (result == MV_OK) {
        MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
        if (!slot) return MV_INVALID_ARGUMENT;
        *out = lookup(*slot, id);
    }
    return result;
}

static void
clear_clock(GraphicsState *state)
{
    mv_animation_destroy(state->animation);
    state->animation = NULL;
    state->clock = (MvAnimationState){0};
}

static void
set_clock(MvContext *ctx, GraphicsState *state, MvAnimation *animation, unsigned rate)
{
    clear_clock(state);
    state->animation = animation;
    state->rate = rate;
    state->assigned_tick = malvado_process_ticks(ctx);
}

static Visual
replace_graphic(GraphicsState *state, const MvGraphic *graphic, Visual visual)
{
    Visual old = state->visual;
    if (old.sample) clear_clock(state);
    state->visual = visual;
    state->has_graphic = graphic != NULL;
    if (graphic) state->graphic = *graphic;
    return old;
}

static void
release_visual(Visual visual)
{
    if (visual.destroy) visual.destroy(visual.data);
}

void
malvado_graphics_retire(MvProcessGraphics *service, MvProcessId id)
{
    if (!service) return;
    size_t index = lower_bound(service, id);
    if (index == service->count || service->nodes[index]->id != id) return;
    GraphicsState *state = service->nodes[index];
    --service->count;
    memmove(service->nodes + index, service->nodes + index + 1,
            (service->count - index) * sizeof(*service->nodes));
    clear_clock(state);
    release_visual(state->visual);
    free(state);
}

void
malvado_graphics_destroy(MvProcessGraphics *service)
{
    if (!service) return;
    while (service->count) malvado_graphics_retire(service, service->nodes[service->count - 1]->id);
    free(service->nodes);
    free(service);
}

MvResult
mv_process_animation_clock_set(MvContext *ctx, MvProcessRef ref,
                               MvAnimation *animation, unsigned tick_rate)
{
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK) return result;
    if (state && state->visual.sample) return MV_BUSY;
    if (!animation || !tick_rate || tick_rate > 1000000) return MV_INVALID_ARGUMENT;
    if (!mv_animation_retain(animation)) return MV_OVERFLOW;
    if (!state) result = ensure_state(ctx, ref.id, &state);
    if (result != MV_OK) {
        mv_animation_destroy(animation);
        return result;
    }
    set_clock(ctx, state, animation, tick_rate);
    return MV_OK;
}

MvResult
mv_process_animation_clock_get(MvContext *ctx, MvProcessRef ref,
                               MvAnimationState *clock, MvAnimationSample *sample, int *present)
{
    if (!clock || !sample || !present) return MV_INVALID_ARGUMENT;
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK) return result;
    if (state && state->animation) {
        MvAnimationSample value;
        if (!mv_animation_sample(state->animation, state->clock.elapsed_us, &value))
            return MV_INVALID_ARGUMENT;
        *clock = state->clock;
        *sample = value;
    }
    *present = state && state->animation;
    return MV_OK;
}

int
malvado_process_animation_finished(MvContext *ctx, MvProcessRef ref)
{
    GraphicsState *state;
    return resolve_state(ctx, ref, &state) == MV_OK && state &&
        malvado_animation_finished(state->animation, state->clock.elapsed_us);
}

MvResult
mv_process_animation_clock_clear(MvContext *ctx, MvProcessRef ref)
{
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK || !state) return result;
    if (state->visual.sample) return MV_BUSY;
    clear_clock(state);
    return MV_OK;
}

MvResult
malvado_process_visual_set(MvContext *ctx, MvProcessRef ref,
                           MvCollisionShape shape, void *data, MvResourceDestroy destroy)
{
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK) return result;
    MvCollisionBounds bounds;
    if (!data || !destroy || !mv_collision_bounds(shape, (MvCollisionTransform){0, 0, 0, 1}, &bounds))
        return MV_INVALID_ARGUMENT;
    if (!state) result = ensure_state(ctx, ref.id, &state);
    if (result != MV_OK) return result;
    release_visual(replace_graphic(state, &(MvGraphic){.shape = shape}, (Visual){data, destroy, NULL}));
    return MV_OK;
}

MvResult
malvado_process_visual_animation_set(MvContext *ctx, MvProcessRef ref,
    MvAnimation *animation, unsigned rate, void *data, MvResourceDestroy destroy,
    MvVisualSample sample)
{
    MvProcessId id;
    MvResult result = malvado_process_resolve_live(ctx, ref, &id);
    if (result != MV_OK) return result;
    MvCollisionShape shape;
    MvCollisionBounds bounds;
    if (!animation || !rate || rate > 1000000 || !data || !destroy || !sample ||
        !sample(data, 0, &shape) ||
        !mv_collision_bounds(shape, (MvCollisionTransform){0, 0, 0, 1}, &bounds))
        return MV_INVALID_ARGUMENT;
    result = malvado_process_resolve_live(ctx, ref, &id);
    if (result != MV_OK) return result;
    if (!mv_animation_retain(animation)) return MV_OVERFLOW;
    GraphicsState *state;
    result = ensure_state(ctx, id, &state);
    if (result != MV_OK) {
        mv_animation_destroy(animation);
        return result;
    }
    Visual old = replace_graphic(state, &(MvGraphic){.shape = shape}, (Visual){data, destroy, sample});
    set_clock(ctx, state, animation, rate);
    release_visual(old);
    return MV_OK;
}

int
malvado_process_visual_animation_uses(MvContext *ctx, MvProcessRef ref,
                                      const MvAnimation *definition)
{
    GraphicsState *state;
    return definition && resolve_state(ctx, ref, &state) == MV_OK && state &&
        state->visual.sample && state->animation == definition;
}

MvResult
malvado_process_visual_get(MvContext *ctx, MvProcessRef ref, void **data)
{
    if (!data) return MV_INVALID_ARGUMENT;
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result == MV_OK) *data = state ? state->visual.data : NULL;
    return result;
}

MvResult
mv_process_graphic_set(MvContext *ctx, MvProcessRef ref, MvGraphic graphic)
{
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK) return result;
    MvCollisionShape checked;
    MvCollisionShape shape = graphic.shape;
    if (shape.kind == MV_COLLISION_CIRCLE) {
        if (shape.offset_x != 0 || shape.offset_y != 0 ||
            !mv_graphic_circle(shape.radius, &checked))
            return MV_INVALID_ARGUMENT;
    } else if (shape.kind == MV_COLLISION_RECT) {
        int top_left = shape.offset_x != 0 || shape.offset_y != 0;
        if (!mv_graphic_rect(shape.width, shape.height, top_left, &checked) ||
            checked.offset_x != shape.offset_x || checked.offset_y != shape.offset_y)
            return MV_INVALID_ARGUMENT;
    } else {
        return MV_INVALID_ARGUMENT;
    }
    graphic.shape = checked;
    if (!state) result = ensure_state(ctx, ref.id, &state);
    if (result != MV_OK) return result;
    release_visual(replace_graphic(state, &graphic, (Visual){0}));
    return MV_OK;
}

MvResult
mv_process_graphic_get(MvContext *ctx, MvProcessRef ref, MvGraphic *graphic, int *present)
{
    if (!graphic || !present) return MV_INVALID_ARGUMENT;
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result != MV_OK) return result;
    int has_graphic = state && state->has_graphic && !state->visual.data;
    if (has_graphic) *graphic = state->graphic;
    *present = has_graphic;
    return MV_OK;
}

MvResult
mv_process_graphic_clear(MvContext *ctx, MvProcessRef ref)
{
    GraphicsState *state;
    MvResult result = resolve_state(ctx, ref, &state);
    if (result == MV_OK && state) release_visual(replace_graphic(state, NULL, (Visual){0}));
    return result;
}

MvResult
malvado_graphics_advance(MvProcessGraphics *service, MvContext *ctx, uint64_t tick)
{
    if (!service || !service->count) return MV_OK;
    MvResult result = MV_OK;
    MvLiveProcess live;
    size_t cursor = 0;
    /* Use the running state after cleanup. Skip clocks assigned this tick. */
    while (malvado_process_live_next(ctx, &cursor, &live)) {
        if (live.status != MV_PROCESS_RUNNING) continue;
        GraphicsState *state = lookup(service, live.ref.id);
        if (!state || !state->animation || state->assigned_tick >= tick) continue;
        if (!mv_animation_advance(state->animation, &state->clock, state->rate))
            result = MV_INVALID_ARGUMENT;
        if (state->visual.sample) {
            MvAnimationSample sample;
            MvCollisionShape shape;
            Visual visual = state->visual;
            if (!mv_animation_sample(state->animation, state->clock.elapsed_us, &sample) ||
                !visual.sample(visual.data, sample.index, &shape))
                result = MV_INVALID_ARGUMENT;
            else if (state->visual.sample == visual.sample && state->visual.data == visual.data &&
                     state->assigned_tick < tick)
                state->graphic.shape = shape;
        }
    }
    return result;
}

const char *
malvado_graphics_visual_visit(MvContext *ctx,
    MalvadoGraphicsVisualVisitor visitor, void *user)
{
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot || !*slot) return NULL;
    for (size_t i = 0; i < (*slot)->count; ++i) {
        GraphicsState *state = (*slot)->nodes[i];
        if (!state->visual.data) continue;
        MvCollisionShape shape = state->graphic.shape;
        const char *error = visitor(state->visual.data, &shape, user);
        if (error) return error;
        state->graphic.shape = shape;
    }
    return NULL;
}

typedef struct {
    int present;
    MvCollisionShape shape;
    MvCollisionTransform transform;
    MvCollisionGeometry geometry;
} SelectedCollider;

static MvCollisionTransform
process_transform(MvLiveProcess live)
{
    return (MvCollisionTransform){live.x, live.y, live.angle, live.scale};
}

/* Bound colliders use the current graph and transform, even between ticks. */
static MvResult
select_collider(const GraphicsState *state, MvLiveProcess live, SelectedCollider *out)
{
    *out = (SelectedCollider){0};
    if (!state || state->collider_mode == COLLIDER_DISABLED ||
        (state->collider_mode == COLLIDER_GRAPH && !state->has_graphic))
        return MV_OK;
    out->shape = state->collider_mode == COLLIDER_GRAPH ? state->graphic.shape : state->collider;
    out->transform = state->collider_mode == COLLIDER_FIXED ?
        state->fixed_transform : process_transform(live);
    if (!malvado_collision_geometry(out->shape, out->transform, &out->geometry))
        return MV_INVALID_ARGUMENT;
    out->present = 1;
    return MV_OK;
}

int
malvado_process_collider_geometry(MvContext *ctx, MvLiveProcess live, MvCollisionGeometry *out)
{
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    SelectedCollider collider;
    if (!slot || select_collider(lookup(*slot, live.ref.id), live, &collider) != MV_OK ||
        !collider.present)
        return 0;
    *out = collider.geometry;
    return 1;
}

MvResult
mv_process_collider_bind(MvContext *ctx, MvProcessRef ref, const MvCollisionShape *override)
{
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, ref, &live);
    if (result != MV_OK) return result;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    GraphicsState *state = lookup(*slot, ref.id);
    if (override || (state && state->has_graphic)) {
        MvCollisionShape shape = override ? *override : state->graphic.shape;
        MvCollisionBounds bounds;
        if (!mv_collision_bounds(shape, process_transform(live), &bounds))
            return MV_INVALID_ARGUMENT;
    }
    if (!override) {
        if (state) state->collider_mode = COLLIDER_GRAPH;
        return MV_OK;
    }
    if (!state) result = ensure_state(ctx, ref.id, &state);
    if (result != MV_OK) return result;
    state->collider_mode = COLLIDER_LOCAL;
    state->collider = *override;
    return MV_OK;
}

MvResult
mv_process_collider_set(MvContext *ctx, MvProcessRef ref,
                        MvCollisionShape shape, MvCollisionTransform transform)
{
    MvProcessId id;
    MvResult result = malvado_process_resolve_live(ctx, ref, &id);
    if (result != MV_OK) return result;
    MvCollisionBounds bounds;
    if (!mv_collision_bounds(shape, transform, &bounds)) return MV_INVALID_ARGUMENT;
    GraphicsState *state;
    result = ensure_state(ctx, id, &state);
    if (result != MV_OK) return result;
    state->collider_mode = COLLIDER_FIXED;
    state->collider = shape;
    state->fixed_transform = transform;
    return MV_OK;
}

MvResult
mv_process_collider_clear(MvContext *ctx, MvProcessRef ref)
{
    MvProcessId id;
    MvResult result = malvado_process_resolve_live(ctx, ref, &id);
    if (result != MV_OK) return result;
    GraphicsState *state;
    result = ensure_state(ctx, id, &state);
    if (result == MV_OK) state->collider_mode = COLLIDER_DISABLED;
    return result;
}

static int
colliders_overlap(const SelectedCollider *a, const SelectedCollider *b)
{
    return a->present && b->present &&
        fabs(a->geometry.x - b->geometry.x) < a->geometry.bound_x + b->geometry.bound_x &&
        fabs(a->geometry.y - b->geometry.y) < a->geometry.bound_y + b->geometry.bound_y &&
        mv_collision_overlap(a->shape, a->transform, b->shape, b->transform) == 1;
}

MvResult
mv_process_collider_test(MvContext *ctx, MvProcessRef a, MvProcessRef b, int *overlap)
{
    if (!overlap) return MV_INVALID_ARGUMENT;
    MvLiveProcess first, second;
    MvResult result = malvado_process_live_get(ctx, a, &first);
    if (result != MV_OK) return result;
    result = malvado_process_live_get(ctx, b, &second);
    if (result != MV_OK) return result;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    MvProcessGraphics *service = *slot;
    SelectedCollider left, right;
    result = select_collider(lookup(service, a.id), first, &left);
    if (result != MV_OK) return result;
    result = select_collider(lookup(service, b.id), second, &right);
    if (result != MV_OK) return result;
    *overlap = a.id != b.id && colliders_overlap(&left, &right);
    return MV_OK;
}

static MvResult
scan_colliders(MvContext *ctx, MvProcessRef source, uint64_t type,
               MvProcessRef *out, size_t capacity, size_t *total, int first_only)
{
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, source, &live);
    if (result != MV_OK) return result;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    MvProcessGraphics *service = *slot;
    SelectedCollider origin;
    result = select_collider(lookup(service, source.id), live, &origin);
    if (result != MV_OK) return result;
    size_t cursor = 0, count = 0;
    while (origin.present && malvado_process_live_next(ctx, &cursor, &live)) {
        if (live.ref.id == source.id || (type && live.type != type)) continue;
        SelectedCollider candidate;
        if (select_collider(lookup(service, live.ref.id), live, &candidate) != MV_OK ||
            !colliders_overlap(&origin, &candidate)) continue;
        if (count < capacity) out[count] = live.ref;
        ++count;
        if (first_only) break;
    }
    *total = count;
    return MV_OK;
}

MvResult
mv_process_collider_first(MvContext *ctx, MvProcessRef source, uint64_t type, MvProcessRef *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvProcessRef found = {0};
    size_t count;
    MvResult result = scan_colliders(ctx, source, type, &found, 1, &count, 1);
    if (result == MV_OK) *out = found;
    return result;
}

MvResult
mv_process_collider_find(MvContext *ctx, MvProcessRef source, uint64_t type,
                         MvProcessRef *out, size_t capacity, size_t *total)
{
    if (!total || (capacity && !out)) return MV_INVALID_ARGUMENT;
    return scan_colliders(ctx, source, type, out, capacity, total, 0);
}

static MvResult
validate_filter(MvContext *ctx, MvCollisionFilter filter)
{
    MvRuntimeId runtime;
    if (mv_context_runtime_id(ctx, &runtime) != MV_OK)
        return MV_INVALID_ARGUMENT;
    MvProcessRef exclude = filter.exclude;
    if (!exclude.id)
        return (!exclude.runtime.high && !exclude.runtime.low && !exclude.runtime.sequence) ?
            MV_OK : MV_INVALID_ARGUMENT;
    MvProcessId id;
    return mv_process_ref_resolve(ctx, exclude, &id) == MV_OK ? MV_OK : MV_INVALID_ARGUMENT;
}

MvResult
mv_process_query(MvContext *ctx, MvCollisionShape shape, MvCollisionTransform transform,
                 MvCollisionFilter filter, MvProcessRef *out, size_t capacity, size_t *total)
{
    if (!total || (capacity && !out))
        return MV_INVALID_ARGUMENT;
    MvResult result = validate_filter(ctx, filter);
    if (result != MV_OK)
        return result;
    MvCollisionGeometry checked;
    if (!malvado_collision_geometry(shape, transform, &checked))
        return MV_INVALID_ARGUMENT;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot)
        return MV_INVALID_ARGUMENT;
    SelectedCollider source = {.present = 1, .shape = shape, .transform = transform, .geometry = checked};
    size_t count = 0, cursor = 0;
    MvLiveProcess live;
    while (malvado_process_live_next(ctx, &cursor, &live)) {
        if ((filter.type && live.type != filter.type) || live.ref.id == filter.exclude.id)
            continue;
        SelectedCollider candidate;
        if (select_collider(lookup(*slot, live.ref.id), live, &candidate) != MV_OK ||
            !colliders_overlap(&source, &candidate))
            continue;
        if (count < capacity)
            out[count] = live.ref;
        ++count;
    }
    *total = count;
    return MV_OK;
}

MvResult
mv_process_raycast(MvContext *ctx, MvCollisionPoint start, MvCollisionPoint end,
                   MvCollisionFilter filter, MvProcessRef *process, MvCollisionRayHit *out)
{
    MvCollisionSegment segment;
    if (!process || !out || !malvado_collision_segment(start, end, &segment))
        return MV_INVALID_ARGUMENT;
    MvResult result = validate_filter(ctx, filter);
    if (result != MV_OK)
        return result;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot)
        return MV_INVALID_ARGUMENT;
    size_t cursor = 0;
    MvLiveProcess live;
    MvProcessRef found = {0};
    MvCollisionRayHit best = {0};
    while (malvado_process_live_next(ctx, &cursor, &live)) {
        if ((filter.type && live.type != filter.type) || live.ref.id == filter.exclude.id)
            continue;
        SelectedCollider collider;
        if (select_collider(lookup(*slot, live.ref.id), live, &collider) != MV_OK || !collider.present)
            continue;
        MvCollisionRayHit hit;
        int rc = malvado_collision_raycast(&collider.geometry, &segment, &hit);
        if (rc < 0)
            return MV_INVALID_ARGUMENT;
        if (rc && (!best.hit || hit.fraction < best.fraction)) {
            best = hit;
            found = live.ref;
        }
    }
    if (!best.hit)
        return MV_NOT_FOUND;
    *process = found;
    *out = best;
    return MV_OK;
}

MvResult
mv_process_world_query(MvContext *ctx, MvProcessRef ref, const MvCollisionWorld *world,
                        const MvCollisionShape *shape, size_t *out)
{
    if (!world || !out) return MV_INVALID_ARGUMENT;
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, ref, &live);
    if (result != MV_OK) return result;
    size_t id = 0;
    if (shape && mv_collision_world_query(world, *shape, process_transform(live), &id) < 0)
        return MV_INVALID_ARGUMENT;
    *out = id;
    return MV_OK;
}

static int
valid_delta(double dx, double dy)
{
    return isfinite(dx) && isfinite(dy) && fabs(dx) <= DBL_MAX / 16 && fabs(dy) <= DBL_MAX / 16;
}

MvResult
mv_process_world_move(MvContext *ctx, MvProcessRef ref, const MvCollisionWorld *world,
                       const MvCollisionShape *shape, double dx, double dy, MvCollisionSweep *out)
{
    if (!world || !out || !valid_delta(dx, dy)) return MV_INVALID_ARGUMENT;
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, ref, &live);
    if (result != MV_OK) return result;
    MvCollisionTransform transform = process_transform(live);
    MvCollisionSweep sweep = {.fraction = 1};
    if (shape) {
        if (mv_collision_world_move(world, *shape, &transform, dx, dy, &sweep) < 0)
            return MV_INVALID_ARGUMENT;
    } else {
        transform.x += dx;
        transform.y += dy;
    }
    result = malvado_process_position_set(ctx, ref, transform.x, transform.y);
    if (result == MV_OK) *out = sweep;
    return result;
}

MvResult
mv_process_world_query_selected(MvContext *ctx, MvProcessRef ref,
                                 const MvCollisionWorld *world, size_t *out)
{
    if (!world || !out) return MV_INVALID_ARGUMENT;
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, ref, &live);
    if (result != MV_OK) return result;
    SelectedCollider collider;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    result = select_collider(lookup(*slot, ref.id), live, &collider);
    if (result != MV_OK) return result;
    size_t id = 0;
    if (collider.present && mv_collision_world_query(world, collider.shape, collider.transform, &id) < 0)
        return MV_INVALID_ARGUMENT;
    *out = id;
    return MV_OK;
}

MvResult
mv_process_world_move_selected(MvContext *ctx, MvProcessRef ref, const MvCollisionWorld *world,
                                double dx, double dy, MvCollisionSweep *out)
{
    if (!world || !out || !valid_delta(dx, dy)) return MV_INVALID_ARGUMENT;
    MvLiveProcess live;
    MvResult result = malvado_process_live_get(ctx, ref, &live);
    if (result != MV_OK) return result;
    MvProcessGraphics **slot = malvado_process_graphics_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    GraphicsState *state = lookup(*slot, ref.id);
    SelectedCollider collider;
    result = select_collider(state, live, &collider);
    if (result != MV_OK) return result;
    MvCollisionSweep sweep = {.fraction = 1};
    double x = live.x + dx, y = live.y + dy;
    MvCollisionTransform moved = collider.transform;
    if (collider.present) {
        if (mv_collision_world_move(world, collider.shape, &moved, dx, dy, &sweep) < 0)
            return MV_INVALID_ARGUMENT;
        x = moved.x;
        y = moved.y;
        if (state->collider_mode == COLLIDER_FIXED) {
            /* Keep the collider's offset from the process origin. */
            if (live.x != collider.transform.x) x = live.x + (moved.x - collider.transform.x);
            if (live.y != collider.transform.y) y = live.y + (moved.y - collider.transform.y);
        }
        MvCollisionBounds bounds;
        if (!mv_collision_bounds(collider.shape, moved, &bounds)) return MV_INVALID_ARGUMENT;
    }
    result = malvado_process_position_set(ctx, ref, x, y);
    if (result != MV_OK) return result;
    if (collider.present && state->collider_mode == COLLIDER_FIXED) state->fixed_transform = moved;
    *out = sweep;
    return MV_OK;
}
