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
#include "malvado/malvado.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

typedef struct {
    int calls;
    int destroyed;
    int resource_destroyed;
    MvResource *resource;
} State;
static MvProcessId order[4];
static size_t order_count;

static MvStepResult step(MvContext *ctx, MvProcessId id, void *data)
{
    State *state = data;
    ++state->calls;
    order[order_count++] = id;
    if (state->calls == 1) {
        MvMessage message = {.type = MV_MESSAGE_INTEGER, .value.integer = 123};
        assert(mv_process_send(ctx, id, &message) == MV_OK);
        return MV_STEP_YIELD;
    }
    return MV_STEP_DONE;
}

static void destroy(void *data)
{
    ++((State *)data)->destroyed;
}

static void resource_destroy(void *data)
{
    ++*(int *)data;
}

int main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    assert(ctx);
    State low = {0}, high = {0};
    MvProcessId low_id = 0, high_id = 0;
    assert(mv_process_spawn(ctx, 0, 0, step, destroy, &low, &low_id) == MV_OK);
    assert(mv_process_spawn(ctx, 0, 10, step, destroy, &high, &high_id) == MV_OK);
    MvProcessRef ref;
    assert(mv_process_ref_create(ctx, high_id, &ref) == MV_OK);
    MvProcessHandle *handle = NULL;
    assert(mv_process_handle_create(ctx, ref, &handle) == MV_OK);
    assert(mv_resource_create(ctx, &ref, &high.resource_destroyed,
                              resource_destroy, &high.resource) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(low.calls == 1 && high.calls == 1);
    assert(order_count == 2 && order[0] == high_id && order[1] == low_id);
    MvMessage message = {0};
    assert(mv_process_receive(ctx, high_id, &message) == MV_OK);
    assert(message.type == MV_MESSAGE_INTEGER && message.value.integer == 123);
    mv_message_release(&message);
    assert(mv_process_receive(ctx, low_id, &message) == MV_OK);
    assert(message.type == MV_MESSAGE_INTEGER && message.value.integer == 123);
    mv_message_release(&message);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(low.calls == 2 && high.calls == 2 && low.destroyed == 1 && high.destroyed == 1);
    MvProcessHandleInfo info = {0};
    assert(mv_process_handle_snapshot(handle, &info) == MV_OK && !info.alive);
    assert(info.reason == MV_END_RETURNED);
    assert(high.resource_destroyed == 1);
    mv_process_handle_destroy(handle);
    mv_context_destroy(ctx);
    puts("scheduler link fixture passed");
    return 0;
}
