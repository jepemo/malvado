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

#ifndef MALVADO_H
#define MALVADO_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Native ABI revision, independent of the release version. Increment when a
 * public layout, signature, calling convention, or ownership contract changes
 * incompatibly. Bindings must require an exact match before other engine calls.
 * This does not check target architecture, optional backends, or SDK provenance. */
#define MV_ABI_VERSION UINT32_C(2)
/** These queries need no context or platform initialization. They allocate
 * nothing and are safe before any other engine call. The release string is
 * immutable library-owned storage; do not free or modify it. A matching ABI
 * revision does not guarantee that an optional feature is available. */
uint32_t mv_abi_version(void);
const char *mv_version_string(void);

typedef struct MvContext MvContext;
/** Optional immutable project identity copied by a context constructor.
 * Each non-NULL value must be non-empty UTF-8 without Unicode control
 * characters, at most 4096 bytes; the combined hex-encoded values fit in
 * 16384 bytes. Borrowed query strings live until context destruction. */
typedef struct {
    const char *name;
    const char *version;
    const char *id;
} MvGameInfo;

/* Cadence for a 60-tick-per-second scheduler. Initialize to {0}. Run the
 * first activation yourself, then call once per eligible tick. A rate of 0
 * or 60 runs every tick. Return 1 when due, 0 when not due, or -1 for an
 * invalid rate, state, or pointer. Invalid calls do not change the state. */
typedef struct { unsigned phase; } MvCadence;
int mv_cadence_step(MvCadence *cadence, unsigned fps);

typedef enum {
    MV_OK = 0,
    MV_INVALID_ARGUMENT,
    MV_OVERFLOW,
    MV_NOT_FOUND,
    MV_OUT_OF_MEMORY,
    MV_BUSY,
    MV_PROCESS_ERROR,
    MV_QUEUE_FULL,
    MV_QUEUE_EMPTY,
    MV_BUFFER_TOO_SMALL,
    MV_IO_ERROR
} MvResult;

typedef uint64_t MvProcessId;
/* Copyable identities. Treat their fields as opaque. */
typedef struct { uint64_t high, low, sequence; } MvRuntimeId;
typedef struct { MvRuntimeId runtime; MvProcessId id; } MvProcessRef;
typedef struct MvProcessHandle MvProcessHandle;
typedef struct MvResource MvResource;
typedef void (*MvResourceDestroy)(void *data);
typedef enum { MV_PROCESS_RUNNING, MV_PROCESS_SLEEPING, MV_PROCESS_FROZEN } MvProcessStatus;
typedef enum { MV_END_KILLED, MV_END_RETURNED, MV_END_ERROR } MvEndReason;
typedef enum { MV_SIGNAL_SLEEP, MV_SIGNAL_FREEZE, MV_SIGNAL_WAKEUP, MV_SIGNAL_KILL } MvSignal;
typedef enum { MV_STEP_YIELD, MV_STEP_DONE, MV_STEP_ERROR } MvStepResult;
typedef struct { unsigned char r, g, b, a; } MvColor;
typedef enum { MV_BLEND_ALPHA = 0, MV_BLEND_ADD, MV_BLEND_MULTIPLY } MvBlend;
/** Copied visual process options used to initialize a process before it is
 * published. Alpha must be finite and in [0, 1]; blend must be a listed value. */
typedef struct { double alpha; MvColor tint; MvBlend blend; } MvProcessVisual;

/** Native diagnostic severity. A context accepts records at or above its
 * threshold. MV_DIAG_OFF disables context records. */
typedef enum {
    MV_DIAG_TRACE = 0, MV_DIAG_DEBUG, MV_DIAG_INFO, MV_DIAG_WARN,
    MV_DIAG_ERROR, MV_DIAG_OFF
} MvDiagnosticLevel;
/** Context-owned visual-debug layers used by the window process renderer.
 * Configuration does not open a window or require a graphics backend.
 * MV_DEBUG_WORLD selects the standalone world obstacle overlay, which only
 * the explicit frame call in platform.h draws. */
typedef enum {
    MV_DEBUG_FPS = UINT32_C(1) << 0,
    MV_DEBUG_STATS = UINT32_C(1) << 1,
    MV_DEBUG_COLLIDERS = UINT32_C(1) << 2,
    MV_DEBUG_WORLD = UINT32_C(1) << 3,
    MV_DEBUG_BOUNDS = UINT32_C(1) << 4,
    MV_DEBUG_PIVOTS = UINT32_C(1) << 5,
    MV_DEBUG_PROCESS_IDS = UINT32_C(1) << 6,
    MV_DEBUG_ALL = (UINT32_C(1) << 7) - 1,
    /* Common startup overlays: FPS, stats, colliders and world obstacles. */
    MV_DEBUG_DEFAULT = MV_DEBUG_FPS | MV_DEBUG_STATS | MV_DEBUG_COLLIDERS | MV_DEBUG_WORLD
} MvDebugFlag;
/** Patch selected debug flags atomically. Rejects unknown bits and enabled bits
 * outside mask. Invalid calls leave the configuration unchanged. */
MvResult mv_debug_set(MvContext *ctx, uint32_t mask, uint32_t enabled);
/** Copy the enabled debug flags. Invalid calls leave enabled unchanged. */
MvResult mv_debug_config(const MvContext *ctx, uint32_t *enabled);
/** Stable source label for log records. */
typedef enum {
    MV_DIAG_ORIGIN_HOST = 0, MV_DIAG_ORIGIN_GAME_LUA,
    MV_DIAG_ORIGIN_GAME_RUST, MV_DIAG_ORIGIN_BINDING,
    MV_DIAG_ORIGIN_ENGINE, MV_DIAG_ORIGIN_BACKEND
} MvDiagnosticOrigin;
/** Version 1 diagnostic snapshot. Initialize size=sizeof(MvDiagnosticSnapshot)
 * and version=1 before calling mv_diagnostic_snapshot. Counters and gauges
 * saturate at UINT64_MAX and do not wrap. This contains core process
 * and generic-resource metrics. retained_commands is valid only when
 * MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE is set. The standard context
 * reports its current stored drawing-command count. Selective compositions
 * do not provide this gauge. Context
 * diagnostic operations are owner-thread only. Monotonic time is in
 * milliseconds from an unspecified origin and is valid only when
 * timestamp_available is nonzero. */
typedef struct {
    uint32_t size, version;
    MvRuntimeId runtime;
    uint64_t planned_ticks, actual_ticks;
    double dropped_seconds;
    uint64_t successful_publications, logical_deaths, status_changes;
    uint64_t native_callbacks, messages_enqueued, messages_received;
    uint64_t live_processes, running_processes, sleeping_processes;
    uint64_t frozen_processes, queued_messages, owned_resources;
    uint64_t retained_resource_references;
    uint64_t retained_commands;
    uint64_t monotonic_time_ms;
    MvProcessId current_process;
    uint32_t callback_active;
    uint32_t timestamp_available;
    uint32_t availability;
    uint32_t reserved;
} MvDiagnosticSnapshot;
enum {
    MV_DIAGNOSTIC_CORE_AVAILABLE = 1u,
    MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE = 2u
};

/** Set a context's native log threshold on its owner thread. NULL is invalid;
 * returns MV_BUSY once context shutdown starts. */
MvResult mv_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level);
/** Get a context's native log threshold on its owner thread. Invalid arguments
 * return MV_INVALID_ARGUMENT; shutdown returns MV_BUSY and preserves out. */
MvResult mv_diagnostic_get_level(MvContext *ctx, MvDiagnosticLevel *out);
/** Write length-delimited bytes as one escaped ASCII stderr record. At most
 * 4096 input bytes are examined; no format-string interpretation occurs.
 * Control bytes, NUL, newline, backslash and non-ASCII bytes are escaped.
 * Context NULL uses a fixed INFO threshold and is safe from any thread. A
 * non-NULL context requires its owner thread and returns MV_BUSY during
 * shutdown. The record includes monotonic milliseconds when available.
 * Output is best-effort, may block on stderr, and does not report write errors. */
MvResult mv_diagnostic_log(MvContext *ctx, MvDiagnosticLevel level,
                           MvDiagnosticOrigin origin, const void *bytes, size_t length);
/** Copy a version-1 snapshot on the context owner thread. Caller must set size
 * to the exact struct size and version to 1. On mismatch returns
 * MV_INVALID_ARGUMENT and leaves output unchanged. Returns MV_BUSY during
 * shutdown. Planned ticks come from successful mv_context_advance calls;
 * actual ticks count successful scheduler tick entries, including manual
 * mv_process_tick calls. No scans, allocation, or maintenance occur. */
MvResult mv_diagnostic_snapshot(MvContext *ctx, MvDiagnosticSnapshot *out);

typedef MvStepResult (*MvProcessStep)(MvContext *ctx, MvProcessId id, void *user);
typedef void (*MvProcessDestroy)(void *user);
typedef struct {
    MvProcessId id, parent;
    uint64_t type;
    int64_t priority;
    MvProcessStatus status;
    size_t messages;
    MvProcessId creator_id;
    int attached;
} MvProcessInfo;

typedef struct {
    MvProcessRef reference;
    int alive;
    MvProcessInfo process; /* Valid only while alive. */
    MvEndReason reason;    /* Valid only after termination. */
} MvProcessHandleInfo;

typedef struct {
    MvProcessId id, creator_id;
    int alive;
} MvLineageInfo;

typedef struct {
    MvRuntimeId runtime;
    uint64_t tick;
} MvInspectionHeader;

typedef enum {
    MV_MESSAGE_BOOLEAN, MV_MESSAGE_INTEGER, MV_MESSAGE_NUMBER,
    MV_MESSAGE_BYTES, MV_MESSAGE_OPAQUE
} MvMessageType;
typedef struct {
    MvMessageType type;
    union {
        int boolean;
        int64_t integer;
        double number;
        struct { void *data; size_t size; } bytes;
        struct { void *data; void (*destroy)(void *); } opaque;
    } value;
} MvMessage;

/** Create a resource owned by a live process, or by the context if owner is
 * NULL. A process owner must belong to ctx. A successful call transfers data to destroy and returns a borrowed
 * resource pointer. On failure data remains with the caller and out is not
 * changed. The owner holds one reference until cleanup or context shutdown.
 * Use retain to acquire a separate reference before sharing. Each successful
 * retain needs one release. References may outlive the context; release them
 * before shutting down any platform service needed by destroy. All calls and
 * destructors use the context owner thread. */
MvResult mv_resource_create(MvContext *ctx, const MvProcessRef *owner, void *data,
                            MvResourceDestroy destroy, MvResource **out);
/** Move the owner reference to a live process in the same context, or to the
 * context when owner is NULL. Existing retained references do not change.
 * A resource retained after its owner ends can be assigned a new owner while
 * its context is live. Failure leaves its ownership unchanged. */
MvResult mv_resource_transfer(MvResource *resource, const MvProcessRef *owner);
MvResult mv_resource_retain(MvResource *resource);
MvResult mv_resource_release(MvResource *resource);
void *mv_resource_data(const MvResource *resource);

/** FIFO queue with at most 1024 messages per process. Bytes are copied on send;
 * opaque values transfer ownership only on successful send. Receive transfers
 * ownership of bytes or opaque values to the caller, who must call release. */
MvResult mv_process_send(MvContext *ctx, MvProcessId id, const MvMessage *message);
MvResult mv_process_receive(MvContext *ctx, MvProcessId id, MvMessage *message);
MvResult mv_process_message_count(MvContext *ctx, MvProcessId id, size_t *count);
void mv_message_release(MvMessage *message);

/** Copy the runtime identity. On failure the output is unchanged. */
MvResult mv_context_runtime_id(MvContext *ctx, MvRuntimeId *out);

/** Create or validate a context-scoped process reference. References remain
 * valid after the process ends, but cannot be used with a different context.
 * On failure the output is unchanged. The context must be live. */
MvResult mv_process_ref_create(MvContext *ctx, MvProcessId id, MvProcessRef *out);
MvResult mv_process_ref_resolve(MvContext *ctx, MvProcessRef ref, MvProcessId *out);

/* Native process position starts at (0, 0). Set both finite coordinates
 * atomically. Get requires distinct non-NULL outputs. Foreign references and
 * invalid values return MV_INVALID_ARGUMENT; dead processes return MV_NOT_FOUND.
 * Failure preserves state and outputs. Owner-thread only, no allocation.
 * Lua valid numeric fields and graph rendering share this storage. Collider
 * transforms set with mv_process_collider_set remain independent. */
MvResult mv_process_position(MvContext *ctx, MvProcessRef process, double *x, double *y);
MvResult mv_process_set_position(MvContext *ctx, MvProcessRef process, double x, double y);

/* Visual angle is in degrees, initially 0; scale is initially 1. All finite
 * values are stored without normalization. Nonpositive scale hides Lua graphs
 * and invalidates derived colliders. Identity/error/ownership rules match
 * position. Setters do not modify fixed mv_process_collider_set transforms. */
MvResult mv_process_angle(MvContext *ctx, MvProcessRef process, double *out);
MvResult mv_process_set_angle(MvContext *ctx, MvProcessRef process, double angle);
MvResult mv_process_scale(MvContext *ctx, MvProcessRef process, double *out);
MvResult mv_process_set_scale(MvContext *ctx, MvProcessRef process, double scale);
/* Visual properties are copied process state. Alpha is finite in [0, 1];
 * tint is copied RGBA; blend accepts only the listed values. Defaults are
 * alpha 1, white tint, and alpha blending. Errors preserve outputs/state. */
MvResult mv_process_alpha(MvContext *ctx, MvProcessRef process, double *out);
MvResult mv_process_set_alpha(MvContext *ctx, MvProcessRef process, double alpha);
MvResult mv_process_tint(MvContext *ctx, MvProcessRef process, MvColor *out);
MvResult mv_process_set_tint(MvContext *ctx, MvProcessRef process, MvColor tint);
MvResult mv_process_blend(MvContext *ctx, MvProcessRef process, MvBlend *out);
MvResult mv_process_set_blend(MvContext *ctx, MvProcessRef process, MvBlend blend);

/* Gameplay math uses degrees and screen coordinates (+X right, +Y down;
 * positive angles turn clockwise). Scalar queries require finite inputs and
 * preserve outputs on error. */
MvResult mv_lerp(double a, double b, double amount, double *out);
MvResult mv_inverse_lerp(double a, double b, double value, double *out);
MvResult mv_clamp(double value, double minimum, double maximum, double *out);
MvResult mv_wrap(double value, double minimum, double maximum, double *out);
MvResult mv_remap(double value, double input_minimum, double input_maximum,
                  double output_minimum, double output_maximum, double *out);
MvResult mv_approach(double value, double target, double maximum_delta, double *out);
MvResult mv_normalize_angle(double angle, double *out);
MvResult mv_lerp_angle(double from, double to, double amount, double *out);
MvResult mv_angle_difference(double from, double to, double *out);
MvResult mv_angle_towards(double from, double to, double maximum_delta, double *out);
MvResult mv_displacement(double angle, double distance, double *dx, double *dy);
MvResult mv_distance(double x1, double y1, double x2, double y2, double *out);
MvResult mv_angle_between(double x1, double y1, double x2, double y2, double *out);
MvResult mv_direction(double x1, double y1, double x2, double y2, double *dx, double *dy);

/* Process movement is atomic and uses native x/y and visual angle. Advance
 * uses the process angle when angle_override is NULL. Movement never changes
 * orientation. Pursuit and turn limits must be finite and nonnegative. */
MvResult mv_process_advance(MvContext *ctx, MvProcessRef process, double distance,
                            const double *angle_override);
MvResult mv_process_move(MvContext *ctx, MvProcessRef process, double dx, double dy);
MvResult mv_process_move_towards(MvContext *ctx, MvProcessRef process,
                                 double target_x, double target_y, double maximum_delta);
MvResult mv_process_turn(MvContext *ctx, MvProcessRef process, double delta);
MvResult mv_process_turn_towards(MvContext *ctx, MvProcessRef process,
                                 double target_x, double target_y,
                                 const double *maximum_delta);

/* Visual depth is independent of scheduler priority. New processes start at 0.
 * Read/write a live context-bound process. z must be finite. Failure leaves
 * the process/output unchanged. These operations do not allocate or draw. */
MvResult mv_process_z(MvContext *ctx, MvProcessRef process, double *out);
MvResult mv_process_set_z(MvContext *ctx, MvProcessRef process, double z);
typedef struct { MvProcessId id; double z; } MvProcessDrawInfo;
/* Copy visible live processes in ascending z, then creation-ID order. Sleeping
 * and killed processes are excluded; frozen and not-yet-activated processes
 * are included. This is an ordering query, not graph/draw-command collection.
 * Query with out=NULL, capacity=0. With insufficient nonzero capacity, return
 * MV_BUFFER_TOO_SMALL, write required total, and leave out unchanged. Invalid
 * arguments leave outputs unchanged. No allocation or scheduler step occurs. */
MvResult mv_process_draw_order(MvContext *ctx, MvProcessDrawInfo *out,
                               size_t capacity, size_t *total);


/** Acquire an owned handle for a live process. On failure, out is unchanged.
 * A handle preserves its identity and termination reason after the process
 * or context ends. It does not retain the process or its resources. */
MvResult mv_process_handle_create(MvContext *ctx, MvProcessRef ref, MvProcessHandle **out);
/** Copy the current state. A dead handle exposes its reference and reason;
 * its process field is zero. The caller owns the copied value. */
MvResult mv_process_handle_snapshot(const MvProcessHandle *handle, MvProcessHandleInfo *out);
/** Release an owned handle, including after context destruction. NULL is safe.
 * Use the context and its handles on one owner thread. */
void mv_process_handle_destroy(MvProcessHandle *handle);

/** The process retains user until removal. If destroy is provided, a successful
 * spawn transfers responsibility for user to that destructor, which is called
 * once on removal or context destruction. Otherwise the caller must keep user
 * valid for the process lifetime. On failure the caller retains responsibility
 * for user and id is unchanged. parent=0 creates a root process. A nonzero
 * parent owns the new process, which ends when its owner ends. */
MvResult mv_process_spawn(MvContext *ctx, MvProcessId parent, int64_t priority,
                          MvProcessStep step, MvProcessDestroy destroy, void *user,
                          MvProcessId *id);
/** Create a process with separate creator and owner IDs. Both IDs must name
 * live processes in ctx, or be zero. During a destructor, its own creator ID
 * is also valid for a new independent process. The owner controls the current parent
 * relation; creator_id is historical. A nonzero owner links the child to its
 * lifetime. Creation ancestry remains available while live descendants need it. */
MvResult mv_process_spawn_related(MvContext *ctx, MvProcessId creator_id, MvProcessId owner_id,
                                  int64_t priority, MvProcessStep step,
                                  MvProcessDestroy destroy, void *user, MvProcessId *id);
/** Spawn with copied visual state initialized before publication. Invalid visual
 * options fail without publishing a process or taking ownership of user. */
MvResult mv_process_spawn_related_with_visual(MvContext *ctx, MvProcessId creator_id,
                                               MvProcessId owner_id, int64_t priority,
                                               MvProcessStep step, MvProcessDestroy destroy,
                                               void *user, MvProcessVisual visual,
                                               MvProcessId *id);
MvResult mv_process_signal(MvContext *ctx, MvProcessId id, MvSignal signal, int tree);
MvResult mv_process_kill(MvContext *ctx, MvProcessRef ref, int *killed);
MvResult mv_process_priority(MvContext *ctx, MvProcessId id, int64_t *priority);
MvResult mv_process_set_priority(MvContext *ctx, MvProcessId id, int64_t priority);
/** Type IDs are caller-defined; zero means no type. */
MvResult mv_process_set_type(MvContext *ctx, MvProcessId id, uint64_t type);
MvResult mv_process_status(MvContext *ctx, MvProcessId id, MvProcessStatus *status);
size_t mv_process_count(const MvContext *ctx);
/* Copy one live process record. On failure the output is unchanged. */
MvResult mv_process_info(MvContext *ctx, MvProcessRef reference, MvProcessInfo *out);
/** Copy up to capacity live processes in creation order. total receives the
 * complete count even when the buffer is smaller; out may be NULL if capacity
 * is zero. Results are snapshots and do not expose internal storage. */
MvResult mv_process_snapshot(MvContext *ctx, MvProcessInfo *out, size_t capacity, size_t *total);
/** Copy live processes of type in creation order. Type zero selects all types.
 * The buffer and total follow mv_process_snapshot. */
MvResult mv_process_find(MvContext *ctx, uint64_t type, MvProcessInfo *out,
                         size_t capacity, size_t *total);
/** Copy live children or descendants of a live owner in creation order.
 * A type of zero selects all types. Sleeping and frozen processes are included.
 * The buffer and total follow mv_process_snapshot. Invalid input or an unknown
 * owner leaves both unchanged. These experimental functions currently use the
 * ownership relation only; use mv_process_creation_descendants for creation. */
MvResult mv_process_children(MvContext *ctx, MvProcessId owner, uint64_t type,
                             MvProcessInfo *out, size_t capacity, size_t *total);
MvResult mv_process_descendants(MvContext *ctx, MvProcessId owner, uint64_t type,
                                MvProcessInfo *out, size_t capacity, size_t *total);
/** Copy retained creation nodes in creation order. Dead nodes remain only while
 * needed by live descendants. Buffer rules match mv_process_snapshot. */
MvResult mv_process_lineage_snapshot(MvContext *ctx, MvLineageInfo *out,
                                     size_t capacity, size_t *total);
/** Capture live processes and retained creation nodes together. On insufficient
 * capacity, return MV_BUFFER_TOO_SMALL, write both required counts, and leave
 * both buffers unchanged. On invalid input, leave counts and buffers unchanged.
 * The caller owns both buffers. No callbacks run during capture. */
MvResult mv_process_inspection_snapshot(MvContext *ctx,
                                        MvProcessInfo *processes, size_t process_capacity,
                                        size_t *process_total, MvLineageInfo *lineage,
                                        size_t lineage_capacity, size_t *lineage_total);
/** Capture identity, scheduler tick, and both snapshot buffers together.
 * On insufficient capacity, counts are written but header and buffers are
 * unchanged. On invalid input, all outputs are unchanged. */
MvResult mv_process_inspection_capture(MvContext *ctx, MvInspectionHeader *header,
                                       MvProcessInfo *processes, size_t process_capacity,
                                       size_t *process_total, MvLineageInfo *lineage,
                                       size_t lineage_capacity, size_t *lineage_total);
/** Query or signal the creation lineage. The root may have ended. A valid
 * root with no live descendants gives an empty result. The query excludes the
 * root and uses the same type filter and buffer rules as mv_process_children.
 * The signal includes the root when it is live. IDs are local to ctx. */
MvResult mv_process_creation_descendants(MvContext *ctx, MvProcessId ancestor, uint64_t type,
                                         MvProcessInfo *out, size_t capacity, size_t *total);
/** Copy direct live children by creator, including children of a dead creator.
 * Buffer, filter, and root rules match mv_process_creation_descendants. */
MvResult mv_process_creation_children(MvContext *ctx, MvProcessId ancestor, uint64_t type,
                                      MvProcessInfo *out, size_t capacity, size_t *total);
MvResult mv_process_signal_creation_tree(MvContext *ctx, MvProcessId ancestor, MvSignal signal);
/** Run one logical scheduler tick. New processes first run on the next tick;
 * priorities are snapshotted at the beginning of the tick. Recursive ticks
 * return MV_BUSY. A callback error returns MV_PROCESS_ERROR after cleanup. */
MvResult mv_process_tick(MvContext *ctx);

/** Create an independent context and logical clock.
 * The game directory comes from the native launcher or the executable path.
 * @param ticks_per_second Finite, positive logical tick rate in hertz. Its
 * reciprocal must also be finite and positive.
 * @param max_steps Maximum ticks returned for one advance; must be nonzero.
 * @return Owned context, or NULL for invalid settings or allocation failure.
 * Destroy the context with mv_context_destroy. */
MvContext *mv_context_create(double ticks_per_second, unsigned max_steps);
/** Create a context with a host-selected game directory. A relative directory
 * is relative to the working directory at creation. NULL selects the executable
 * directory. No directory existence check is performed. */
MvContext *mv_context_create_with_game_dir(double ticks_per_second, unsigned max_steps,
                                           const char *directory);
/** Create a standard context with a copied optional project identity. NULL
 * fields are absent. Invalid identity or allocation failure returns NULL. */
MvContext *mv_context_create_with_game_info(double ticks_per_second, unsigned max_steps,
                                           const MvGameInfo *game_info);
/** As mv_context_create_with_game_dir, with copied optional project identity. */
MvContext *mv_context_create_with_game_dir_and_info(double ticks_per_second,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info);
/** Copy the immutable identity descriptor. The strings are borrowed until
 * context destruction; NULL fields mean that value was not provided. */
MvResult mv_game_info(const MvContext *ctx, MvGameInfo *out);
/** Borrow the absolute game directory until context destruction. */
const char *mv_context_game_dir(const MvContext *ctx);
/** Set the asset directory relative to the game directory or use an absolute
 * path. NULL or "." restores the game directory. Does not check existence.
 * A failed call preserves the previous directory. */
MvResult mv_set_assets_dir(MvContext *ctx, const char *path);
/** Borrow the absolute asset directory until the next successful setter or
 * context destruction. */
const char *mv_get_assets_dir(const MvContext *ctx);
/** Join a relative asset path to the asset directory or copy an absolute path.
 * With out == NULL, required receives the buffer size including the terminator.
 * With a buffer, required is optional. Returns MV_BUFFER_TOO_SMALL if necessary.
 * The two strings and the output buffer must not overlap. */
MvResult mv_resolve_asset_path(const MvContext *ctx, const char *path, char *out,
                               size_t capacity, size_t *required);
/** Read a regular asset file resolved against this context's current asset
 * directory. Files are limited to 64 MiB. On success, *out owns a NUL-terminated
 * allocation containing length bytes (which may include NUL); free it with
 * mv_asset_bytes_free. The allocation remains valid after context destruction.
 * On failure, *out and *length are unchanged. Returns MV_INVALID_ARGUMENT for
 * invalid arguments/path, MV_NOT_FOUND when the file does not exist,
 * MV_OUT_OF_MEMORY on allocation failure, MV_OVERFLOW above the size limit,
 * MV_IO_ERROR for other open/read/close errors, or a path-resolution result. */
MvResult mv_asset_read(const MvContext *ctx, const char *path, char **out, size_t *length);
/** Free bytes returned by mv_asset_read. NULL is accepted. */
void mv_asset_bytes_free(char *bytes);
/** Destroy from the owner outside process callbacks or destructors. Calls
 * made from those callbacks are ignored; destroy again after the tick. */
void mv_context_destroy(MvContext *ctx);

/** Advance the logical clock without reading the system clock or executing
 * processes. The host calls mv_process_tick once per returned step.
 * @param ctx Context created by mv_context_create; must not be NULL.
 * @param elapsed_seconds Finite, nonnegative duration in seconds.
 * @param steps Receives the number of ticks; must not be NULL.
 * @return MV_OK, MV_INVALID_ARGUMENT or MV_OVERFLOW. On failure the context
 * and steps are unchanged. Time above max_steps is recorded as dropped. */
MvResult mv_context_advance(MvContext *ctx, double elapsed_seconds, unsigned *steps);
/* Return steps planned by successful clock advances, or 0 for NULL.
 * Direct mv_process_tick calls do not change this counter. */
uint64_t mv_context_ticks(const MvContext *ctx);
/* Return dropped logical time in seconds, or 0 for a NULL context. */
double mv_context_dropped_seconds(const MvContext *ctx);

#ifdef __cplusplus
}
#endif
#endif
