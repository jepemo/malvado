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
#include "process_manager.h"
#include "entropy.h"
#include "schedule.h"
#include "clock.h"
#include "malvado/timing.h"
#include <stdint.h>
#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct MessageNode {
    MvMessage message;
    struct MessageNode *next;
} MessageNode;

typedef struct Genealogy {
    MvProcessId id;
    struct Genealogy *creator, *owner, *previous, *next;
    size_t children;
    int alive, terminating;
} Genealogy;

typedef struct {
    MvProcessId id, parent, creator_id;
    Genealogy *lineage;
    uint64_t type;
    int64_t priority;
    double z;
    double x, y;
    double angle, scale;
    double alpha;
    MvColor tint;
    MvBlend blend;
    MvProcessStatus status;
    MvProcessStep step;
    MvProcessDestroy destroy;
    void *user;
    int killed, attached;
    MvEndReason reason;
    MessageNode *head, *tail;
    size_t messages;
    /* Game timing state. A deadline is an absolute scheduler tick count;
     * zero wait ticks still wait one tick, so a zero deadline is unused. */
    uint64_t wait_deadline;
    uint64_t deferred_deadline, deferred_token;
} Process;

typedef struct {
    MvProcessId id;
    MvEndReason reason;
} EndedProcess;

struct MvProcessHandle {
    struct MvProcessHandle *next, *previous;
    struct MvProcesses *manager;
    MvProcessRef reference;
    MvEndReason reason;
};

struct MvResource {
    struct MvResource *next, *previous;
    struct MvProcesses *manager;
    MvProcessId owner;
    size_t references;
    int owner_reference;
    void *data;
    MvResourceDestroy destroy;
};

struct MvProcesses {
    MvContext *ctx;
    Process *items;
    Process *preparing;
    EndedProcess *ended;
    size_t ended_count;
    Genealogy *lineage, *cleanup_lineage;
    MvResource *resources;
    const MvContextLifecycle *lifecycle;
    MvContextComposition *composition;
    MvProcessHandle *handles;
    size_t count, capacity;
    size_t callback_slot;
    MvProcessId next_id;
    MvRuntimeId runtime_id;
    uint64_t ticks;
    uint64_t publications, logical_deaths, status_changes, native_callbacks;
    uint64_t messages_enqueued, messages_received, live_processes, queued_messages;
    int queued_messages_saturated;
    uint64_t owned_resources, retained_resource_references;
    int retained_resource_references_saturated;
    uint64_t running_processes, sleeping_processes, frozen_processes;
    int busy, closing;
};

static void sat_inc(uint64_t *value) { if (*value != UINT64_MAX) ++*value; }

static void
queued_messages_remove(MvProcesses *p, Process *item)
{
    if (!p->queued_messages_saturated) {
        if (p->queued_messages >= item->messages) p->queued_messages -= item->messages;
        else p->queued_messages = 0;
    }
    item->messages = 0;
}

static uint64_t *
status_gauge(MvProcesses *p, MvProcessStatus status)
{
    switch (status) {
    case MV_PROCESS_RUNNING: return &p->running_processes;
    case MV_PROCESS_SLEEPING: return &p->sleeping_processes;
    case MV_PROCESS_FROZEN: return &p->frozen_processes;
    }
    return NULL;
}

static void
status_change(MvProcesses *p, Process *item, MvProcessStatus status)
{
    if (item->status == status) return;
    uint64_t *old_gauge = status_gauge(p, item->status);
    uint64_t *new_gauge = status_gauge(p, status);
    if (old_gauge && *old_gauge) --*old_gauge;
    if (new_gauge) sat_inc(new_gauge);
    item->status = status;
    sat_inc(&p->status_changes);
}

static void
status_remove(MvProcesses *p, Process *item)
{
    uint64_t *gauge = status_gauge(p, item->status);
    if (gauge && *gauge) --*gauge;
}

static _Atomic uint64_t next_runtime_id = 1;
static _Thread_local MvContext *callback_context;
static _Thread_local MvProcessId callback_process;

int
malvado_diagnostic_callback_process(MvContext *ctx, MvProcessId *process)
{
    if (callback_context != ctx || !ctx || !process) return 0;
    *process = callback_process;
    return 1;
}

MvProcesses *mv_processes_create(MvContext *ctx, const MvContextLifecycle *lifecycle,
                                MvContextComposition *composition)
{
    uint64_t random[2];
    if (!malvado_random_bytes(random, sizeof(random))) return NULL;
    uint64_t id = atomic_load_explicit(&next_runtime_id, memory_order_relaxed);
    do {
        if (id == UINT64_MAX) return NULL;
    } while (!atomic_compare_exchange_weak_explicit(&next_runtime_id, &id, id + 1,
                                                     memory_order_relaxed, memory_order_relaxed));
    MvProcesses *p = calloc(1, sizeof(*p));
    if (p) {
        p->ctx = ctx;
        p->lifecycle = lifecycle;
        p->composition = composition;
        p->runtime_id = (MvRuntimeId){random[0], random[1], id};
    }
    return p;
}

MvResult
mv_context_runtime_id(MvContext *ctx, MvRuntimeId *out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !out) return MV_INVALID_ARGUMENT;
    *out = p->runtime_id;
    return MV_OK;
}

MvResult
mv_process_next_id(MvContext *ctx, MvProcessId *out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !out) return MV_INVALID_ARGUMENT;
    if (p->next_id == UINT64_MAX) return MV_OVERFLOW;
    *out = p->next_id + 1;
    return MV_OK;
}

MvResult
mv_process_ref_create(MvContext *ctx, MvProcessId id, MvProcessRef *out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !out || !id) return MV_INVALID_ARGUMENT;
    if (id > p->next_id) return MV_NOT_FOUND;
    *out = (MvProcessRef){p->runtime_id, id};
    return MV_OK;
}

MvResult
mv_process_ref_resolve(MvContext *ctx, MvProcessRef ref, MvProcessId *out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !out || !ref.id || ref.runtime.high != p->runtime_id.high ||
        ref.runtime.low != p->runtime_id.low || ref.runtime.sequence != p->runtime_id.sequence)
        return MV_INVALID_ARGUMENT;
    if (ref.id > p->next_id) return MV_NOT_FOUND;
    *out = ref.id;
    return MV_OK;
}

int mv_processes_can_destroy(const MvProcesses *p)
{
    return p && !p->busy && !p->closing;
}

static Process *find(MvProcesses *p, MvProcessId id, int include_killed)
{
    if (!p || !id) return NULL;
    for (size_t i = 0; i < p->count; ++i)
        if (p->items[i].id == id && (include_killed || !p->items[i].killed))
            return &p->items[i];
    return NULL;
}

static MvResult
resolve_live_process(MvContext *ctx, MvProcessRef reference, Process **out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (p && p->preparing && reference.id == p->preparing->id &&
        reference.runtime.high == p->runtime_id.high && reference.runtime.low == p->runtime_id.low &&
        reference.runtime.sequence == p->runtime_id.sequence) {
        *out = p->preparing;
        return MV_OK;
    }
    MvProcessId id;
    MvResult result = mv_process_ref_resolve(ctx, reference, &id);
    if (result != MV_OK)
        return result;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item)
        return MV_NOT_FOUND;
    *out = item;
    return MV_OK;
}

MvResult
malvado_process_resolve_live(MvContext *ctx, MvProcessRef reference, MvProcessId *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result == MV_OK) *out = item->id;
    return result;
}

MvContextComposition *
malvado_context_composition(MvContext *ctx)
{
    MvProcesses *p = mv_context_processes(ctx);
    return p ? p->composition : NULL;
}

static MvLiveProcess
live_value(const MvProcesses *p, const Process *item)
{
    return (MvLiveProcess){.ref = {p->runtime_id, item->id}, .type = item->type,
        .status = item->status, .x = item->x, .y = item->y, .angle = item->angle,
        .scale = item->scale};
}

MvResult
malvado_process_live_get(MvContext *ctx, MvProcessRef ref, MvLiveProcess *out)
{
    Process *item;
    MvResult result = resolve_live_process(ctx, ref, &item);
    if (result == MV_OK) *out = live_value(mv_context_processes(ctx), item);
    return result;
}

int
malvado_process_live_next(MvContext *ctx, size_t *cursor, MvLiveProcess *out)
{
    MvProcesses *p = mv_context_processes(ctx);
    while (*cursor < p->count) {
        const Process *item = &p->items[(*cursor)++];
        if (!item->id || item->killed) continue;
        *out = live_value(p, item);
        return 1;
    }
    return 0;
}

uint64_t
malvado_process_ticks(MvContext *ctx)
{
    return mv_context_processes(ctx)->ticks;
}

int
malvado_process_is_closing(MvContext *ctx)
{
    MvProcesses *p = mv_context_processes(ctx);
    return !p || p->closing;
}

static void
unlink_handle(MvProcessHandle *handle)
{
    MvProcesses *p = handle->manager;
    if (!p) return;
    if (handle->previous) handle->previous->next = handle->next;
    else p->handles = handle->next;
    if (handle->next) handle->next->previous = handle->previous;
    handle->manager = NULL;
    handle->next = handle->previous = NULL;
}

MvResult
mv_process_handle_create(MvContext *ctx, MvProcessRef ref, MvProcessHandle **out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvProcessId id;
    MvResult result = mv_process_ref_resolve(ctx, ref, &id);
    if (result != MV_OK) return result;
    MvProcesses *p = mv_context_processes(ctx);
    if (p->closing) return MV_BUSY;
    if (!find(p, id, 0)) return MV_NOT_FOUND;
    MvProcessHandle *handle = calloc(1, sizeof(*handle));
    if (!handle) return MV_OUT_OF_MEMORY;
    handle->manager = p;
    handle->reference = ref;
    handle->next = p->handles;
    if (p->handles) p->handles->previous = handle;
    p->handles = handle;
    *out = handle;
    return MV_OK;
}

MvResult
mv_process_handle_snapshot(const MvProcessHandle *handle, MvProcessHandleInfo *out)
{
    if (!handle || !out) return MV_INVALID_ARGUMENT;
    MvProcessHandleInfo result = {0};
    result.reference = handle->reference;
    if (!handle->manager) {
        result.reason = handle->reason;
    } else {
        Process *item = find(handle->manager, handle->reference.id, 1);
        if (!item) return MV_NOT_FOUND;
        if (item->killed) {
            result.reason = item->reason;
        } else {
            result.alive = 1;
            result.process = (MvProcessInfo){item->id, item->parent, item->type, item->priority,
                                             item->status, item->messages, item->creator_id, item->attached};
        }
    }
    *out = result;
    return MV_OK;
}

void
mv_process_handle_destroy(MvProcessHandle *handle)
{
    if (!handle) return;
    unlink_handle(handle);
    free(handle);
}

static void
retire_handles(MvProcesses *p, const Process *item)
{
    MvProcessHandle *handle = p->handles;
    while (handle) {
        MvProcessHandle *next = handle->next;
        if (handle->reference.id == item->id) {
            handle->reason = item->reason;
            unlink_handle(handle);
        }
        handle = next;
    }
}

int
mv_process_end_reason(MvContext *ctx, MvProcessId id, MvEndReason *reason)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !id || !reason) return 0;
    Process *item = find(p, id, 1);
    if (item && item->killed) {
        *reason = item->reason;
        return 1;
    }
    for (size_t i = 0; i < p->ended_count; ++i) {
        if (p->ended[i].id == id) {
            *reason = p->ended[i].reason;
            return 1;
        }
    }
    return 0;
}

static void
unlink_resource(MvResource *resource)
{
    MvProcesses *p = resource->manager;
    if (!p) return;
    if (resource->previous) resource->previous->next = resource->next;
    else p->resources = resource->next;
    if (resource->next) resource->next->previous = resource->previous;
    if (p->owned_resources) --p->owned_resources;
    if (!p->retained_resource_references_saturated)
        p->retained_resource_references -= resource->references;
    resource->manager = NULL;
    resource->next = resource->previous = NULL;
}

static void
free_resource(MvResource *resource)
{
    void *data = resource->data;
    MvResourceDestroy destroy = resource->destroy;
    unlink_resource(resource);
    free(resource);
    destroy(data);
}

MvResult
mv_resource_create(MvContext *ctx, const MvProcessRef *owner, void *data,
                   MvResourceDestroy destroy, MvResource **out)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !destroy || !out) return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    MvProcessId owner_id = 0;
    if (owner) {
        MvResult result = mv_process_ref_resolve(ctx, *owner, &owner_id);
        if (result != MV_OK) return result;
        if (!find(p, owner_id, 0)) return MV_NOT_FOUND;
    }
    MvResource *resource = calloc(1, sizeof(*resource));
    if (!resource) return MV_OUT_OF_MEMORY;
    resource->manager = p;
    resource->owner = owner_id;
    resource->owner_reference = 1;
    resource->data = data;
    resource->destroy = destroy;
    resource->next = p->resources;
    if (p->resources) p->resources->previous = resource;
    p->resources = resource;
    sat_inc(&p->owned_resources);
    *out = resource;
    return MV_OK;
}

MvResult
mv_resource_transfer(MvResource *resource, const MvProcessRef *owner)
{
    if (!resource || !resource->manager) return MV_INVALID_ARGUMENT;
    MvProcesses *p = resource->manager;
    if (p->closing) return MV_BUSY;
    MvProcessId id = 0;
    if (owner) {
        MvResult result = mv_process_ref_resolve(p->ctx, *owner, &id);
        if (result != MV_OK) return result;
        if (!find(p, id, 0)) return MV_NOT_FOUND;
    }
    resource->owner = id;
    resource->owner_reference = 1;
    return MV_OK;
}

MvResult
mv_resource_retain(MvResource *resource)
{
    if (!resource) return MV_INVALID_ARGUMENT;
    if (resource->references == SIZE_MAX) return MV_OVERFLOW;
    ++resource->references;
    MvProcesses *p = resource->manager;
    if (p) {
        if (p->retained_resource_references == UINT64_MAX)
            p->retained_resource_references_saturated = 1;
        else ++p->retained_resource_references;
    }
    return MV_OK;
}

MvResult
mv_resource_release(MvResource *resource)
{
    if (!resource || !resource->references) return MV_INVALID_ARGUMENT;
    --resource->references;
    MvProcesses *p = resource->manager;
    if (p && !p->retained_resource_references_saturated)
        --p->retained_resource_references;
    if (!resource->references && !resource->owner_reference) free_resource(resource);
    return MV_OK;
}

void *
mv_resource_data(const MvResource *resource)
{
    return resource ? resource->data : NULL;
}

static void
release_owned_resources(MvProcesses *p, MvProcessId owner)
{
    for (;;) {
        MvResource *resource = p->resources;
        while (resource && (!resource->owner_reference || resource->owner != owner))
            resource = resource->next;
        if (!resource) break;
        resource->owner_reference = 0;
        if (!resource->references) free_resource(resource);
    }
}

static void
prune_lineage(MvProcesses *p, Genealogy *node)
{
    while (node && !node->alive && !node->children) {
        Genealogy *creator = node->creator;
        if (node->previous) node->previous->next = node->next;
        else p->lineage = node->next;
        if (node->next) node->next->previous = node->previous;
        if (creator) --creator->children;
        free(node);
        node = creator;
    }
}

static int
created_under(const Genealogy *node, MvProcessId ancestor)
{
    for (; node; node = node->creator)
        if (node->id == ancestor) return 1;
    return 0;
}

void mv_processes_destroy(MvProcesses *p)
{
    if (!p) return;
    MvContext *previous_context = callback_context;
    MvProcessId previous_process = callback_process;
    callback_context = NULL;
    callback_process = 0;
    p->closing = 1;
    for (size_t i = 0; i < p->count; ++i)
        if (!p->items[i].killed) {
            p->items[i].killed = 1;
            sat_inc(&p->logical_deaths);
            if (p->live_processes) --p->live_processes;
            status_remove(p, &p->items[i]);
        }
    for (size_t i = 0; i < p->count; ++i)
        retire_handles(p, &p->items[i]);
    for (size_t i = 0; i < p->count; ++i) {
        MvProcessId id = p->items[i].id;
        MessageNode *node = p->items[i].head;
        queued_messages_remove(p, &p->items[i]);
        while (node) {
            MessageNode *next = node->next;
            mv_message_release(&node->message);
            free(node);
            node = next;
        }
        if (p->lifecycle && p->lifecycle->retire_early)
            p->lifecycle->retire_early(p->composition, p->ctx, id);
        if (p->items[i].destroy) p->items[i].destroy(p->items[i].user);
    }
    while (p->resources) {
        MvResource *resource = p->resources;
        resource->owner_reference = 0;
        if (!resource->references) free_resource(resource);
        else unlink_resource(resource);
    }
    if (p->lifecycle && p->lifecycle->teardown)
        p->lifecycle->teardown(p->composition);
    free(p->items);
    free(p->ended);
    while (p->lineage) {
        Genealogy *next = p->lineage->next;
        free(p->lineage);
        p->lineage = next;
    }
    free(p);
    callback_context = previous_context;
    callback_process = previous_process;
}

static MvResult spawn_related(MvContext *ctx, MvProcessId creator_id, MvProcessId parent,
                                  int64_t priority,
                          MvProcessStep step, MvProcessDestroy destroy, void *user,
                           MvProcessId *id, MvProcessPrepare prepare, void *draft)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !step || !id) return MV_INVALID_ARGUMENT;
    if (p->closing || p->preparing) return MV_BUSY;
    if (p->cleanup_lineage && parent) return MV_BUSY;
    Process *creator = creator_id ? find(p, creator_id, 0) : NULL;
    Genealogy *closing_creator = p->cleanup_lineage;
    if ((creator_id && !creator &&
         (!closing_creator || closing_creator->id != creator_id || parent)) ||
        (parent && !find(p, parent, 0))) return MV_NOT_FOUND;
    if (p->next_id == UINT64_MAX) return MV_OVERFLOW;
    if (p->count == p->capacity) {
        if (p->capacity > SIZE_MAX / 2 / sizeof(*p->items) ||
            p->capacity > SIZE_MAX / 2 / sizeof(*p->ended)) return MV_OVERFLOW;
        size_t capacity = p->capacity ? p->capacity * 2 : 16;
        Process *items = realloc(p->items, capacity * sizeof(*items));
        if (!items) return MV_OUT_OF_MEMORY;
        p->items = items;
        EndedProcess *ended = realloc(p->ended, capacity * sizeof(*ended));
        if (!ended) return MV_OUT_OF_MEMORY;
        p->ended = ended;
        p->capacity = capacity;
    }
    Genealogy *lineage = calloc(1, sizeof(*lineage));
    if (!lineage) return MV_OUT_OF_MEMORY;
    MvProcessId next = p->next_id + 1;
    Process item = {.id = next, .parent = parent, .creator_id = creator_id,
        .lineage = lineage, .priority = priority, .attached = parent != 0,
        .scale = 1, .alpha = 1, .tint = {255, 255, 255, 255},
        .blend = MV_BLEND_ALPHA, .status = MV_PROCESS_RUNNING,
        .step = step, .destroy = destroy, .user = user};
    if (prepare) {
        p->preparing = &item;
        MvResult result = prepare(ctx, (MvProcessRef){p->runtime_id, next}, draft);
        p->preparing = NULL;
        if (result != MV_OK) {
            free(lineage);
            return result;
        }
    }
    /* Growing the process array can move its entries. */
    creator = creator_id ? find(p, creator_id, 0) : NULL;
    Process *owner = parent ? find(p, parent, 0) : NULL;
    lineage->owner = owner ? owner->lineage : NULL;
    lineage->id = ++p->next_id;
    lineage->alive = 1;
    lineage->creator = creator ? creator->lineage : (creator_id ? closing_creator : NULL);
    if (lineage->creator) ++lineage->creator->children;
    lineage->next = p->lineage;
    if (p->lineage) p->lineage->previous = lineage;
    p->lineage = lineage;
    p->items[p->count++] = item;
    sat_inc(&p->publications);
    sat_inc(&p->live_processes);
    sat_inc(&p->running_processes);
    *id = next;
    return MV_OK;
}

MvResult mv_process_spawn(MvContext *ctx, MvProcessId parent, int64_t priority,
                          MvProcessStep step, MvProcessDestroy destroy, void *user,
                          MvProcessId *id)
{
    return spawn_related(ctx, parent, parent, priority, step, destroy, user, id, NULL, NULL);
}

MvResult mv_process_spawn_related(MvContext *ctx, MvProcessId creator_id, MvProcessId owner_id,
                                  int64_t priority, MvProcessStep step,
                                  MvProcessDestroy destroy, void *user, MvProcessId *id)
{
    return spawn_related(ctx, creator_id, owner_id, priority, step, destroy, user, id, NULL, NULL);
}

static MvResult
prepare_process_visual(MvContext *ctx, MvProcessRef ref, void *draft)
{
    const MvProcessVisual *visual = draft;
    MvResult result = mv_process_set_alpha(ctx, ref, visual->alpha);
    if (result == MV_OK) result = mv_process_set_tint(ctx, ref, visual->tint);
    if (result == MV_OK) result = mv_process_set_blend(ctx, ref, visual->blend);
    return result;
}

MvResult
mv_process_spawn_related_with_visual(MvContext *ctx, MvProcessId creator_id,
                                     MvProcessId owner_id, int64_t priority,
                                     MvProcessStep step, MvProcessDestroy destroy,
                                     void *user, MvProcessVisual visual, MvProcessId *id)
{
    if (!isfinite(visual.alpha) || visual.alpha < 0 || visual.alpha > 1 ||
        visual.blend < MV_BLEND_ALPHA || visual.blend > MV_BLEND_MULTIPLY)
        return MV_INVALID_ARGUMENT;
    return spawn_related(ctx, creator_id, owner_id, priority, step, destroy, user,
                         id, prepare_process_visual, &visual);
}

MvResult malvado_process_spawn_prepared(MvContext *ctx, MvProcessId creator, MvProcessId owner,
                                      int64_t priority, MvProcessStep step, MvProcessDestroy destroy,
                                      void *user, MvProcessId *id, MvProcessPrepare prepare, void *draft)
{
    return spawn_related(ctx, creator, owner, priority, step, destroy, user, id, prepare, draft);
}

void mv_message_release(MvMessage *message)
{
    if (!message) return;
    if (message->type == MV_MESSAGE_BYTES) free(message->value.bytes.data);
    if (message->type == MV_MESSAGE_OPAQUE && message->value.opaque.destroy)
        message->value.opaque.destroy(message->value.opaque.data);
    memset(message, 0, sizeof(*message));
}

MvResult mv_process_send(MvContext *ctx, MvProcessId id, const MvMessage *message)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !message || message->type < MV_MESSAGE_BOOLEAN || message->type > MV_MESSAGE_OPAQUE)
        return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    Process *item = find(p, id, 0);
    if (!item) return MV_NOT_FOUND;
    if (item->messages == 1024) return MV_QUEUE_FULL;
    if (message->type == MV_MESSAGE_BYTES && message->value.bytes.size && !message->value.bytes.data)
        return MV_INVALID_ARGUMENT;
    MessageNode *node = malloc(sizeof(*node));
    if (!node) return MV_OUT_OF_MEMORY;
    node->message = *message;
    node->next = NULL;
    if (message->type == MV_MESSAGE_BYTES) {
        size_t size = message->value.bytes.size;
        node->message.value.bytes.data = size ? malloc(size) : NULL;
        if (size && !node->message.value.bytes.data) { free(node); return MV_OUT_OF_MEMORY; }
        if (size) memcpy(node->message.value.bytes.data, message->value.bytes.data, size);
    }
    if (item->tail) item->tail->next = node;
    else item->head = node;
    item->tail = node;
    item->messages++;
    sat_inc(&p->messages_enqueued);
    if (p->queued_messages != UINT64_MAX) ++p->queued_messages;
    else p->queued_messages_saturated = 1;
    return MV_OK;
}

MvResult mv_process_receive(MvContext *ctx, MvProcessId id, MvMessage *message)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !message) return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    Process *item = find(p, id, 0);
    if (!item) return MV_NOT_FOUND;
    MessageNode *node = item->head;
    if (!node) return MV_QUEUE_EMPTY;
    item->head = node->next;
    if (!item->head) item->tail = NULL;
    item->messages--;
    sat_inc(&p->messages_received);
    if (!p->queued_messages_saturated && p->queued_messages) --p->queued_messages;
    *message = node->message;
    free(node);
    return MV_OK;
}

MvResult mv_process_message_count(MvContext *ctx, MvProcessId id, size_t *count)
{
    if (!ctx || !count) return MV_INVALID_ARGUMENT;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item) return MV_NOT_FOUND;
    *count = item->messages;
    return MV_OK;
}

static int descendant(Process *item, MvProcessId id)
{
    /* A live process has only live owners. Owner links of dead nodes are not
     * retained for history and must not be followed from a dead process. */
    for (Genealogy *owner = item->lineage->owner; owner; owner = owner->owner)
        if (owner->id == id) return 1;
    return 0;
}

/* Owners always precede their children in creation order. */
static void kill_owned(MvProcesses *p, MvProcessId id)
{
    Process *root = find(p, id, 1);
    if (!root || root->killed) return;
    root->killed = 1;
    queued_messages_remove(p, root);
    sat_inc(&p->logical_deaths);
    if (p->live_processes) --p->live_processes;
    status_remove(p, root);
    root->lineage->terminating = 1;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->killed && item->attached && item->lineage->owner &&
            item->lineage->owner->terminating) {
            item->killed = 1;
            queued_messages_remove(p, item);
            sat_inc(&p->logical_deaths);
            if (p->live_processes) --p->live_processes;
            status_remove(p, item);
            item->lineage->terminating = 1;
        }
    }
}

static void
apply_signal(MvProcesses *p, Process *item, MvSignal signal)
{
    if (item->killed) return;
    switch (signal) {
    case MV_SIGNAL_SLEEP: status_change(p, item, MV_PROCESS_SLEEPING); break;
    case MV_SIGNAL_FREEZE: status_change(p, item, MV_PROCESS_FROZEN); break;
    case MV_SIGNAL_WAKEUP: status_change(p, item, MV_PROCESS_RUNNING); break;
    case MV_SIGNAL_KILL: kill_owned(p, item->id); break;
    }
}

/* No callback or cleanup runs while this snapshot is built or applied. */
static MvResult
signal_tree_snapshot(MvProcesses *p, MvProcessId root, MvSignal signal, int creation)
{
    size_t count = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->id || item->killed) continue;
        if (creation ? created_under(item->lineage, root) :
                       (item->id == root || descendant(item, root))) ++count;
    }
    if (count > SIZE_MAX / sizeof(size_t)) return MV_OVERFLOW;
    size_t *targets = count ? malloc(count * sizeof(*targets)) : NULL;
    if (count && !targets) return MV_OUT_OF_MEMORY;
    size_t next = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->id || item->killed) continue;
        if (creation ? created_under(item->lineage, root) :
                       (item->id == root || descendant(item, root))) targets[next++] = i;
    }
    for (size_t i = 0; i < count; ++i)
        apply_signal(p, &p->items[targets[i]], signal);
    free(targets);
    return MV_OK;
}

MvResult mv_process_signal(MvContext *ctx, MvProcessId id, MvSignal signal, int tree)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || signal < MV_SIGNAL_SLEEP || signal > MV_SIGNAL_KILL) return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    Process *item = find(p, id, 0);
    if (!item) return MV_NOT_FOUND;
    if (tree) return signal_tree_snapshot(p, id, signal, 0);
    apply_signal(p, item, signal);
    return MV_OK;
}

MvResult mv_process_kill(MvContext *ctx, MvProcessRef ref, int *killed)
{
    MvProcesses *p = mv_context_processes(ctx);
    MvProcessId id;
    if (!p || !killed) return MV_INVALID_ARGUMENT;
    MvResult result = mv_process_ref_resolve(ctx, ref, &id);
    if (result != MV_OK) return result;
    if (p->closing) return MV_BUSY;
    if (!find(p, id, 0)) {
        *killed = 0;
        return MV_OK;
    }
    kill_owned(p, id);
    *killed = 1;
    return MV_OK;
}

MvResult mv_process_priority(MvContext *ctx, MvProcessId id, int64_t *priority)
{
    if (!ctx || !priority) return MV_INVALID_ARGUMENT;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item) return MV_NOT_FOUND;
    *priority = item->priority;
    return MV_OK;
}

MvResult mv_process_set_priority(MvContext *ctx, MvProcessId id, int64_t priority)
{
    if (!ctx) return MV_INVALID_ARGUMENT;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item) return MV_NOT_FOUND;
    item->priority = priority;
    return MV_OK;
}

MvResult mv_process_set_type(MvContext *ctx, MvProcessId id, uint64_t type)
{
    if (!ctx) return MV_INVALID_ARGUMENT;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item) return MV_NOT_FOUND;
    item->type = type;
    return MV_OK;
}

MvResult mv_process_status(MvContext *ctx, MvProcessId id, MvProcessStatus *status)
{
    if (!ctx || !status) return MV_INVALID_ARGUMENT;
    Process *item = find(mv_context_processes(ctx), id, 0);
    if (!item) return MV_NOT_FOUND;
    *status = item->status;
    return MV_OK;
}

MvResult
mv_process_z(MvContext *ctx, MvProcessRef reference, double *out)
{
    if (!out)
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    *out = item->z;
    return MV_OK;
}

MvResult
mv_process_set_z(MvContext *ctx, MvProcessRef reference, double z)
{
    if (!isfinite(z))
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    item->z = z;
    return MV_OK;
}

MvResult
mv_process_position(MvContext *ctx, MvProcessRef reference, double *x, double *y)
{
    if (!x || !y || x == y)
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    *x = item->x;
    *y = item->y;
    return MV_OK;
}

MvResult
malvado_process_position_set(MvContext *ctx, MvProcessRef reference, double x, double y)
{
    if (!isfinite(x) || !isfinite(y))
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    item->x = x;
    item->y = y;
    return MV_OK;
}

MvResult
mv_process_set_position(MvContext *ctx, MvProcessRef reference, double x, double y)
{
    return malvado_process_position_set(ctx, reference, x, y);
}

MvResult
mv_process_angle(MvContext *ctx, MvProcessRef reference, double *out)
{
    if (!out)
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    *out = item->angle;
    return MV_OK;
}

MvResult
mv_process_set_angle(MvContext *ctx, MvProcessRef reference, double value)
{
    if (!isfinite(value))
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    item->angle = value;
    return MV_OK;
}

MvResult
mv_process_scale(MvContext *ctx, MvProcessRef reference, double *out)
{
    if (!out)
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    *out = item->scale;
    return MV_OK;
}

MvResult
mv_process_set_scale(MvContext *ctx, MvProcessRef reference, double value)
{
    if (!isfinite(value))
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    item->scale = value;
    return MV_OK;
}

MvResult
mv_process_alpha(MvContext *ctx, MvProcessRef reference, double *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    *out = item->alpha;
    return MV_OK;
}

MvResult
mv_process_set_alpha(MvContext *ctx, MvProcessRef reference, double value)
{
    if (!isfinite(value) || value < 0 || value > 1) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    item->alpha = value;
    return MV_OK;
}

MvResult
mv_process_tint(MvContext *ctx, MvProcessRef reference, MvColor *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    *out = item->tint;
    return MV_OK;
}

MvResult
mv_process_set_tint(MvContext *ctx, MvProcessRef reference, MvColor value)
{
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    item->tint = value;
    return MV_OK;
}

MvResult
mv_process_blend(MvContext *ctx, MvProcessRef reference, MvBlend *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    *out = item->blend;
    return MV_OK;
}

MvResult
mv_process_set_blend(MvContext *ctx, MvProcessRef reference, MvBlend value)
{
    if (value < MV_BLEND_ALPHA || value > MV_BLEND_MULTIPLY) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK) return result;
    item->blend = value;
    return MV_OK;
}

static int
draw_info_less(MvProcessDrawInfo left, MvProcessDrawInfo right)
{
    return left.z < right.z || (left.z == right.z && left.id < right.id);
}

/* In-place heap sort keeps the buffer query allocation-free on every libc.
 * The unique creation ID makes equal-depth ordering deterministic. */
static void
draw_sift_down(MvProcessDrawInfo *items, size_t count, size_t root)
{
    while (root < count / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < count && draw_info_less(items[child], items[child + 1]))
            ++child;
        if (!draw_info_less(items[root], items[child]))
            return;
        MvProcessDrawInfo swap = items[root];
        items[root] = items[child];
        items[child] = swap;
        root = child;
    }
}

static void
sort_draw_info(MvProcessDrawInfo *items, size_t count)
{
    for (size_t root = count / 2; root > 0; --root)
        draw_sift_down(items, count, root - 1);
    for (size_t end = count; end > 1; --end) {
        MvProcessDrawInfo swap = items[0];
        items[0] = items[end - 1];
        items[end - 1] = swap;
        draw_sift_down(items, end - 1, 0);
    }
}

MvResult
mv_process_draw_order(MvContext *ctx, MvProcessDrawInfo *out, size_t capacity, size_t *total)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !total || (capacity && !out))
        return MV_INVALID_ARGUMENT;
    size_t count = 0;
    for (size_t i = 0; i < p->count; ++i)
        if (!p->items[i].killed && p->items[i].status != MV_PROCESS_SLEEPING)
            ++count;
    *total = count;
    if (!capacity)
        return MV_OK;
    if (capacity < count)
        return MV_BUFFER_TOO_SMALL;
    size_t index = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->killed && item->status != MV_PROCESS_SLEEPING)
            out[index++] = (MvProcessDrawInfo){item->id, item->z};
    }
    if (count > 1)
        sort_draw_info(out, count);
    return MV_OK;
}

MvResult
mv_process_info(MvContext *ctx, MvProcessRef reference, MvProcessInfo *out)
{
    if (!out)
        return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = resolve_live_process(ctx, reference, &item);
    if (result != MV_OK)
        return result;
    *out = (MvProcessInfo){item->id, item->parent, item->type, item->priority,
                           item->status, item->messages, item->creator_id, item->attached};
    return MV_OK;
}

size_t mv_process_count(const MvContext *ctx)
{
    MvProcesses *p = mv_context_processes((MvContext *)ctx);
    size_t count = 0;
    if (p) for (size_t i = 0; i < p->count; ++i) count += !p->items[i].killed;
    return count;
}

MvResult mv_process_snapshot(MvContext *ctx, MvProcessInfo *out, size_t capacity, size_t *total)
{
    return mv_process_find(ctx, 0, out, capacity, total);
}

MvResult mv_process_find(MvContext *ctx, uint64_t type, MvProcessInfo *out,
                         size_t capacity, size_t *total)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !total || (capacity && !out)) return MV_INVALID_ARGUMENT;
    size_t count = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (item->killed || !item->id || (type && item->type != type)) continue;
        if (count < capacity)
            out[count] = (MvProcessInfo){item->id, item->parent, item->type, item->priority,
                                         item->status, item->messages, item->creator_id, item->attached};
        ++count;
    }
    *total = count;
    return MV_OK;
}

static MvResult
snapshot_owned(MvContext *ctx, MvProcessId owner, uint64_t type, MvProcessInfo *out,
               size_t capacity, size_t *total, int recursive)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !owner || !total || (capacity && !out)) return MV_INVALID_ARGUMENT;
    if (!find(p, owner, 0)) return MV_NOT_FOUND;
    size_t count = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->id || item->killed || (type && item->type != type)) continue;
        if (recursive ? !descendant(item, owner) : item->parent != owner) continue;
        if (count < capacity)
            out[count] = (MvProcessInfo){item->id, item->parent, item->type, item->priority,
                                         item->status, item->messages, item->creator_id, item->attached};
        ++count;
    }
    *total = count;
    return MV_OK;
}

MvResult
mv_process_children(MvContext *ctx, MvProcessId owner, uint64_t type,
                    MvProcessInfo *out, size_t capacity, size_t *total)
{
    return snapshot_owned(ctx, owner, type, out, capacity, total, 0);
}

MvResult
mv_process_descendants(MvContext *ctx, MvProcessId owner, uint64_t type,
                       MvProcessInfo *out, size_t capacity, size_t *total)
{
    return snapshot_owned(ctx, owner, type, out, capacity, total, 1);
}

MvResult
mv_process_lineage_snapshot(MvContext *ctx, MvLineageInfo *out, size_t capacity, size_t *total)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !total || (capacity && !out)) return MV_INVALID_ARGUMENT;
    Genealogy *node = p->lineage;
    while (node && node->next) node = node->next;
    size_t count = 0;
    for (; node; node = node->previous) {
        if (count < capacity) {
            out[count] = (MvLineageInfo){node->id, node->creator ? node->creator->id : 0,
                                         find(p, node->id, 0) != NULL};
        }
        ++count;
    }
    *total = count;
    return MV_OK;
}

MvResult
mv_process_inspection_snapshot(MvContext *ctx, MvProcessInfo *processes,
                               size_t process_capacity, size_t *process_total,
                               MvLineageInfo *lineage, size_t lineage_capacity,
                               size_t *lineage_total)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !process_total || !lineage_total || process_total == lineage_total ||
        (process_capacity && !processes) || (lineage_capacity && !lineage))
        return MV_INVALID_ARGUMENT;
    size_t processes_needed = mv_process_count(ctx);
    size_t lineage_needed = 0;
    for (Genealogy *node = p->lineage; node; node = node->next) ++lineage_needed;
    *process_total = processes_needed;
    *lineage_total = lineage_needed;
    if (process_capacity < processes_needed || lineage_capacity < lineage_needed)
        return MV_BUFFER_TOO_SMALL;
    size_t copied_processes, copied_lineage;
    (void)mv_process_snapshot(ctx, processes, process_capacity, &copied_processes);
    (void)mv_process_lineage_snapshot(ctx, lineage, lineage_capacity, &copied_lineage);
    return MV_OK;
}

MvResult
mv_process_inspection_capture(MvContext *ctx, MvInspectionHeader *header,
                              MvProcessInfo *processes, size_t process_capacity,
                              size_t *process_total, MvLineageInfo *lineage,
                              size_t lineage_capacity, size_t *lineage_total)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !header) return MV_INVALID_ARGUMENT;
    MvResult result = mv_process_inspection_snapshot(ctx, processes, process_capacity,
                                                     process_total, lineage, lineage_capacity,
                                                     lineage_total);
    if (result == MV_OK)
        *header = (MvInspectionHeader){p->runtime_id, p->ticks};
    return result;
}

static MvResult
snapshot_creation(MvContext *ctx, MvProcessId ancestor, uint64_t type,
                  MvProcessInfo *out, size_t capacity, size_t *total, int direct)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !ancestor || !total || (capacity && !out)) return MV_INVALID_ARGUMENT;
    if (ancestor > p->next_id) return MV_NOT_FOUND;
    size_t count = 0;
    for (size_t i = 0; i < p->count; ++i) {
        Process *item = &p->items[i];
        if (!item->id || item->killed || item->id == ancestor ||
            (type && item->type != type) ||
            (direct ? item->creator_id != ancestor : !created_under(item->lineage, ancestor))) continue;
        if (count < capacity)
            out[count] = (MvProcessInfo){item->id, item->parent, item->type, item->priority,
                                         item->status, item->messages, item->creator_id, item->attached};
        ++count;
    }
    *total = count;
    return MV_OK;
}

MvResult
mv_process_creation_descendants(MvContext *ctx, MvProcessId ancestor, uint64_t type,
                                MvProcessInfo *out, size_t capacity, size_t *total)
{
    return snapshot_creation(ctx, ancestor, type, out, capacity, total, 0);
}

MvResult
mv_process_creation_children(MvContext *ctx, MvProcessId ancestor, uint64_t type,
                             MvProcessInfo *out, size_t capacity, size_t *total)
{
    return snapshot_creation(ctx, ancestor, type, out, capacity, total, 1);
}

MvResult
mv_process_signal_creation_tree(MvContext *ctx, MvProcessId ancestor, MvSignal signal)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p || !ancestor || signal < MV_SIGNAL_SLEEP || signal > MV_SIGNAL_KILL)
        return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    if (ancestor > p->next_id) return MV_NOT_FOUND;
    return signal_tree_snapshot(p, ancestor, signal, 1);
}

static MvResult
current_wait_process(MvContext *ctx, MvProcessId id, Process **out)
{
    if (!ctx || !id || ctx != callback_context || id != callback_process)
        return MV_INVALID_ARGUMENT;
    MvProcesses *p = mv_context_processes(ctx);
    if (p->closing || p->preparing) return MV_BUSY;
    Process *item = &p->items[p->callback_slot];
    if (item->killed || item->id != id) return MV_NOT_FOUND;
    *out = item;
    return MV_OK;
}

static MvResult
wait_deadline(MvContext *ctx, double ms, uint64_t *deadline)
{
    uint64_t span;
    MvResult result = malvado_clock_duration_ticks(malvado_context_rate(ctx), ms, &span);
    if (result != MV_OK) return result;
    if (!span) span = 1;
    uint64_t now = malvado_process_ticks(ctx);
    if (span > UINT64_MAX - now) return MV_OVERFLOW;
    *deadline = now + span;
    return MV_OK;
}

MvResult
mv_process_wait(MvContext *ctx, MvProcessId id, double ms)
{
    Process *item;
    MvResult result = current_wait_process(ctx, id, &item);
    return result == MV_OK ? wait_deadline(ctx, ms, &item->wait_deadline) : result;
}

MvResult
mv_process_wait_deferred(MvContext *ctx, MvProcessId id, double ms, uint64_t *token)
{
    if (!token) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = current_wait_process(ctx, id, &item);
    if (result != MV_OK) return result;
    if (item->deferred_deadline) return MV_BUSY;
    if (item->deferred_token == UINT64_MAX) return MV_OVERFLOW;
    result = wait_deadline(ctx, ms, &item->deferred_deadline);
    if (result == MV_OK) *token = ++item->deferred_token;
    return result;
}

MvResult
mv_process_wait_ready(MvContext *ctx, MvProcessId id, int *ready)
{
    if (!ready) return MV_INVALID_ARGUMENT;
    Process *item;
    MvResult result = current_wait_process(ctx, id, &item);
    if (result != MV_OK) return result;
    *ready = -1;
    if (item->deferred_deadline) {
        *ready = 0;
        if (malvado_process_ticks(ctx) >= item->deferred_deadline) {
            *ready = 1;
            item->deferred_deadline = 0;
        }
    }
    return MV_OK;
}

MvResult
mv_process_wait_cancel(MvContext *ctx, MvProcessId id, uint64_t token)
{
    Process *item;
    MvResult result = current_wait_process(ctx, id, &item);
    if (result == MV_OK && token == item->deferred_token) item->deferred_deadline = 0;
    return result;
}

MvResult mv_process_tick(MvContext *ctx)
{
    MvProcesses *p = mv_context_processes(ctx);
    if (!p) return MV_INVALID_ARGUMENT;
    if (p->busy || p->closing) return MV_BUSY;
    if (p->ticks == UINT64_MAX) return MV_OVERFLOW;
    size_t count = p->count;
    if (count > SIZE_MAX / sizeof(MalvadoScheduleItem)) return MV_OVERFLOW;
    MalvadoScheduleItem *order = count ? malloc(count * sizeof(*order)) : NULL;
    if (count && !order) return MV_OUT_OF_MEMORY;
    p->busy = 1;
    ++p->ticks;
    MvContext *previous_context = callback_context;
    MvProcessId previous_process = callback_process;
    callback_context = NULL;
    callback_process = 0;
    p->ended_count = 0;
    for (size_t i = 0; i < count; ++i) order[i] = (MalvadoScheduleItem){i, p->items[i].priority};
    malvado_schedule_sort(order, count);
    MvResult result = MV_OK;
    for (size_t i = 0; i < count; ++i) {
        size_t slot = order[i].slot;
        Process *item = &p->items[slot];
        if (item->killed || item->status != MV_PROCESS_RUNNING) continue;
        if (item->wait_deadline > p->ticks) continue;
        item->wait_deadline = 0;
        MvProcessStep step = item->step;
        MvProcessId id = item->id;
        void *user = item->user;
        /* Spawning can move the array but cannot change slot indices until
         * cleanup. The wait gate can use this index without searching. */
        p->callback_slot = slot;
        callback_context = ctx;
        callback_process = id;
        MvStepResult outcome = step(ctx, id, user);
        callback_context = NULL;
        callback_process = 0;
        sat_inc(&p->native_callbacks);
        /* A callback may spawn and reallocate the array. */
        if (outcome != MV_STEP_YIELD) {
            if (!p->items[slot].killed)
                p->items[slot].reason = outcome == MV_STEP_DONE ? MV_END_RETURNED : MV_END_ERROR;
            kill_owned(p, id);
        }
        if (outcome != MV_STEP_YIELD && outcome != MV_STEP_DONE) {
            result = MV_PROCESS_ERROR;
            break;
        }
    }
    free(order);
    /* Destructors can spawn; remove each killed process before calling one. */
    for (;;) {
        size_t i = 0;
        while (i < p->count && (!p->items[i].killed || !p->items[i].id)) ++i;
        if (i == p->count) break;
        MvProcessId id = p->items[i].id;
        MvProcessDestroy destroy = p->items[i].destroy;
        void *user = p->items[i].user;
        MessageNode *node = p->items[i].head;
        queued_messages_remove(p, &p->items[i]);
        Genealogy *lineage = p->items[i].lineage;
        p->ended[p->ended_count++] = (EndedProcess){p->items[i].id, p->items[i].reason};
        retire_handles(p, &p->items[i]);
        p->items[i].id = 0;
        p->items[i].lineage = NULL;
        lineage->alive = 0;
        p->items[i].destroy = NULL;
        p->items[i].head = p->items[i].tail = NULL;
        while (node) {
            MessageNode *next = node->next;
            mv_message_release(&node->message);
            free(node);
            node = next;
        }
        if (p->lifecycle && p->lifecycle->retire_early)
            p->lifecycle->retire_early(p->composition, ctx, id);
        p->cleanup_lineage = lineage;
        if (destroy) destroy(user);
        release_owned_resources(p, lineage->id);
        if (p->lifecycle && p->lifecycle->retire_late)
            p->lifecycle->retire_late(p->composition, id);
        p->cleanup_lineage = NULL;
        prune_lineage(p, lineage);
    }
    for (size_t i = 0; i < p->count; ++i)
        if (p->items[i].parent && !find(p, p->items[i].parent, 0)) p->items[i].parent = 0;
    size_t write = 0;
    for (size_t i = 0; i < p->count; ++i)
        if (p->items[i].id) p->items[write++] = p->items[i];
    p->count = write;
    if (p->lifecycle && p->lifecycle->end_tick) {
        MvResult end_result = p->lifecycle->end_tick(p->composition, ctx, p->ticks);
        if (end_result != MV_OK) result = end_result;
    }
    p->busy = 0;
    callback_context = previous_context;
    callback_process = previous_process;
    return result;
}

MvResult
mv_diagnostic_snapshot(MvContext *ctx, MvDiagnosticSnapshot *out)
{
    if (!ctx || !out || out->size != sizeof(*out) || out->version != 1)
        return MV_INVALID_ARGUMENT;
    MvProcesses *p = mv_context_processes(ctx);
    if (!p) return MV_INVALID_ARGUMENT;
    if (p->closing) return MV_BUSY;
    MvDiagnosticSnapshot snapshot = {0};
    snapshot.size = sizeof(snapshot);
    snapshot.version = 1;
    snapshot.runtime = p->runtime_id;
    snapshot.planned_ticks = mv_context_ticks(ctx);
    snapshot.actual_ticks = p->ticks;
    snapshot.dropped_seconds = mv_context_dropped_seconds(ctx);
    snapshot.successful_publications = p->publications;
    snapshot.logical_deaths = p->logical_deaths;
    snapshot.status_changes = p->status_changes;
    snapshot.native_callbacks = p->native_callbacks;
    snapshot.messages_enqueued = p->messages_enqueued;
    snapshot.messages_received = p->messages_received;
    snapshot.live_processes = p->live_processes;
    snapshot.running_processes = p->running_processes;
    snapshot.sleeping_processes = p->sleeping_processes;
    snapshot.frozen_processes = p->frozen_processes;
    snapshot.queued_messages = p->queued_messages;
    snapshot.owned_resources = p->owned_resources;
    snapshot.retained_resource_references = p->retained_resource_references;
    if (malvado_context_retained_commands(ctx, &snapshot.retained_commands)) {
        snapshot.availability |= MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE;
    }
    snapshot.timestamp_available = malvado_monotonic_time_ms(&snapshot.monotonic_time_ms);
    snapshot.callback_active = callback_context == ctx;
    snapshot.current_process = snapshot.callback_active ? callback_process : 0;
    snapshot.availability |= MV_DIAGNOSTIC_CORE_AVAILABLE;
    *out = snapshot;
    return MV_OK;
}
