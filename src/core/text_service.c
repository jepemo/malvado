/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ___ | | _ _ ____  _  | | ___
 * | || || |/ _  | |/ | |___ \| | | |/ _ \
 * | || || ( ( | | |  \ ( (_| | |_| |
 * |_||_||_||\_||_|\_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "text_service.h"
#include "process_manager.h"
#include <limits.h>
#include <stdlib.h>

typedef struct TextEntry {
    struct TextEntry *next;
    uint64_t id;
    MvProcessId owner;
    MvText *text;
    void *data;
    MvResourceDestroy destroy;
    MvTextDraw draw;
} TextEntry;

struct MvTextService {
    TextEntry *entries;
    uint64_t last_id;
};

static TextEntry *
find_entry(MvTextService *service, uint64_t id)
{
    for (TextEntry *entry = service ? service->entries : NULL; entry; entry = entry->next)
        if (entry->id == id) return entry;
    return NULL;
}

static void
release_entry(TextEntry *entry)
{
    if (entry->destroy) entry->destroy(entry->data);
    mv_text_destroy(entry->text);
    free(entry);
}

static void
remove_entries(MvTextService *service, MvProcessId owner, int all)
{
    if (!service) return;
    TextEntry **link = &service->entries;
    while (*link) {
        TextEntry *entry = *link;
        if (all || entry->owner == owner) {
            *link = entry->next;
            release_entry(entry);
        } else link = &entry->next;
    }
}

void
malvado_text_service_retire(MvTextService *service, MvProcessId owner)
{
    remove_entries(service, owner, 0);
}

void
malvado_text_service_destroy(MvTextService *service)
{
    if (!service) return;
    remove_entries(service, 0, 1);
    free(service);
}

MvResult
mv_text_entry_create(MvContext *ctx, const MvProcessRef *owner, const char *value,
                     int x, int y, int alignment, uint64_t *out)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || !out || !value || alignment < 0 || alignment > 2)
        return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    MvProcessId owner_id = 0;
    if (owner) {
        MvResult result = malvado_process_resolve_live(ctx, *owner, &owner_id);
        if (result != MV_OK) return result;
    }
    if (*slot && (*slot)->last_id == INT64_MAX) return MV_OVERFLOW;
    TextEntry *entry = calloc(1, sizeof(*entry));
    if (!entry) return MV_OUT_OF_MEMORY;
    MvResult result = mv_text_create(value, x, y, alignment, &entry->text);
    if (result != MV_OK) {
        free(entry);
        return result;
    }
    if (!*slot) {
        *slot = calloc(1, sizeof(**slot));
        if (!*slot) {
            mv_text_destroy(entry->text);
            free(entry);
            return MV_OUT_OF_MEMORY;
        }
    }
    entry->owner = owner_id;
    entry->id = ++(*slot)->last_id;
    TextEntry **tail = &(*slot)->entries;
    while (*tail) tail = &(*tail)->next;
    *tail = entry;
    *out = entry->id;
    return MV_OK;
}

MvResult
mv_text_entry_update(MvContext *ctx, uint64_t id, const char *value,
                     int x, int y, int alignment)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || !value || alignment < 0 || alignment > 2) return MV_INVALID_ARGUMENT;
    TextEntry *entry = find_entry(*slot, id);
    if (!entry) return MV_NOT_FOUND;
    return mv_text_update(entry->text, value, x, y, alignment);
}

MvResult
mv_text_entry_read(MvContext *ctx, uint64_t id, const char **value,
                   int *x, int *y, int *alignment)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || !value || !x || !y || !alignment) return MV_INVALID_ARGUMENT;
    TextEntry *entry = find_entry(*slot, id);
    if (!entry) return MV_NOT_FOUND;
    return mv_text_read(entry->text, value, x, y, alignment);
}

MvResult
mv_text_entry_remove(MvContext *ctx, uint64_t id)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot) return MV_INVALID_ARGUMENT;
    TextEntry **link = *slot ? &(*slot)->entries : NULL;
    while (link && *link && (*link)->id != id) link = &(*link)->next;
    if (!link || !*link) return MV_NOT_FOUND;
    TextEntry *entry = *link;
    *link = entry->next;
    release_entry(entry);
    return MV_OK;
}

MvResult
malvado_text_entry_bind(MvContext *ctx, uint64_t id, void *data,
                        MvResourceDestroy destroy, MvTextDraw draw)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || ((data || destroy || draw) && (!data || !destroy || !draw)))
        return MV_INVALID_ARGUMENT;
    TextEntry *entry = find_entry(*slot, id);
    if (!entry) return MV_NOT_FOUND;
    if (entry->destroy) entry->destroy(entry->data);
    entry->data = data;
    entry->destroy = destroy;
    entry->draw = draw;
    return MV_OK;
}

MvResult
malvado_text_entry_binding(MvContext *ctx, uint64_t id, MvTextDraw draw, void **out)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || !draw || !out) return MV_INVALID_ARGUMENT;
    TextEntry *entry = find_entry(*slot, id);
    if (!entry) return MV_NOT_FOUND;
    *out = entry->draw == draw ? entry->data : NULL;
    return MV_OK;
}

int
malvado_text_entries_draw(MvContext *ctx)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot) return 0;
    for (TextEntry *entry = *slot ? (*slot)->entries : NULL; entry; entry = entry->next)
        if (entry->draw && !entry->draw(entry->data, entry->text)) return 0;
    return 1;
}

MvResult
mv_text_entries(MvContext *ctx, uint64_t *ids, size_t capacity, size_t *required)
{
    MvTextService **slot = malvado_process_text_service_slot(ctx);
    if (!slot || !required || (!ids && capacity)) return MV_INVALID_ARGUMENT;
    size_t count = 0;
    for (TextEntry *entry = *slot ? (*slot)->entries : NULL; entry; entry = entry->next) ++count;
    *required = count;
    if (!ids && !capacity) return MV_OK;
    if (capacity < count) return MV_OVERFLOW;
    size_t i = 0;
    for (TextEntry *entry = *slot ? (*slot)->entries : NULL; entry; entry = entry->next)
        ids[i++] = entry->id;
    return MV_OK;
}
