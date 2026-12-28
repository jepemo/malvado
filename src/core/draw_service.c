/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ___ | | _ _ ____  _  | | ___
 * | || || |/ _  | |/ | |___ \| | | |/ _ \
 * | || || ( ( | | |  \ ( (_| | |_| |
 * |_||_||_|\_||_|_|\_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "draw_service.h"
#include "draw_geometry.h"
#include "process_manager.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

struct DrawNode {
    struct DrawNode *next;
    MvStoredDraw value;
};

typedef struct {
    MvProcessId id;
    DrawNode *head, *tail;
    size_t count;
} DrawEntry;

struct MvDrawService {
    DrawEntry *entries;
    size_t count, capacity;
    uint64_t command_count;
};

uint64_t
malvado_draw_service_command_count(const MvDrawService *service)
{
    return service ? service->command_count : 0;
}

static size_t
entry_hash(MvProcessId id)
{
    uint64_t value = id;
    value ^= value >> 30;
    value *= UINT64_C(0xbf58476d1ce4e5b9);
    value ^= value >> 27;
    value *= UINT64_C(0x94d049bb133111eb);
    value ^= value >> 31;
    return (size_t)value;
}

static size_t
entry_index(const MvDrawService *service, MvProcessId id, int *found)
{
    if (!service || !service->capacity) {
        *found = 0;
        return 0;
    }
    size_t mask = service->capacity - 1;
    size_t index = entry_hash(id) & mask;
    for (size_t probes = 0; probes < service->capacity; ++probes) {
        MvProcessId current = service->entries[index].id;
        if (!current) {
            *found = 0;
            return index;
        }
        if (current == id) {
            *found = 1;
            return index;
        }
        index = (index + 1) & mask;
    }
    *found = 0;
    return index;
}

static MvResult
grow_entries(MvDrawService *service, size_t capacity)
{
    if (!capacity || (capacity & (capacity - 1)) ||
        capacity > SIZE_MAX / sizeof(*service->entries))
        return MV_OVERFLOW;
    DrawEntry *entries = calloc(capacity, sizeof(*entries));
    if (!entries) return MV_OUT_OF_MEMORY;
    size_t mask = capacity - 1;
    for (size_t i = 0; i < service->capacity; ++i) {
        DrawEntry entry = service->entries[i];
        if (!entry.id) continue;
        size_t index = entry_hash(entry.id) & mask;
        while (entries[index].id) index = (index + 1) & mask;
        entries[index] = entry;
    }
    free(service->entries);
    service->entries = entries;
    service->capacity = capacity;
    return MV_OK;
}

static void
release_nodes(DrawNode *node)
{
    while (node) {
        DrawNode *next = node->next;
        free((void *)node->value.text);
        if (node->value.destroy) node->value.destroy(node->value.data);
        free(node);
        node = next;
    }
}

static DrawNode *
detach_entry(MvDrawService *service, MvProcessId id)
{
    int found;
    size_t index = entry_index(service, id, &found);
    if (!found) return NULL;
    DrawNode *nodes = service->entries[index].head;
    if (service->command_count >= service->entries[index].count)
        service->command_count -= service->entries[index].count;
    else
        service->command_count = 0;
    size_t mask = service->capacity - 1;
    size_t hole = index;
    size_t scan = (hole + 1) & mask;
    while (service->entries[scan].id) {
        size_t home = entry_hash(service->entries[scan].id) & mask;
        if (((scan - home) & mask) > ((hole - home) & mask)) {
            service->entries[hole] = service->entries[scan];
            hole = scan;
        }
        scan = (scan + 1) & mask;
    }
    service->entries[hole] = (DrawEntry){0};
    --service->count;
    return nodes;
}

DrawNode *
malvado_draw_service_detach(MvDrawService *service, MvProcessId id)
{
    return service ? detach_entry(service, id) : NULL;
}

void
malvado_draw_service_release(DrawNode *commands)
{
    release_nodes(commands);
}

static MvDrawService *
malvado_draw_service_create(void)
{
    return calloc(1, sizeof(MvDrawService));
}

void
malvado_draw_service_destroy(MvDrawService *service)
{
    if (!service) return;
    for (size_t i = 0; i < service->capacity; ++i) {
        DrawNode *nodes = service->entries[i].head;
        service->entries[i] = (DrawEntry){0};
        release_nodes(nodes);
    }
    free(service->entries);
    free(service);
}

static MvResult
malvado_draw_service_count(MvDrawService *service, MvProcessId id, size_t *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    int found;
    size_t index = entry_index(service, id, &found);
    *out = found ? service->entries[index].count : 0;
    return MV_OK;
}

static MvResult
malvado_draw_service_clear(MvDrawService *service, MvProcessId id)
{
    if (service) release_nodes(detach_entry(service, id));
    return MV_OK;
}

static MvResult
malvado_draw_service_append(MvDrawService **service_pointer, MvProcessId id,
                            MvStoredDraw command)
{
    if (!service_pointer) return MV_INVALID_ARGUMENT;
    DrawNode *node = malloc(sizeof(*node));
    if (!node) return MV_OUT_OF_MEMORY;
    *node = (DrawNode){.value = command};
    if (command.text) {
        size_t length = strlen(command.text);
        if (length == SIZE_MAX) { free(node); return MV_OVERFLOW; }
        char *copy = malloc(length + 1);
        if (!copy) { free(node); return MV_OUT_OF_MEMORY; }
        memcpy(copy, command.text, length + 1);
        node->value.text = copy;
    }

    MvDrawService *service = *service_pointer;
    int created = service == NULL;
    if (created) {
        service = malvado_draw_service_create();
        if (!service) {
            free((void *)node->value.text);
            free(node);
            return MV_OUT_OF_MEMORY;
        }
    }
    int found;
    size_t index = entry_index(service, id, &found);
    if (found && service->entries[index].count == SIZE_MAX) {
        free((void *)node->value.text);
        free(node);
        return MV_OVERFLOW;
    }
    if (!found && service->count >= service->capacity / 2) {
        if (service->capacity > SIZE_MAX / 2 / sizeof(*service->entries)) {
            free((void *)node->value.text);
            free(node);
            if (created) free(service);
            return MV_OVERFLOW;
        }
        size_t capacity = service->capacity ? service->capacity * 2 : 8;
        MvResult result = grow_entries(service, capacity);
        if (result != MV_OK) {
            free((void *)node->value.text);
            free(node);
            if (created) free(service);
            return result;
        }
        index = entry_index(service, id, &found);
    }
    if (!found) {
        service->entries[index] = (DrawEntry){.id = id};
        ++service->count;
    }
    DrawEntry *entry = &service->entries[index];
    if (entry->tail) entry->tail->next = node;
    else entry->head = node;
    entry->tail = node;
    ++entry->count;
    if (service->command_count != UINT64_MAX) ++service->command_count;
    if (created) *service_pointer = service;
    return MV_OK;
}

static MvResult
malvado_draw_service_visit(MvDrawService *service, MvProcessId id,
                           MvDrawVisitor visit, void *user)
{
    if (!visit) return MV_INVALID_ARGUMENT;
    int found;
    size_t index = entry_index(service, id, &found);
    if (found)
        for (DrawNode *node = service->entries[index].head; node; node = node->next)
            visit(&node->value, user);
    return MV_OK;
}

static MvResult
resolve_service(MvContext *ctx, MvProcessRef reference, MvProcessId *id,
                MvDrawService ***slot)
{
    MvResult result = malvado_process_resolve_live(ctx, reference, id);
    if (result != MV_OK) return result;
    *slot = malvado_process_draw_service_slot(ctx);
    return *slot ? MV_OK : MV_INVALID_ARGUMENT;
}

MvResult
mv_process_draw_count(MvContext *ctx, MvProcessRef reference, size_t *out)
{
    if (!out) return MV_INVALID_ARGUMENT;
    MvProcessId id;
    MvDrawService **slot;
    MvResult result = resolve_service(ctx, reference, &id, &slot);
    return result == MV_OK ? malvado_draw_service_count(*slot, id, out) : result;
}

MvResult
mv_process_draw_clear(MvContext *ctx, MvProcessRef reference)
{
    MvProcessId id;
    MvDrawService **slot;
    MvResult result = resolve_service(ctx, reference, &id, &slot);
    return result == MV_OK ? malvado_draw_service_clear(*slot, id) : result;
}

MvResult
malvado_process_draw_owned(MvContext *ctx, MvProcessRef reference, MvStoredDraw command)
{
    MvProcessId id;
    MvDrawService **slot;
    MvResult result = resolve_service(ctx, reference, &id, &slot);
    return result == MV_OK ? malvado_draw_service_append(slot, id, command) : result;
}

/* Take a prepared command, and release it if the process cannot keep it. */
static MvResult
append_prepared(MvContext *ctx, MvProcessRef reference, MvStoredDraw *command,
                MvResult prepared)
{
    if (prepared != MV_OK) return prepared;
    if (command->kind == MV_STORED_MESH && !command->data) {
        MvProcessId id;
        return malvado_process_resolve_live(ctx, reference, &id);
    }
    MvResult result = malvado_process_draw_owned(ctx, reference, *command);
    if (result != MV_OK && command->destroy) command->destroy(command->data);
    return result;
}

MvResult
malvado_process_draw_visit(MvContext *ctx, MvProcessRef reference,
                           MvDrawVisitor visit, void *user)
{
    if (!visit) return MV_INVALID_ARGUMENT;
    MvProcessId id;
    MvDrawService **slot;
    MvResult result = resolve_service(ctx, reference, &id, &slot);
    return result == MV_OK ? malvado_draw_service_visit(*slot, id, visit, user) : result;
}

MvResult
mv_process_draw_box(MvContext *ctx, MvProcessRef reference, int x, int y,
                    int width, int height, int filled, MvColor color)
{
    if (width <= 0 || height <= 0 || (filled != 0 && filled != 1) ||
        (int64_t)x + width > INT_MAX || (int64_t)y + height > INT_MAX)
        return MV_INVALID_ARGUMENT;
    return malvado_process_draw_owned(ctx, reference, (MvStoredDraw){.kind = MV_STORED_BOX,
        .x = x, .y = y, .width = width, .height = height, .filled = filled, .color = color});
}

MvResult
mv_process_draw_circle(MvContext *ctx, MvProcessRef reference, int x, int y,
                       int radius, int filled, MvColor color)
{
    if (radius <= 0 || (filled != 0 && filled != 1) ||
        (int64_t)x + radius > INT_MAX || (int64_t)x - radius < INT_MIN ||
        (int64_t)y + radius > INT_MAX || (int64_t)y - radius < INT_MIN)
        return MV_INVALID_ARGUMENT;
    return malvado_process_draw_owned(ctx, reference, (MvStoredDraw){.kind = MV_STORED_CIRCLE,
        .x = x, .y = y, .radius = radius, .filled = filled, .color = color});
}

MvResult
mv_process_draw_line(MvContext *ctx, MvProcessRef reference, int x1, int y1,
                     int x2, int y2, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_line(&command, x1, y1, x2, y2, thickness, color));
}

MvResult
mv_process_draw_point(MvContext *ctx, MvProcessRef reference, int x, int y, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_point(&command, x, y, color));
}

MvResult
mv_process_draw_rect(MvContext *ctx, MvProcessRef reference, int x, int y,
                     int width, int height, double radius, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_rect(&command, x, y, width, height, radius, filled, thickness, color));
}

MvResult
mv_process_draw_circle_styled(MvContext *ctx, MvProcessRef reference, int x, int y,
                              int radius, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_circle(&command, x, y, radius, filled, thickness, color));
}

MvResult
mv_process_draw_triangle(MvContext *ctx, MvProcessRef reference, int x1, int y1,
                         int x2, int y2, int x3, int y3, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_triangle(&command, x1, y1, x2, y2, x3, y3, filled, thickness, color));
}

MvResult
mv_process_draw_ellipse(MvContext *ctx, MvProcessRef reference, int x, int y,
                        int radius_x, int radius_y, double angle, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_ellipse(&command, x, y, radius_x, radius_y, angle, filled, thickness, color));
}

MvResult
mv_process_draw_polygon(MvContext *ctx, MvProcessRef reference, const MvDrawPoint *points,
                        size_t count, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_polygon(&command, points, count, filled, thickness, color));
}

MvResult
mv_process_draw_polyline(MvContext *ctx, MvProcessRef reference, const MvDrawPoint *points,
                         size_t count, int closed, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_polyline(&command, points, count, closed, thickness, color));
}

MvResult
mv_process_draw_arc(MvContext *ctx, MvProcessRef reference, int x, int y,
                    int radius, double start, double sweep, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_arc(&command, x, y, radius, start, sweep, thickness, color));
}

MvResult
mv_process_draw_sector(MvContext *ctx, MvProcessRef reference, int x, int y,
                       int radius, double start, double sweep, int filled, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_sector(&command, x, y, radius, start, sweep, filled, thickness, color));
}

MvResult
mv_process_draw_bezier(MvContext *ctx, MvProcessRef reference, const MvDrawPoint *points,
                       size_t count, double thickness, MvColor color)
{
    MvStoredDraw command;
    return append_prepared(ctx, reference, &command,
        malvado_prepare_bezier(&command, points, count, thickness, color));
}

MvResult
mv_process_draw_text(MvContext *ctx, MvProcessRef reference, const char *text,
                     int x, int y, int size, MvColor color)
{
    return mv_process_draw_text_aligned(ctx, reference, text, x, y, size,
                                        MV_TEXT_ALIGN_LEFT, color);
}

MvResult
mv_process_draw_text_aligned(MvContext *ctx, MvProcessRef reference, const char *text,
                             int x, int y, int size, int alignment, MvColor color)
{
    if (!text || alignment < MV_TEXT_ALIGN_LEFT || alignment > MV_TEXT_ALIGN_RIGHT)
        return MV_INVALID_ARGUMENT;
    return malvado_process_draw_owned(ctx, reference, (MvStoredDraw){.kind = MV_STORED_TEXT,
        .x = x, .y = y, .size = size, .alignment = alignment, .color = color, .text = text});
}
