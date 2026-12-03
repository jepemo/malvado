/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define TEST_DUP _dup
#define TEST_DUP2 _dup2
#define TEST_CLOSE _close
#define TEST_FILENO _fileno
#else
#include <unistd.h>
#define TEST_DUP dup
#define TEST_DUP2 dup2
#define TEST_CLOSE close
#define TEST_FILENO fileno
#endif
#include "malvado/malvado.h"
#include "malvado/process.h"

static MvStepResult yield_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}
static MvStepResult done_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_DONE;
}
static MvStepResult error_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_ERROR;
}

static int destroyed;
static void destroy_resource(void *data) { ++destroyed; (void)data; }
static void check_context_diagnostic(MvContext *ctx)
{
    FILE *capture = tmpfile();
    assert(capture);
    fflush(stderr);
    int saved = TEST_DUP(TEST_FILENO(stderr));
    assert(saved >= 0);
    assert(TEST_DUP2(TEST_FILENO(capture), TEST_FILENO(stderr)) >= 0);
    assert(mv_diagnostic_log(ctx, MV_DIAG_INFO, MV_DIAG_ORIGIN_HOST, "context probe", 13) == MV_OK);
    fflush(stderr);
    assert(TEST_DUP2(saved, TEST_FILENO(stderr)) >= 0);
    TEST_CLOSE(saved);
    rewind(capture);
    char record[1024];
    size_t length = fread(record, 1, sizeof(record) - 1, capture);
    record[length] = '\0';
    fclose(capture);
    assert(strstr(record, "[malvado][INFO][host]"));
    assert(strstr(record, "[ctx=") && strstr(record, "[tick=0]"));
    assert(strstr(record, "context probe"));
}
typedef struct {
    MvContext *ctx;
    MvResult set_result, get_result, log_result, snapshot_result;
    MvResult debug_set_result, debug_get_result;
    uint32_t debug_output;
    MvDiagnosticLevel level;
    MvDiagnosticSnapshot output;
    MvDiagnosticSnapshot expected;
} ShutdownProbe;
static void check_shutdown(void *data)
{
    ShutdownProbe *probe = data;
    probe->output = (MvDiagnosticSnapshot){.size = sizeof(probe->output), .version = 1,
        .runtime = {11, 22, 33}};
    probe->expected = probe->output;
    probe->set_result = mv_diagnostic_set_level(probe->ctx, MV_DIAG_OFF);
    probe->get_result = mv_diagnostic_get_level(probe->ctx, &probe->level);
    probe->log_result = mv_diagnostic_log(probe->ctx, MV_DIAG_ERROR,
        MV_DIAG_ORIGIN_HOST, "shutdown", 8);
    probe->snapshot_result = mv_diagnostic_snapshot(probe->ctx, &probe->output);
    probe->debug_output = UINT32_MAX;
    probe->debug_set_result = mv_debug_set(probe->ctx, MV_DEBUG_ALL, MV_DEBUG_ALL);
    probe->debug_get_result = mv_debug_config(probe->ctx, &probe->debug_output);
}

int main(void)
{
    MvContext *selective = mv_process_context_create(10, 1);
    assert(selective);
    MvDiagnosticSnapshot selective_snapshot = {
        .size = sizeof(selective_snapshot), .version = 1
    };
    assert(mv_diagnostic_snapshot(selective, &selective_snapshot) == MV_OK);
    uint32_t debug_flags = UINT32_MAX;
    assert(mv_debug_config(selective, &debug_flags) == MV_OK && debug_flags == MV_DEBUG_DEFAULT);
    assert(mv_debug_set(selective, MV_DEBUG_FPS | MV_DEBUG_BOUNDS,
                        MV_DEBUG_FPS) == MV_OK);
    assert(mv_debug_config(selective, &debug_flags) == MV_OK && debug_flags == MV_DEBUG_FPS);
    assert(mv_debug_set(selective, MV_DEBUG_FPS, MV_DEBUG_STATS) == MV_INVALID_ARGUMENT);
    assert(mv_debug_set(selective, UINT32_C(0x80000000), 0) == MV_INVALID_ARGUMENT);
    assert(mv_debug_config(selective, &debug_flags) == MV_OK && debug_flags == MV_DEBUG_FPS);
    assert(mv_debug_config(selective, NULL) == MV_INVALID_ARGUMENT);
    assert((selective_snapshot.availability & MV_DIAGNOSTIC_CORE_AVAILABLE) != 0);
    assert((selective_snapshot.availability &
            MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE) == 0);
    mv_context_destroy(selective);

    MvContext *ctx = mv_context_create(10, 1);
    MvContext *other = mv_context_create(10, 1);
    assert(ctx && other);
    assert(mv_debug_set(ctx, MV_DEBUG_ALL, MV_DEBUG_COLLIDERS | MV_DEBUG_PROCESS_IDS) == MV_OK);
    debug_flags = 0;
    assert(mv_debug_config(ctx, &debug_flags) == MV_OK &&
           debug_flags == (MV_DEBUG_COLLIDERS | MV_DEBUG_PROCESS_IDS));
    assert(mv_debug_config(other, &debug_flags) == MV_OK && debug_flags == MV_DEBUG_DEFAULT);
    check_context_diagnostic(ctx);
    assert(mv_diagnostic_set_level(ctx, MV_DIAG_ERROR) == MV_OK);
    assert(mv_diagnostic_set_level(ctx, (MvDiagnosticLevel)99) == MV_INVALID_ARGUMENT);
    MvDiagnosticLevel level = MV_DIAG_OFF;
    assert(mv_diagnostic_get_level(ctx, &level) == MV_OK && level == MV_DIAG_ERROR);
    assert(mv_diagnostic_get_level(ctx, NULL) == MV_INVALID_ARGUMENT);
    const unsigned char message_bytes[] = {'a', 0, '\n'};
    assert(mv_diagnostic_log(ctx, MV_DIAG_INFO, MV_DIAG_ORIGIN_HOST, message_bytes,
                             sizeof(message_bytes)) == MV_OK);
    assert(mv_diagnostic_log(ctx, MV_DIAG_ERROR, MV_DIAG_ORIGIN_ENGINE, message_bytes,
                             sizeof(message_bytes)) == MV_OK);
    assert(mv_diagnostic_log(ctx, MV_DIAG_INFO, MV_DIAG_ORIGIN_HOST, NULL, 1) == MV_INVALID_ARGUMENT);

    MvProcessId parent, child;
    assert(mv_process_spawn(ctx, 0, 0, yield_step, NULL, NULL, &parent) == MV_OK);
    assert(mv_process_spawn(ctx, parent, 0, yield_step, NULL, NULL, &child) == MV_OK);
    MvProcessRef parent_ref;
    assert(mv_process_ref_create(ctx, parent, &parent_ref) == MV_OK);
    MvResource *resource;
    assert(mv_resource_create(ctx, &parent_ref, &destroyed, destroy_resource, &resource) == MV_OK);
    assert(mv_resource_retain(resource) == MV_OK);
    MvMessage msg = {.type = MV_MESSAGE_INTEGER, .value.integer = 42}, received;
    assert(mv_process_send(ctx, child, &msg) == MV_OK);
    assert(mv_process_receive(ctx, child, &received) == MV_OK);
    assert(received.value.integer == 42);
    assert(mv_process_signal(ctx, parent, MV_SIGNAL_SLEEP, 0) == MV_OK);
    assert(mv_process_signal(ctx, parent, MV_SIGNAL_WAKEUP, 0) == MV_OK);
    unsigned steps;
    assert(mv_context_advance(ctx, 1.0, &steps) == MV_OK && steps == 1);
    assert(mv_process_tick(ctx) == MV_OK);
    /* A direct scheduler call advances actual, not planner, ticks. */
    assert(mv_process_tick(ctx) == MV_OK);
    MvDiagnosticSnapshot snapshot = {.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_OK);
    assert(snapshot.running_processes == 2 && snapshot.sleeping_processes == 0 &&
           snapshot.frozen_processes == 0);
    assert(!snapshot.timestamp_available || snapshot.monotonic_time_ms > 0);
    int killed;
    assert(mv_process_kill(ctx, parent_ref, &killed) == MV_OK && killed);
    snapshot = (MvDiagnosticSnapshot){.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_OK);
    assert(snapshot.planned_ticks == 1 && snapshot.actual_ticks == 2);
    assert(snapshot.successful_publications == 2 && snapshot.logical_deaths == 2);
    assert(snapshot.status_changes == 2 && snapshot.native_callbacks == 4);
    assert(snapshot.running_processes == 0 && snapshot.sleeping_processes == 0 &&
           snapshot.frozen_processes == 0);
    assert(snapshot.messages_enqueued == 1 && snapshot.messages_received == 1);
    assert(snapshot.live_processes == 0 && snapshot.queued_messages == 0);
    assert(snapshot.owned_resources == 1 && snapshot.retained_resource_references == 1);
    assert(mv_process_tick(ctx) == MV_OK); /* Retire killed owners and their resources. */
    assert(mv_resource_release(resource) == MV_OK && destroyed == 1);
    /* Queued messages stop counting at logical death, before safe-point free. */
    MvProcessId mailbox;
    assert(mv_process_spawn(ctx, 0, 0, yield_step, NULL, NULL, &mailbox) == MV_OK);
    assert(mv_process_send(ctx, mailbox, &msg) == MV_OK);
    snapshot = (MvDiagnosticSnapshot){.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_OK && snapshot.queued_messages == 1);
    MvProcessRef mailbox_ref;
    assert(mv_process_ref_create(ctx, mailbox, &mailbox_ref) == MV_OK);
    assert(mv_process_kill(ctx, mailbox_ref, &killed) == MV_OK && killed);
    snapshot = (MvDiagnosticSnapshot){.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_OK && snapshot.queued_messages == 0);
    assert(mv_process_tick(ctx) == MV_OK);
    snapshot = (MvDiagnosticSnapshot){.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_OK && snapshot.queued_messages == 0);
    snapshot.size--;
    assert(mv_diagnostic_snapshot(ctx, &snapshot) == MV_INVALID_ARGUMENT);
    snapshot.size = sizeof(snapshot);
    assert(mv_diagnostic_snapshot(other, &snapshot) == MV_OK);
    assert(snapshot.successful_publications == 0 && snapshot.actual_ticks == 0);
    MvProcessId returned, returned_child, failed, failed_child;
    assert(mv_process_spawn(other, 0, 0, done_step, NULL, NULL, &returned) == MV_OK);
    assert(mv_process_spawn(other, returned, 0, yield_step, NULL, NULL, &returned_child) == MV_OK);
    assert(mv_process_spawn(other, 0, 0, error_step, NULL, NULL, &failed) == MV_OK);
    assert(mv_process_spawn(other, failed, 0, yield_step, NULL, NULL, &failed_child) == MV_OK);
    assert(mv_process_tick(other) == MV_PROCESS_ERROR);
    snapshot = (MvDiagnosticSnapshot){.size = sizeof(snapshot), .version = 1};
    assert(mv_diagnostic_snapshot(other, &snapshot) == MV_OK);
    assert(snapshot.successful_publications == 4 && snapshot.logical_deaths == 4);
    assert(snapshot.native_callbacks == 2 && snapshot.live_processes == 0);
    mv_context_destroy(ctx);
    MvContext *closing = mv_context_create(10, 1);
    assert(closing);
    ShutdownProbe probe = {.ctx = closing, .level = MV_DIAG_INFO};
    MvProcessId probe_process;
    assert(mv_process_spawn(closing, 0, 0, yield_step, check_shutdown, &probe,
                            &probe_process) == MV_OK);
    mv_context_destroy(closing);
    assert(probe.set_result == MV_BUSY && probe.get_result == MV_BUSY &&
           probe.log_result == MV_BUSY && probe.snapshot_result == MV_BUSY &&
           probe.debug_set_result == MV_BUSY && probe.debug_get_result == MV_BUSY);
    assert(probe.level == MV_DIAG_INFO);
    assert(memcmp(&probe.output, &probe.expected, sizeof(probe.output)) == 0);
    assert(probe.debug_output == UINT32_MAX);
    mv_context_destroy(other);
    return 0;
}
