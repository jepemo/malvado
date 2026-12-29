// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Unsafe native bindings. Call `check_abi` before any other engine operation.
//! All pointer, ownership, callback and owner-thread rules in the installed C
//! headers apply. This crate does not make native operations safe.
#![allow(non_snake_case)]
use std::ffi::{CStr, c_char, c_int, c_void};

pub const MV_TEXT_ALIGN_LEFT: c_int = 0;
pub const MV_TEXT_ALIGN_CENTER: c_int = 1;
pub const MV_TEXT_ALIGN_RIGHT: c_int = 2;
mod abi_version;
pub use abi_version::MV_ABI_VERSION;
pub const MV_DEBUG_FPS: u32 = 1 << 0;
pub const MV_DEBUG_STATS: u32 = 1 << 1;
pub const MV_DEBUG_COLLIDERS: u32 = 1 << 2;
pub const MV_DEBUG_WORLD: u32 = 1 << 3;
pub const MV_DEBUG_BOUNDS: u32 = 1 << 4;
pub const MV_DEBUG_PIVOTS: u32 = 1 << 5;
pub const MV_DEBUG_PROCESS_IDS: u32 = 1 << 6;
pub const MV_DEBUG_ALL: u32 = (1 << 7) - 1;
pub const MV_DEBUG_DEFAULT: u32 =
    MV_DEBUG_FPS | MV_DEBUG_STATS | MV_DEBUG_COLLIDERS | MV_DEBUG_WORLD;
pub type MvProcessId = u64;
#[repr(C)]
pub struct MvContext {
    _private: [u8; 0],
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvGameInfo {
    pub name: *const c_char,
    pub version: *const c_char,
    pub id: *const c_char,
}
#[repr(C)]
pub struct MvProcessHandle {
    _private: [u8; 0],
}

#[repr(C)]
pub struct MvTimer {
    _private: [u8; 0],
}
#[repr(C)]
pub struct MvResource {
    _private: [u8; 0],
}
#[repr(C)]
pub struct MvStorage {
    _private: [u8; 0],
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvStorageConfig {
    pub app_id: *const c_char,
    pub directory: *const c_char,
    pub android_internal_base: *const c_char,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvStorageEntry {
    pub name: *mut c_char,
    pub kind: c_int,
}
pub const MV_STORAGE_OK: c_int = 0;
pub const MV_STORAGE_INVALID_ARGUMENT: c_int = 1;
pub const MV_STORAGE_MISSING: c_int = 2;
pub const MV_STORAGE_INVALID_IDENTITY: c_int = 3;
pub const MV_STORAGE_UNCONFIGURED: c_int = 4;
pub const MV_STORAGE_INVALID_PATH: c_int = 5;
pub const MV_STORAGE_WRONG_KIND: c_int = 6;
pub const MV_STORAGE_UNSUPPORTED: c_int = 7;
pub const MV_STORAGE_LIMIT: c_int = 8;
pub const MV_STORAGE_OUT_OF_MEMORY: c_int = 9;
pub const MV_STORAGE_PERMISSION: c_int = 10;
pub const MV_STORAGE_IO: c_int = 11;
pub const MV_STORAGE_POST_COMMIT: c_int = 12;
pub const MV_STORAGE_KIND_FILE: c_int = 1;
pub const MV_STORAGE_KIND_DIRECTORY: c_int = 2;
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvCadence {
    pub phase: u32,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvRuntimeId {
    pub high: u64,
    pub low: u64,
    pub sequence: u64,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvDiagnosticSnapshot {
    pub size: u32,
    pub version: u32,
    pub runtime: MvRuntimeId,
    pub planned_ticks: u64,
    pub actual_ticks: u64,
    pub dropped_seconds: f64,
    pub successful_publications: u64,
    pub logical_deaths: u64,
    pub status_changes: u64,
    pub native_callbacks: u64,
    pub messages_enqueued: u64,
    pub messages_received: u64,
    pub live_processes: u64,
    pub running_processes: u64,
    pub sleeping_processes: u64,
    pub frozen_processes: u64,
    pub queued_messages: u64,
    pub owned_resources: u64,
    pub retained_resource_references: u64,
    pub retained_commands: u64,
    pub monotonic_time_ms: u64,
    pub current_process: u64,
    pub callback_active: u32,
    pub timestamp_available: u32,
    pub availability: u32,
    pub reserved: u32,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvPlatformDiagnosticSnapshot {
    pub size: u32,
    pub version: u32,
    pub availability: u32,
    pub reserved: u32,
    pub window_end_calls: u64,
    pub textures: u64,
    pub fonts: u64,
    pub decoded_sound_samples: u64,
    pub music_streams: u64,
    pub sound_instances: u64,
}
pub const MV_DIAG_TRACE: c_int = 0;
pub const MV_DIAG_DEBUG: c_int = 1;
pub const MV_DIAG_INFO: c_int = 2;
pub const MV_DIAG_WARN: c_int = 3;
pub const MV_DIAG_ERROR: c_int = 4;
pub const MV_DIAG_OFF: c_int = 5;
pub const MV_DIAG_ORIGIN_GAME_RUST: c_int = 2;
pub const MV_DIAG_ORIGIN_HOST: c_int = 0;
pub const MV_DIAG_ORIGIN_GAME_LUA: c_int = 1;
pub const MV_DIAG_ORIGIN_BINDING: c_int = 3;
pub const MV_DIAG_ORIGIN_ENGINE: c_int = 4;
pub const MV_DIAG_ORIGIN_BACKEND: c_int = 5;
pub const MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE: u32 = 1;
pub const MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE: u32 = 2;
pub const MV_DIAGNOSTIC_CORE_AVAILABLE: u32 = 1;
pub const MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE: u32 = 2;
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvProcessRef {
    pub runtime: MvRuntimeId,
    pub id: MvProcessId,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvProcessInfo {
    pub id: MvProcessId,
    pub parent: MvProcessId,
    pub type_id: u64,
    pub priority: i64,
    pub status: c_int,
    pub messages: usize,
    pub creator_id: MvProcessId,
    pub attached: c_int,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvProcessHandleInfo {
    pub reference: MvProcessRef,
    pub alive: c_int,
    pub process: MvProcessInfo,
    pub reason: c_int,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvLineageInfo {
    pub id: u64,
    pub creator_id: u64,
    pub alive: c_int,
}
#[repr(C)]
pub struct MvCollisionWorld {
    _private: [u8; 0],
}
pub const MV_COLLISION_CIRCLE: c_int = 0;
pub const MV_COLLISION_RECT: c_int = 1;
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvRect {
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvCollisionShape {
    pub kind: c_int,
    pub width: f64,
    pub height: f64,
    pub radius: f64,
    pub offset_x: f64,
    pub offset_y: f64,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvCollisionTransform {
    pub x: f64,
    pub y: f64,
    pub angle: f64,
    pub scale: f64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvCollisionPoint {
    pub x: f64,
    pub y: f64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvCollisionRayHit {
    pub hit: c_int,
    pub id: usize,
    pub fraction: f64,
    pub distance: f64,
    pub point_x: f64,
    pub point_y: f64,
    pub normal_x: f64,
    pub normal_y: f64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvCollisionFilter {
    pub type_id: u64,
    pub exclude: MvProcessRef,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvCollisionWorldRect {
    pub id: usize,
    pub rect: MvRect,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvCollisionSweep {
    pub hit: c_int,
    pub id: usize,
    pub fraction: f64,
    pub normal_x: f64,
    pub normal_y: f64,
}
pub type MvProcessStep = Option<unsafe extern "C" fn(*mut MvContext, u64, *mut c_void) -> c_int>;
pub type MvProcessDestroy = Option<unsafe extern "C" fn(*mut c_void)>;
pub type MvResourceDestroy = Option<unsafe extern "C" fn(*mut c_void)>;
pub const MV_OK: c_int = 0;
pub const MV_INVALID_ARGUMENT: c_int = 1;
pub const MV_OVERFLOW: c_int = 2;
pub const MV_NOT_FOUND: c_int = 3;
pub const MV_OUT_OF_MEMORY: c_int = 4;
pub const MV_BUSY: c_int = 5;
pub const MV_PROCESS_ERROR: c_int = 6;
pub const MV_QUEUE_FULL: c_int = 7;
pub const MV_QUEUE_EMPTY: c_int = 8;
pub const MV_BUFFER_TOO_SMALL: c_int = 9;
pub const MV_IO_ERROR: c_int = 10;
pub const MV_SIGNAL_SLEEP: c_int = 0;
pub const MV_SIGNAL_FREEZE: c_int = 1;
pub const MV_SIGNAL_WAKEUP: c_int = 2;
pub const MV_SIGNAL_KILL: c_int = 3;
pub const MV_STEP_YIELD: c_int = 0;
pub const MV_STEP_DONE: c_int = 1;
pub const MV_STEP_ERROR: c_int = 2;
pub const MV_PROCESS_RUNNING: c_int = 0;
pub const MV_PROCESS_SLEEPING: c_int = 1;
pub const MV_PROCESS_FROZEN: c_int = 2;
pub const MV_END_KILLED: c_int = 0;
pub const MV_END_RETURNED: c_int = 1;
pub const MV_END_ERROR: c_int = 2;
unsafe extern "C" {
    pub fn mv_lerp(a: f64, b: f64, amount: f64, out: *mut f64) -> c_int;
    pub fn mv_inverse_lerp(a: f64, b: f64, value: f64, out: *mut f64) -> c_int;
    pub fn mv_clamp(value: f64, minimum: f64, maximum: f64, out: *mut f64) -> c_int;
    pub fn mv_wrap(value: f64, minimum: f64, maximum: f64, out: *mut f64) -> c_int;
    pub fn mv_remap(
        value: f64,
        input_minimum: f64,
        input_maximum: f64,
        output_minimum: f64,
        output_maximum: f64,
        out: *mut f64,
    ) -> c_int;
    pub fn mv_approach(value: f64, target: f64, maximum_delta: f64, out: *mut f64) -> c_int;
    pub fn mv_normalize_angle(angle: f64, out: *mut f64) -> c_int;
    pub fn mv_lerp_angle(from: f64, to: f64, amount: f64, out: *mut f64) -> c_int;
    pub fn mv_angle_difference(from: f64, to: f64, out: *mut f64) -> c_int;
    pub fn mv_angle_towards(from: f64, to: f64, maximum_delta: f64, out: *mut f64) -> c_int;
    pub fn mv_displacement(angle: f64, distance: f64, dx: *mut f64, dy: *mut f64) -> c_int;
    pub fn mv_distance(x1: f64, y1: f64, x2: f64, y2: f64, out: *mut f64) -> c_int;
    pub fn mv_angle_between(x1: f64, y1: f64, x2: f64, y2: f64, out: *mut f64) -> c_int;
    pub fn mv_direction(x1: f64, y1: f64, x2: f64, y2: f64, dx: *mut f64, dy: *mut f64) -> c_int;
    pub fn mv_process_advance(
        ctx: *mut MvContext,
        process: MvProcessRef,
        distance: f64,
        angle_override: *const f64,
    ) -> c_int;
    pub fn mv_process_move(ctx: *mut MvContext, process: MvProcessRef, dx: f64, dy: f64) -> c_int;
    pub fn mv_process_move_towards(
        ctx: *mut MvContext,
        process: MvProcessRef,
        target_x: f64,
        target_y: f64,
        maximum_delta: f64,
    ) -> c_int;
    pub fn mv_process_turn(ctx: *mut MvContext, process: MvProcessRef, delta: f64) -> c_int;
    pub fn mv_process_turn_towards(
        ctx: *mut MvContext,
        process: MvProcessRef,
        target_x: f64,
        target_y: f64,
        maximum_delta: *const f64,
    ) -> c_int;
    pub fn mv_rect_overlaps(a: MvRect, b: MvRect) -> c_int;
    pub fn mv_rect_contains(rect: MvRect, x: f64, y: f64) -> c_int;
    pub fn mv_collision_overlap(
        a: MvCollisionShape,
        at: MvCollisionTransform,
        b: MvCollisionShape,
        bt: MvCollisionTransform,
    ) -> c_int;
    pub fn mv_collision_contains(
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        point: MvCollisionPoint,
    ) -> c_int;
    pub fn mv_collision_raycast(
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        start: MvCollisionPoint,
        end: MvCollisionPoint,
        out: *mut MvCollisionRayHit,
    ) -> c_int;
    pub fn mv_process_query(
        ctx: *mut MvContext,
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        filter: MvCollisionFilter,
        out: *mut MvProcessRef,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_raycast(
        ctx: *mut MvContext,
        start: MvCollisionPoint,
        end: MvCollisionPoint,
        filter: MvCollisionFilter,
        process: *mut MvProcessRef,
        out: *mut MvCollisionRayHit,
    ) -> c_int;
    pub fn mv_collision_world_raycast(
        world: *const MvCollisionWorld,
        start: MvCollisionPoint,
        end: MvCollisionPoint,
        out: *mut MvCollisionRayHit,
    ) -> c_int;
    pub fn mv_collision_world_overlap_all(
        world: *const MvCollisionWorld,
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        out: *mut usize,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_collision_world_get_rect(
        world: *const MvCollisionWorld,
        id: usize,
        out: *mut MvRect,
    ) -> c_int;
    pub fn mv_collision_world_update_rect(
        world: *mut MvCollisionWorld,
        id: usize,
        rect: MvRect,
    ) -> c_int;
    pub fn mv_collision_world_remove_rect(world: *mut MvCollisionWorld, id: usize) -> c_int;
    pub fn mv_collision_world_rects(
        world: *const MvCollisionWorld,
        out: *mut MvCollisionWorldRect,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_collider_bind(
        ctx: *mut MvContext,
        process: MvProcessRef,
        shape: *const MvCollisionShape,
    ) -> c_int;
    pub fn mv_process_collider_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
    ) -> c_int;
    pub fn mv_process_collider_clear(ctx: *mut MvContext, process: MvProcessRef) -> c_int;
    pub fn mv_process_collider_test(
        ctx: *mut MvContext,
        a: MvProcessRef,
        b: MvProcessRef,
        overlap: *mut c_int,
    ) -> c_int;
    pub fn mv_process_collider_first(
        ctx: *mut MvContext,
        source: MvProcessRef,
        type_id: u64,
        out: *mut MvProcessRef,
    ) -> c_int;
    pub fn mv_process_collider_find(
        ctx: *mut MvContext,
        source: MvProcessRef,
        type_id: u64,
        out: *mut MvProcessRef,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_collision_world_create() -> *mut MvCollisionWorld;
    pub fn mv_collision_world_destroy(world: *mut MvCollisionWorld) -> ();
    pub fn mv_collision_world_add_rect(
        world: *mut MvCollisionWorld,
        rect: MvRect,
        id: *mut usize,
    ) -> c_int;
    pub fn mv_collision_world_query(
        world: *const MvCollisionWorld,
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        id: *mut usize,
    ) -> c_int;
    pub fn mv_collision_world_sweep(
        world: *const MvCollisionWorld,
        shape: MvCollisionShape,
        transform: MvCollisionTransform,
        dx: f64,
        dy: f64,
        out: *mut MvCollisionSweep,
    ) -> c_int;
    pub fn mv_process_world_query_selected(
        ctx: *mut MvContext,
        process: MvProcessRef,
        world: *const MvCollisionWorld,
        out: *mut usize,
    ) -> c_int;
    pub fn mv_process_world_move_selected(
        ctx: *mut MvContext,
        process: MvProcessRef,
        world: *const MvCollisionWorld,
        dx: f64,
        dy: f64,
        out: *mut MvCollisionSweep,
    ) -> c_int;
    pub fn mv_process_world_query(
        ctx: *mut MvContext,
        process: MvProcessRef,
        world: *const MvCollisionWorld,
        shape: *const MvCollisionShape,
        out: *mut usize,
    ) -> c_int;
    pub fn mv_process_world_move(
        ctx: *mut MvContext,
        process: MvProcessRef,
        world: *const MvCollisionWorld,
        shape: *const MvCollisionShape,
        dx: f64,
        dy: f64,
        out: *mut MvCollisionSweep,
    ) -> c_int;
    pub fn mv_collision_world_move(
        world: *const MvCollisionWorld,
        shape: MvCollisionShape,
        transform: *mut MvCollisionTransform,
        dx: f64,
        dy: f64,
        out: *mut MvCollisionSweep,
    ) -> c_int;
    pub fn mv_abi_version() -> u32;
    pub fn mv_version_string() -> *const c_char;
    pub fn mv_context_create(rate: f64, max_steps: u32) -> *mut MvContext;
    pub fn mv_context_create_with_game_dir(
        rate: f64,
        max_steps: u32,
        directory: *const c_char,
    ) -> *mut MvContext;
    pub fn mv_context_create_with_game_info(
        rate: f64,
        max_steps: u32,
        game_info: *const MvGameInfo,
    ) -> *mut MvContext;
    pub fn mv_context_create_with_game_dir_and_info(
        rate: f64,
        max_steps: u32,
        directory: *const c_char,
        game_info: *const MvGameInfo,
    ) -> *mut MvContext;
    pub fn mv_context_create_with_storage(
        rate: f64,
        max_steps: u32,
        directory: *const c_char,
        game_info: *const MvGameInfo,
        config: *const MvStorageConfig,
        storage_status: *mut c_int,
    ) -> *mut MvContext;
    pub fn mv_storage_validate_app_id(app_id: *const c_char) -> c_int;
    pub fn mv_storage_status_message(status: c_int) -> *const c_char;
    pub fn mv_storage_create(config: *const MvStorageConfig, out: *mut *mut MvStorage) -> c_int;
    pub fn mv_storage_destroy(storage: *mut MvStorage);
    pub fn mv_context_storage(ctx: *const MvContext) -> *mut MvStorage;
    pub fn mv_storage_dir(storage: *mut MvStorage, out: *mut *mut c_char) -> c_int;
    pub fn mv_storage_read(
        storage: *mut MvStorage,
        path: *const c_char,
        bytes: *mut *mut u8,
        length: *mut usize,
    ) -> c_int;
    pub fn mv_storage_write(
        storage: *mut MvStorage,
        path: *const c_char,
        bytes: *const c_void,
        length: usize,
    ) -> c_int;
    pub fn mv_storage_exists(
        storage: *mut MvStorage,
        path: *const c_char,
        out: *mut c_int,
    ) -> c_int;
    pub fn mv_storage_delete(storage: *mut MvStorage, path: *const c_char) -> c_int;
    pub fn mv_storage_list(
        storage: *mut MvStorage,
        path: *const c_char,
        entries: *mut *mut MvStorageEntry,
        count: *mut usize,
    ) -> c_int;
    pub fn mv_storage_mkdir(storage: *mut MvStorage, path: *const c_char) -> c_int;
    pub fn mv_storage_free(memory: *mut c_void);
    pub fn mv_storage_list_free(entries: *mut MvStorageEntry, count: usize);
    pub fn mv_game_info(ctx: *const MvContext, out: *mut MvGameInfo) -> c_int;
    pub fn mv_debug_set(ctx: *mut MvContext, mask: u32, enabled: u32) -> c_int;
    pub fn mv_debug_config(ctx: *const MvContext, enabled: *mut u32) -> c_int;
    pub fn mv_context_game_dir(ctx: *const MvContext) -> *const c_char;
    pub fn mv_set_assets_dir(ctx: *mut MvContext, path: *const c_char) -> c_int;
    pub fn mv_get_assets_dir(ctx: *const MvContext) -> *const c_char;
    pub fn mv_resolve_asset_path(
        ctx: *const MvContext,
        path: *const c_char,
        out: *mut c_char,
        capacity: usize,
        required: *mut usize,
    ) -> c_int;
    pub fn mv_asset_read(
        ctx: *const MvContext,
        path: *const c_char,
        out: *mut *mut c_char,
        length: *mut usize,
    ) -> c_int;
    pub fn mv_asset_bytes_free(bytes: *mut c_char);
    pub fn mv_context_destroy(ctx: *mut MvContext) -> ();
    pub fn mv_context_runtime_id(ctx: *mut MvContext, out: *mut MvRuntimeId) -> c_int;
    pub fn mv_context_advance(ctx: *mut MvContext, elapsed: f64, steps: *mut u32) -> c_int;
    pub fn mv_game_ticks(ctx: *mut MvContext, out: *mut u64) -> c_int;
    pub fn mv_game_time_ms(ctx: *mut MvContext, out: *mut f64) -> c_int;
    pub fn mv_time_ms(out: *mut f64) -> c_int;
    pub fn mv_process_wait(ctx: *mut MvContext, id: u64, ms: f64) -> c_int;
    pub fn mv_process_wait_deferred(
        ctx: *mut MvContext,
        id: u64,
        ms: f64,
        token: *mut u64,
    ) -> c_int;
    pub fn mv_process_wait_ready(ctx: *mut MvContext, id: u64, ready: *mut c_int) -> c_int;
    pub fn mv_process_wait_cancel(ctx: *mut MvContext, id: u64, token: u64) -> c_int;
    pub fn mv_timer_create(ctx: *mut MvContext, ms: f64, out: *mut *mut MvTimer) -> c_int;
    pub fn mv_timer_elapsed(ctx: *mut MvContext, timer: *const MvTimer, out: *mut f64) -> c_int;
    pub fn mv_timer_remaining(ctx: *mut MvContext, timer: *const MvTimer, out: *mut f64) -> c_int;
    pub fn mv_timer_finished(ctx: *mut MvContext, timer: *const MvTimer, out: *mut c_int) -> c_int;
    pub fn mv_timer_paused(ctx: *mut MvContext, timer: *const MvTimer, out: *mut c_int) -> c_int;
    pub fn mv_timer_reset(ctx: *mut MvContext, timer: *mut MvTimer, ms: *const f64) -> c_int;
    pub fn mv_timer_pause(ctx: *mut MvContext, timer: *mut MvTimer) -> c_int;
    pub fn mv_timer_resume(ctx: *mut MvContext, timer: *mut MvTimer) -> c_int;
    pub fn mv_timer_destroy(timer: *mut MvTimer);
    pub fn mv_context_ticks(ctx: *const MvContext) -> u64;
    pub fn mv_diagnostic_set_level(ctx: *mut MvContext, level: c_int) -> c_int;
    pub fn mv_diagnostic_get_level(ctx: *mut MvContext, out: *mut c_int) -> c_int;
    pub fn mv_diagnostic_log(
        ctx: *mut MvContext,
        level: c_int,
        origin: c_int,
        bytes: *const c_void,
        length: usize,
    ) -> c_int;
    pub fn mv_diagnostic_snapshot(ctx: *mut MvContext, out: *mut MvDiagnosticSnapshot) -> c_int;
    pub fn mv_context_dropped_seconds(ctx: *const MvContext) -> f64;
    pub fn mv_cadence_step(cadence: *mut MvCadence, fps: u32) -> c_int;
    pub fn mv_process_spawn(
        ctx: *mut MvContext,
        parent: u64,
        priority: i64,
        step: MvProcessStep,
        destroy: MvProcessDestroy,
        user: *mut c_void,
        out: *mut u64,
    ) -> c_int;
    pub fn mv_process_spawn_related(
        ctx: *mut MvContext,
        creator: u64,
        owner: u64,
        priority: i64,
        step: MvProcessStep,
        destroy: MvProcessDestroy,
        user: *mut c_void,
        out: *mut u64,
    ) -> c_int;
    pub fn mv_process_spawn_related_with_visual(
        ctx: *mut MvContext,
        creator: u64,
        owner: u64,
        priority: i64,
        step: MvProcessStep,
        destroy: MvProcessDestroy,
        user: *mut c_void,
        visual: MvProcessVisual,
        out: *mut u64,
    ) -> c_int;
    pub fn mv_process_find(
        ctx: *mut MvContext,
        type_id: u64,
        out: *mut MvProcessInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_children(
        ctx: *mut MvContext,
        root: u64,
        type_id: u64,
        out: *mut MvProcessInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_descendants(
        ctx: *mut MvContext,
        root: u64,
        type_id: u64,
        out: *mut MvProcessInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_creation_children(
        ctx: *mut MvContext,
        root: u64,
        type_id: u64,
        out: *mut MvProcessInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_creation_descendants(
        ctx: *mut MvContext,
        root: u64,
        type_id: u64,
        out: *mut MvProcessInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_lineage_snapshot(
        ctx: *mut MvContext,
        out: *mut MvLineageInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
    pub fn mv_process_signal_creation_tree(ctx: *mut MvContext, root: u64, signal: c_int) -> c_int;
    pub fn mv_process_tick(ctx: *mut MvContext) -> c_int;
    pub fn mv_process_count(ctx: *const MvContext) -> usize;
    pub fn mv_process_signal(ctx: *mut MvContext, id: u64, signal: c_int, tree: c_int) -> c_int;
    pub fn mv_process_kill(
        ctx: *mut MvContext,
        reference: MvProcessRef,
        killed: *mut c_int,
    ) -> c_int;
    pub fn mv_process_ref_create(ctx: *mut MvContext, id: u64, out: *mut MvProcessRef) -> c_int;
    pub fn mv_process_ref_resolve(
        ctx: *mut MvContext,
        reference: MvProcessRef,
        out: *mut u64,
    ) -> c_int;
    pub fn mv_process_handle_create(
        ctx: *mut MvContext,
        reference: MvProcessRef,
        out: *mut *mut MvProcessHandle,
    ) -> c_int;
    pub fn mv_process_handle_snapshot(
        handle: *const MvProcessHandle,
        out: *mut MvProcessHandleInfo,
    ) -> c_int;
    pub fn mv_process_handle_destroy(handle: *mut MvProcessHandle) -> ();
    pub fn mv_process_info(
        ctx: *mut MvContext,
        reference: MvProcessRef,
        out: *mut MvProcessInfo,
    ) -> c_int;
    pub fn mv_process_set_priority(ctx: *mut MvContext, id: u64, priority: i64) -> c_int;
    pub fn mv_process_set_type(ctx: *mut MvContext, id: u64, type_id: u64) -> c_int;
    pub fn mv_resource_create(
        ctx: *mut MvContext,
        owner: *const MvProcessRef,
        data: *mut c_void,
        destroy: MvResourceDestroy,
        out: *mut *mut MvResource,
    ) -> c_int;
    pub fn mv_resource_transfer(resource: *mut MvResource, owner: *const MvProcessRef) -> c_int;
    pub fn mv_resource_retain(resource: *mut MvResource) -> c_int;
    pub fn mv_resource_release(resource: *mut MvResource) -> c_int;
    pub fn mv_resource_data(resource: *const MvResource) -> *mut c_void;
}

/// Check the linked library before calling any other engine operations.
/// Architecture and header compatibility are also checked at build time.
pub fn check_abi() -> Result<(), &'static str> {
    // SAFETY: version queries require no context and return static storage.
    unsafe {
        if mv_abi_version() != MV_ABI_VERSION {
            return Err("incompatible Malvado native ABI revision");
        }
        if CStr::from_ptr(mv_version_string()).to_bytes() != env!("CARGO_PKG_VERSION").as_bytes() {
            return Err("incompatible Malvado native release");
        }
    }
    Ok(())
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvDrawPoint {
    pub x: c_int,
    pub y: c_int,
}
pub const MV_DRAW_MAX_POINTS: usize = 256;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MvColor {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ColorError {
    Abi(&'static str),
    InvalidArgument,
    BufferTooSmall,
    UnexpectedNative(c_int),
}
impl std::fmt::Display for ColorError {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(out, "{self:?}")
    }
}
impl std::error::Error for ColorError {}
fn color_result<T>(result: c_int, value: T) -> Result<T, ColorError> {
    match result {
        MV_OK => Ok(value),
        MV_INVALID_ARGUMENT => Err(ColorError::InvalidArgument),
        MV_BUFFER_TOO_SMALL => Err(ColorError::BufferTooSmall),
        other => Err(ColorError::UnexpectedNative(other)),
    }
}
#[repr(C)]
pub struct MvPalette {
    _private: [u8; 0],
}
unsafe extern "C" {
    pub fn mv_palette_create(
        colors: *const MvColor,
        count: usize,
        out: *mut *mut MvPalette,
    ) -> c_int;
    pub fn mv_palette_retain(palette: *mut MvPalette) -> c_int;
    pub fn mv_palette_release(palette: *mut MvPalette) -> c_int;
    pub fn mv_palette_size(palette: *const MvPalette, out: *mut usize) -> c_int;
    pub fn mv_palette_get(palette: *const MvPalette, index: usize, out: *mut MvColor) -> c_int;
    pub fn mv_palette_set(palette: *mut MvPalette, index: usize, color: MvColor) -> c_int;
    pub fn mv_palette_copy(palette: *const MvPalette, out: *mut MvColor, capacity: usize) -> c_int;
    pub fn mv_palette_clone(palette: *const MvPalette, out: *mut *mut MvPalette) -> c_int;
    pub fn mv_palette_find(palette: *const MvPalette, color: MvColor, out: *mut usize) -> c_int;
    pub fn mv_palette_rotate(
        palette: *mut MvPalette,
        first: usize,
        last: usize,
        steps: i64,
    ) -> c_int;
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvProcessVisual {
    pub alpha: f64,
    pub tint: MvColor,
    pub blend: c_int,
}
impl MvColor {
    pub const fn rgb(r: u8, g: u8, b: u8) -> Self {
        Self::rgba(r, g, b, 255)
    }

    pub const fn rgba(r: u8, g: u8, b: u8, a: u8) -> Self {
        Self { r, g, b, a }
    }

    pub fn hsv(hue: f64, saturation: f64, value: f64) -> Result<Self, ColorError> {
        Self::hsva(hue, saturation, value, 255)
    }
    pub fn hsva(hue: f64, saturation: f64, value: f64, alpha: u8) -> Result<Self, ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        let mut out = Self::default();
        // SAFETY: native writes one initialized output and retains no pointers.
        let result = unsafe { mv_color_hsv(hue, saturation, value, alpha as u32, &mut out) };
        color_result(result, out)
    }
    pub fn hsl(hue: f64, saturation: f64, lightness: f64) -> Result<Self, ColorError> {
        Self::hsla(hue, saturation, lightness, 255)
    }
    pub fn hsla(hue: f64, saturation: f64, lightness: f64, alpha: u8) -> Result<Self, ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        let mut out = Self::default();
        // SAFETY: native writes one initialized output and retains no pointers.
        let result = unsafe { mv_color_hsl(hue, saturation, lightness, alpha as u32, &mut out) };
        color_result(result, out)
    }
    pub fn to_hsv(self) -> Result<(f64, f64, f64, u8), ColorError> {
        self.convert(false)
    }
    pub fn to_hsl(self) -> Result<(f64, f64, f64, u8), ColorError> {
        self.convert(true)
    }
    fn convert(self, hsl: bool) -> Result<(f64, f64, f64, u8), ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        let (mut h, mut s, mut v, mut a) = (0.0, 0.0, 0.0, 0);
        // SAFETY: outputs are distinct and initialized.
        let result = unsafe {
            if hsl {
                mv_color_to_hsl(self, &mut h, &mut s, &mut v, &mut a)
            } else {
                mv_color_to_hsv(self, &mut h, &mut s, &mut v, &mut a)
            }
        };
        color_result(result, (h, s, v, a))
    }
    pub fn from_hex(text: &str) -> Result<Self, ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        let mut out = Self::default();
        // SAFETY: Rust string bytes remain valid for this call.
        let result = unsafe { mv_color_from_hex(text.as_ptr().cast(), text.len(), &mut out) };
        color_result(result, out)
    }
    pub fn to_hex(self) -> Result<String, ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        let mut out = [0 as c_char; 10];
        // SAFETY: output has room for the longest supported hex value and NUL.
        let result = unsafe { mv_color_to_hex(self, out.as_mut_ptr(), out.len()) };
        if result == MV_OK {
            Ok(unsafe { CStr::from_ptr(out.as_ptr()) }
                .to_string_lossy()
                .into_owned())
        } else {
            color_result(result, String::new())
        }
    }
    pub fn lerp(self, to: Self, amount: f64) -> Result<Self, ColorError> {
        color_unary(self, |out| unsafe { mv_color_lerp(self, to, amount, out) })
    }
    pub fn lighten(self, amount: f64) -> Result<Self, ColorError> {
        color_unary(self, |out| unsafe { mv_color_lighten(self, amount, out) })
    }
    pub fn darken(self, amount: f64) -> Result<Self, ColorError> {
        color_unary(self, |out| unsafe { mv_color_darken(self, amount, out) })
    }
    pub fn grayscale(self) -> Result<Self, ColorError> {
        check_abi().map_err(ColorError::Abi)?;
        Ok(unsafe { mv_color_grayscale(self) })
    }
    pub fn with_alpha(self, alpha: u8) -> Result<Self, ColorError> {
        color_unary(self, |out| unsafe {
            mv_color_with_alpha(self, alpha as u32, out)
        })
    }
}
fn color_unary(
    color: MvColor,
    call: impl FnOnce(*mut MvColor) -> c_int,
) -> Result<MvColor, ColorError> {
    check_abi().map_err(ColorError::Abi)?;
    let mut out = color;
    let result = call(&mut out);
    color_result(result, out)
}
unsafe extern "C" {
    fn mv_color_hsv(h: f64, s: f64, v: f64, a: u32, out: *mut MvColor) -> c_int;
    fn mv_color_hsl(h: f64, s: f64, l: f64, a: u32, out: *mut MvColor) -> c_int;
    fn mv_color_to_hsv(c: MvColor, h: *mut f64, s: *mut f64, v: *mut f64, a: *mut u8) -> c_int;
    fn mv_color_to_hsl(c: MvColor, h: *mut f64, s: *mut f64, l: *mut f64, a: *mut u8) -> c_int;
    fn mv_color_from_hex(text: *const c_char, length: usize, out: *mut MvColor) -> c_int;
    fn mv_color_to_hex(color: MvColor, out: *mut c_char, capacity: usize) -> c_int;
    fn mv_color_lerp(from: MvColor, to: MvColor, amount: f64, out: *mut MvColor) -> c_int;
    fn mv_color_lighten(color: MvColor, amount: f64, out: *mut MvColor) -> c_int;
    fn mv_color_darken(color: MvColor, amount: f64, out: *mut MvColor) -> c_int;
    fn mv_color_grayscale(color: MvColor) -> MvColor;
    fn mv_color_with_alpha(color: MvColor, alpha: u32, out: *mut MvColor) -> c_int;
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvGraphic {
    pub shape: MvCollisionShape,
    pub color: MvColor,
}
unsafe extern "C" {
    pub fn mv_process_graphic_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        graphic: MvGraphic,
    ) -> c_int;
    pub fn mv_process_graphic_get(
        ctx: *mut MvContext,
        process: MvProcessRef,
        graphic: *mut MvGraphic,
        present: *mut c_int,
    ) -> c_int;
    pub fn mv_process_draw_box(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        width: c_int,
        height: c_int,
        filled: c_int,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_circle(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        radius: c_int,
        filled: c_int,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_point(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_line(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x1: c_int,
        y1: c_int,
        x2: c_int,
        y2: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_rect(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        width: c_int,
        height: c_int,
        radius: f64,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_circle_styled(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        radius: c_int,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_triangle(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x1: c_int,
        y1: c_int,
        x2: c_int,
        y2: c_int,
        x3: c_int,
        y3: c_int,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_ellipse(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        radius_x: c_int,
        radius_y: c_int,
        angle: f64,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_polygon(
        ctx: *mut MvContext,
        process: MvProcessRef,
        points: *const MvDrawPoint,
        count: usize,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_polyline(
        ctx: *mut MvContext,
        process: MvProcessRef,
        points: *const MvDrawPoint,
        count: usize,
        closed: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_arc(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        radius: c_int,
        start: f64,
        sweep: f64,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_sector(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: c_int,
        y: c_int,
        radius: c_int,
        start: f64,
        sweep: f64,
        filled: c_int,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_bezier(
        ctx: *mut MvContext,
        process: MvProcessRef,
        points: *const MvDrawPoint,
        count: usize,
        thickness: f64,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_text(
        ctx: *mut MvContext,
        process: MvProcessRef,
        text: *const c_char,
        x: c_int,
        y: c_int,
        size: c_int,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_text_aligned(
        ctx: *mut MvContext,
        process: MvProcessRef,
        text: *const c_char,
        x: c_int,
        y: c_int,
        size: c_int,
        alignment: c_int,
        color: MvColor,
    ) -> c_int;
    pub fn mv_process_draw_count(
        ctx: *mut MvContext,
        process: MvProcessRef,
        out: *mut usize,
    ) -> c_int;
    pub fn mv_process_draw_clear(ctx: *mut MvContext, process: MvProcessRef) -> c_int;
    pub fn mv_process_graphic_clear(ctx: *mut MvContext, process: MvProcessRef) -> c_int;
}

// Match installed C layouts and constants for every consumer, not only tests.
use std::mem::{align_of, offset_of, size_of};
const _: () = {
    let native: &[usize] = &include!(concat!(env!("OUT_DIR"), "/layout.rs"));
    let rust = [
        size_of::<MvCadence>(),
        align_of::<MvCadence>(),
        offset_of!(MvCadence, phase),
        size_of::<MvRuntimeId>(),
        align_of::<MvRuntimeId>(),
        offset_of!(MvRuntimeId, high),
        offset_of!(MvRuntimeId, low),
        offset_of!(MvRuntimeId, sequence),
        size_of::<MvProcessRef>(),
        align_of::<MvProcessRef>(),
        offset_of!(MvProcessRef, runtime),
        offset_of!(MvProcessRef, id),
        size_of::<MvProcessInfo>(),
        align_of::<MvProcessInfo>(),
        offset_of!(MvProcessInfo, id),
        offset_of!(MvProcessInfo, parent),
        offset_of!(MvProcessInfo, type_id),
        offset_of!(MvProcessInfo, priority),
        offset_of!(MvProcessInfo, status),
        offset_of!(MvProcessInfo, messages),
        offset_of!(MvProcessInfo, creator_id),
        offset_of!(MvProcessInfo, attached),
        size_of::<MvProcessHandleInfo>(),
        align_of::<MvProcessHandleInfo>(),
        offset_of!(MvProcessHandleInfo, reference),
        offset_of!(MvProcessHandleInfo, alive),
        offset_of!(MvProcessHandleInfo, process),
        offset_of!(MvProcessHandleInfo, reason),
        size_of::<MvDiagnosticSnapshot>(),
        align_of::<MvDiagnosticSnapshot>(),
        offset_of!(MvDiagnosticSnapshot, size),
        offset_of!(MvDiagnosticSnapshot, runtime),
        offset_of!(MvDiagnosticSnapshot, planned_ticks),
        offset_of!(MvDiagnosticSnapshot, dropped_seconds),
        offset_of!(MvDiagnosticSnapshot, queued_messages),
        offset_of!(MvDiagnosticSnapshot, retained_commands),
        offset_of!(MvDiagnosticSnapshot, callback_active),
        offset_of!(MvDiagnosticSnapshot, timestamp_available),
        offset_of!(MvDiagnosticSnapshot, availability),
        size_of::<MvPlatformDiagnosticSnapshot>(),
        align_of::<MvPlatformDiagnosticSnapshot>(),
        offset_of!(MvPlatformDiagnosticSnapshot, availability),
        offset_of!(MvPlatformDiagnosticSnapshot, window_end_calls),
        offset_of!(MvPlatformDiagnosticSnapshot, textures),
        offset_of!(MvPlatformDiagnosticSnapshot, fonts),
        offset_of!(MvPlatformDiagnosticSnapshot, decoded_sound_samples),
        offset_of!(MvPlatformDiagnosticSnapshot, music_streams),
        offset_of!(MvPlatformDiagnosticSnapshot, sound_instances),
        offset_of!(MvPlatformDiagnosticSnapshot, reserved),
        MV_DIAG_TRACE as usize,
        MV_DIAG_DEBUG as usize,
        MV_DIAG_INFO as usize,
        MV_DIAG_WARN as usize,
        MV_DIAG_ERROR as usize,
        MV_DIAG_OFF as usize,
        MV_DIAG_ORIGIN_HOST as usize,
        MV_DIAG_ORIGIN_GAME_LUA as usize,
        MV_DIAG_ORIGIN_GAME_RUST as usize,
        MV_DIAG_ORIGIN_BINDING as usize,
        MV_DIAG_ORIGIN_ENGINE as usize,
        MV_DIAG_ORIGIN_BACKEND as usize,
        MV_DIAGNOSTIC_CORE_AVAILABLE as usize,
        MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE as usize,
        MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE as usize,
        MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE as usize,
        MV_OK as usize,
        MV_INVALID_ARGUMENT as usize,
        MV_OVERFLOW as usize,
        MV_NOT_FOUND as usize,
        MV_OUT_OF_MEMORY as usize,
        MV_BUSY as usize,
        MV_PROCESS_ERROR as usize,
        MV_QUEUE_FULL as usize,
        MV_QUEUE_EMPTY as usize,
        MV_BUFFER_TOO_SMALL as usize,
        MV_IO_ERROR as usize,
        MV_SIGNAL_SLEEP as usize,
        MV_SIGNAL_FREEZE as usize,
        MV_SIGNAL_WAKEUP as usize,
        MV_SIGNAL_KILL as usize,
        MV_STEP_YIELD as usize,
        MV_STEP_DONE as usize,
        MV_STEP_ERROR as usize,
        MV_PROCESS_RUNNING as usize,
        MV_PROCESS_SLEEPING as usize,
        MV_PROCESS_FROZEN as usize,
        MV_END_KILLED as usize,
        MV_END_RETURNED as usize,
        MV_END_ERROR as usize,
        size_of::<MvLineageInfo>(),
        align_of::<MvLineageInfo>(),
        offset_of!(MvLineageInfo, id),
        offset_of!(MvLineageInfo, creator_id),
        offset_of!(MvLineageInfo, alive),
        size_of::<MvRect>(),
        align_of::<MvRect>(),
        offset_of!(MvRect, x),
        offset_of!(MvRect, y),
        offset_of!(MvRect, width),
        offset_of!(MvRect, height),
        size_of::<MvCollisionShape>(),
        align_of::<MvCollisionShape>(),
        offset_of!(MvCollisionShape, kind),
        offset_of!(MvCollisionShape, width),
        offset_of!(MvCollisionShape, height),
        offset_of!(MvCollisionShape, radius),
        offset_of!(MvCollisionShape, offset_x),
        offset_of!(MvCollisionShape, offset_y),
        size_of::<MvCollisionTransform>(),
        align_of::<MvCollisionTransform>(),
        offset_of!(MvCollisionTransform, x),
        offset_of!(MvCollisionTransform, y),
        offset_of!(MvCollisionTransform, angle),
        offset_of!(MvCollisionTransform, scale),
        size_of::<MvCollisionSweep>(),
        align_of::<MvCollisionSweep>(),
        offset_of!(MvCollisionSweep, hit),
        offset_of!(MvCollisionSweep, id),
        offset_of!(MvCollisionSweep, fraction),
        offset_of!(MvCollisionSweep, normal_x),
        offset_of!(MvCollisionSweep, normal_y),
        size_of::<MvCollisionPoint>(),
        align_of::<MvCollisionPoint>(),
        offset_of!(MvCollisionPoint, x),
        offset_of!(MvCollisionPoint, y),
        size_of::<MvCollisionRayHit>(),
        align_of::<MvCollisionRayHit>(),
        offset_of!(MvCollisionRayHit, hit),
        offset_of!(MvCollisionRayHit, id),
        offset_of!(MvCollisionRayHit, fraction),
        offset_of!(MvCollisionRayHit, distance),
        offset_of!(MvCollisionRayHit, point_x),
        offset_of!(MvCollisionRayHit, point_y),
        offset_of!(MvCollisionRayHit, normal_x),
        offset_of!(MvCollisionRayHit, normal_y),
        size_of::<MvCollisionFilter>(),
        align_of::<MvCollisionFilter>(),
        offset_of!(MvCollisionFilter, type_id),
        offset_of!(MvCollisionFilter, exclude),
        size_of::<MvCollisionWorldRect>(),
        align_of::<MvCollisionWorldRect>(),
        offset_of!(MvCollisionWorldRect, id),
        offset_of!(MvCollisionWorldRect, rect),
        MV_COLLISION_CIRCLE as usize,
        MV_COLLISION_RECT as usize,
        size_of::<MvCameraViewport>(),
        align_of::<MvCameraViewport>(),
        offset_of!(MvCameraViewport, x),
        offset_of!(MvCameraViewport, y),
        offset_of!(MvCameraViewport, width),
        offset_of!(MvCameraViewport, height),
        size_of::<MvCamera>(),
        align_of::<MvCamera>(),
        offset_of!(MvCamera, x),
        offset_of!(MvCamera, y),
        offset_of!(MvCamera, viewport),
        offset_of!(MvCamera, zoom),
        size_of::<MvAnimationFrame>(),
        align_of::<MvAnimationFrame>(),
        offset_of!(MvAnimationFrame, graph_id),
        offset_of!(MvAnimationFrame, duration_us),
        size_of::<MvAnimationSample>(),
        align_of::<MvAnimationSample>(),
        offset_of!(MvAnimationSample, index),
        offset_of!(MvAnimationSample, graph_id),
        size_of::<MvAnimationState>(),
        align_of::<MvAnimationState>(),
        offset_of!(MvAnimationState, elapsed_us),
        offset_of!(MvAnimationState, remainder),
        offset_of!(MvAnimationState, tick_rate),
        size_of::<MvProcessDrawInfo>(),
        align_of::<MvProcessDrawInfo>(),
        offset_of!(MvProcessDrawInfo, id),
        offset_of!(MvProcessDrawInfo, z),
        size_of::<MvColor>(),
        align_of::<MvColor>(),
        offset_of!(MvColor, r),
        offset_of!(MvColor, g),
        offset_of!(MvColor, b),
        offset_of!(MvColor, a),
        size_of::<MvProcessVisual>(),
        align_of::<MvProcessVisual>(),
        offset_of!(MvProcessVisual, alpha),
        offset_of!(MvProcessVisual, tint),
        offset_of!(MvProcessVisual, blend),
        size_of::<MvGraphic>(),
        align_of::<MvGraphic>(),
        offset_of!(MvGraphic, shape),
        offset_of!(MvGraphic, color),
        size_of::<MvCameraRef>(),
        align_of::<MvCameraRef>(),
        offset_of!(MvCameraRef, runtime),
        offset_of!(MvCameraRef, id),
        size_of::<MvStorageConfig>(),
        align_of::<MvStorageConfig>(),
        offset_of!(MvStorageConfig, app_id),
        offset_of!(MvStorageConfig, directory),
        offset_of!(MvStorageConfig, android_internal_base),
        size_of::<MvStorageEntry>(),
        align_of::<MvStorageEntry>(),
        offset_of!(MvStorageEntry, name),
        offset_of!(MvStorageEntry, kind),
        MV_STORAGE_OK as usize,
        MV_STORAGE_INVALID_ARGUMENT as usize,
        MV_STORAGE_MISSING as usize,
        MV_STORAGE_INVALID_IDENTITY as usize,
        MV_STORAGE_UNCONFIGURED as usize,
        MV_STORAGE_INVALID_PATH as usize,
        MV_STORAGE_WRONG_KIND as usize,
        MV_STORAGE_UNSUPPORTED as usize,
        MV_STORAGE_LIMIT as usize,
        MV_STORAGE_OUT_OF_MEMORY as usize,
        MV_STORAGE_PERMISSION as usize,
        MV_STORAGE_IO as usize,
        MV_STORAGE_POST_COMMIT as usize,
        MV_STORAGE_KIND_FILE as usize,
        MV_STORAGE_KIND_DIRECTORY as usize,
    ];
    assert!(
        native.len() == rust.len(),
        "native ABI layout count mismatch"
    );
    let mut index = 0;
    while index < rust.len() {
        assert!(
            native[index] == rust[index],
            "native ABI layout/value mismatch"
        );
        index += 1;
    }
};

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn linked_core_checks_version_and_invalid_contexts() {
        assert_eq!(check_abi(), Ok(()));
        // SAFETY: the C contract permits invalid creation settings and NULL
        // destruction. This test owns and destroys the successful context.
        unsafe {
            assert!(mv_context_create(0.0, 5).is_null());
            let ctx = mv_context_create(60.0, 5);
            assert!(!ctx.is_null());
            let mut steps = 42;
            assert_eq!(
                mv_context_advance(ctx, -1.0, &mut steps),
                MV_INVALID_ARGUMENT
            );
            assert_eq!(steps, 42);
            assert_eq!(mv_process_tick(ctx), MV_OK);
            mv_context_destroy(ctx);
            mv_context_destroy(std::ptr::null_mut());
        }
    }

    #[test]
    fn collision_abi_roundtrips_asymmetric_values() {
        check_abi().unwrap();
        unsafe extern "C" fn idle(_: *mut MvContext, _: u64, _: *mut c_void) -> c_int {
            MV_STEP_YIELD
        }
        // SAFETY: this test owns the world and provides initialized, exclusive
        // outputs. All values are copied by the native API. The process callback
        // is valid for the context lifetime and does not unwind.
        unsafe {
            let world = mv_collision_world_create();
            assert!(!world.is_null());
            let rect = MvRect {
                x: 1.25,
                y: -3.5,
                width: 7.75,
                height: 2.125,
            };
            let mut id = 0;
            assert_eq!(mv_collision_world_add_rect(world, rect, &mut id), 1);
            assert_eq!(id, 1);
            let mut stored = MvCollisionWorldRect::default();
            let mut total = 0;
            assert_eq!(
                mv_collision_world_rects(world, &mut stored, 1, &mut total),
                MV_OK
            );
            assert_eq!(total, 1);
            assert_eq!(stored.id, 1);
            assert_eq!(stored.rect, rect);

            let from = MvCollisionPoint { x: -2.25, y: -2.5 };
            let to = MvCollisionPoint { x: 12.5, y: -2.5 };
            let mut hit = MvCollisionRayHit::default();
            assert_eq!(mv_collision_world_raycast(world, from, to, &mut hit), 1);
            assert_eq!(hit.hit, 1);
            assert_eq!(hit.id, 1);
            assert_eq!(hit.point_y, from.y);
            assert_eq!(hit.normal_x, -1.0);
            mv_collision_world_destroy(world);

            let ctx = mv_context_create(60.0, 5);
            assert!(!ctx.is_null());
            let mut process_id = 0;
            assert_eq!(
                mv_process_spawn(
                    ctx,
                    0,
                    0,
                    Some(idle),
                    None,
                    std::ptr::null_mut(),
                    &mut process_id
                ),
                MV_OK
            );
            assert_eq!(
                mv_process_set_type(ctx, process_id, 0x1234_5678_9abc_def0),
                MV_OK
            );
            let mut reference = MvProcessRef::default();
            assert_eq!(
                mv_process_ref_create(ctx, process_id, &mut reference),
                MV_OK
            );
            let shape = MvCollisionShape {
                kind: MV_COLLISION_CIRCLE,
                radius: 2.5,
                ..Default::default()
            };
            assert_eq!(
                mv_process_collider_set(
                    ctx,
                    reference,
                    shape,
                    MvCollisionTransform {
                        x: 1.25,
                        y: -0.5,
                        angle: 17.0,
                        scale: 1.0,
                    }
                ),
                MV_OK
            );
            let mut found = MvProcessRef::default();
            let mut count = 0;
            let filter = MvCollisionFilter {
                type_id: 0x1234_5678_9abc_def0,
                exclude: MvProcessRef::default(),
            };
            assert_eq!(
                mv_process_query(
                    ctx,
                    shape,
                    MvCollisionTransform {
                        x: 1.25,
                        y: -0.5,
                        angle: 0.0,
                        scale: 1.0
                    },
                    filter,
                    &mut found,
                    1,
                    &mut count,
                ),
                MV_OK
            );
            assert_eq!(count, 1);
            assert_eq!(found.id, process_id);
            mv_context_destroy(ctx);
        }
    }

    #[test]
    fn callbacks_and_owned_handles_follow_native_cleanup() {
        #[derive(Default)]
        struct State {
            calls: u32,
            drops: u32,
        }
        unsafe extern "C" fn step(_: *mut MvContext, _: u64, user: *mut c_void) -> c_int {
            // SAFETY: this test keeps State live and exclusively callback-owned
            // during each native tick. The callback never unwinds across C.
            let state = unsafe { &mut *user.cast::<State>() };
            state.calls += 1;
            if state.calls == 2 {
                MV_STEP_DONE
            } else {
                MV_STEP_YIELD
            }
        }
        unsafe extern "C" fn destroy(user: *mut c_void) {
            // SAFETY: native cleanup happens before the test's State ends.
            unsafe {
                (*user.cast::<State>()).drops += 1;
            }
        }
        check_abi().unwrap();
        let mut state = State::default();
        // SAFETY: all native outputs use valid storage. Context and handle are
        // destroyed once; State remains live until after context destruction.
        unsafe {
            let ctx = mv_context_create(60.0, 5);
            assert!(!ctx.is_null());
            let mut id = 0;
            assert_eq!(
                mv_process_spawn(
                    ctx,
                    0,
                    0,
                    Some(step),
                    Some(destroy),
                    (&mut state as *mut State).cast(),
                    &mut id
                ),
                MV_OK
            );
            let mut reference = MvProcessRef::default();
            assert_eq!(mv_process_ref_create(ctx, id, &mut reference), MV_OK);
            let mut handle = std::ptr::null_mut();
            assert_eq!(mv_process_handle_create(ctx, reference, &mut handle), MV_OK);
            assert_eq!(state.calls, 0);
            assert_eq!(mv_process_tick(ctx), MV_OK);
            assert_eq!(state.calls, 1);
            assert_eq!(state.drops, 0);
            assert_eq!(mv_process_tick(ctx), MV_OK);
            assert_eq!(state.calls, 2);
            assert_eq!(state.drops, 1);
            mv_context_destroy(ctx);
            let mut info = MvProcessHandleInfo::default();
            assert_eq!(mv_process_handle_snapshot(handle, &mut info), MV_OK);
            assert_eq!(info.reference, reference);
            assert_eq!(info.alive, 0);
            assert_eq!(info.reason, MV_END_RETURNED);
            mv_process_handle_destroy(handle);
            assert_eq!(state.drops, 1);
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvCameraViewport {
    pub x: c_int,
    pub y: c_int,
    pub width: c_int,
    pub height: c_int,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvCamera {
    pub x: f64,
    pub y: f64,
    pub viewport: MvCameraViewport,
    pub zoom: f64,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvCameraRef {
    pub runtime: MvRuntimeId,
    pub id: u64,
}
unsafe extern "C" {
    pub fn mv_process_region_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        region: *const MvCameraViewport,
    ) -> c_int;
    pub fn mv_process_region_get(
        ctx: *mut MvContext,
        process: MvProcessRef,
        region: *mut MvCameraViewport,
        present: *mut c_int,
    ) -> c_int;
    pub fn mv_process_scroll_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: f32,
        y: f32,
    ) -> c_int;
    pub fn mv_process_scroll_get(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: *mut f32,
        y: *mut f32,
    ) -> c_int;
    pub fn mv_process_view_clip(
        ctx: *mut MvContext,
        process: MvProcessRef,
        host: *const MvCameraViewport,
        width: c_int,
        height: c_int,
        out: *mut MvCameraViewport,
    ) -> c_int;
    pub fn mv_process_view_offset(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: *mut f64,
        y: *mut f64,
    ) -> c_int;
    pub fn mv_camera_main(ctx: *mut MvContext, out: *mut MvCameraRef) -> c_int;
    pub fn mv_camera_create(ctx: *mut MvContext, value: MvCamera, out: *mut MvCameraRef) -> c_int;
    pub fn mv_camera_get(ctx: *mut MvContext, camera: MvCameraRef, out: *mut MvCamera) -> c_int;
    pub fn mv_camera_put(ctx: *mut MvContext, camera: MvCameraRef, value: MvCamera) -> c_int;
    pub fn mv_camera_close(ctx: *mut MvContext, camera: MvCameraRef) -> c_int;
    pub fn mv_process_camera_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        camera: *const MvCameraRef,
    ) -> c_int;
    pub fn mv_process_camera_get(
        ctx: *mut MvContext,
        process: MvProcessRef,
        out: *mut MvCameraRef,
    ) -> c_int;
    pub fn mv_process_camera_resolve(
        ctx: *mut MvContext,
        process: MvProcessRef,
        out: *mut MvCamera,
    ) -> c_int;
}

unsafe extern "C" {
    pub fn mv_camera_init(
        camera: *mut MvCamera,
        x: f64,
        y: f64,
        viewport: *const MvCameraViewport,
    ) -> c_int;
    pub fn mv_camera_set(camera: *mut MvCamera, x: f64, y: f64) -> c_int;
    pub fn mv_camera_move(camera: *mut MvCamera, dx: f64, dy: f64) -> c_int;
    pub fn mv_camera_set_zoom(camera: *mut MvCamera, zoom: f64) -> c_int;
    pub fn mv_camera_zoom(camera: *const MvCamera, out: *mut f64) -> c_int;
    pub fn mv_camera_project(
        camera: *const MvCamera,
        world_x: f64,
        world_y: f64,
        scroll_x: f64,
        scroll_y: f64,
        screen_x: *mut f64,
        screen_y: *mut f64,
    ) -> c_int;
    pub fn mv_camera_to_screen(
        camera: *const MvCamera,
        world_x: f64,
        world_y: f64,
        screen_x: *mut f64,
        screen_y: *mut f64,
    ) -> c_int;
    pub fn mv_camera_to_world(
        camera: *const MvCamera,
        screen_x: f64,
        screen_y: f64,
        world_x: *mut f64,
        world_y: *mut f64,
    ) -> c_int;
    pub fn mv_camera_follow_step(
        camera: *mut MvCamera,
        ctx: *mut MvContext,
        target: *mut MvProcessRef,
        window_width: c_int,
        window_height: c_int,
    ) -> c_int;
    pub fn mv_camera_center(
        camera: *mut MvCamera,
        target_x: f64,
        target_y: f64,
        window_width: c_int,
        window_height: c_int,
    ) -> c_int;
    pub fn mv_camera_clip(
        camera: *const MvCamera,
        region: *const MvCameraViewport,
        screen_width: c_int,
        screen_height: c_int,
        out: *mut MvCameraViewport,
    ) -> c_int;
}

#[repr(C)]
pub struct MvText {
    _private: [u8; 0],
}
#[repr(C)]
pub struct MvAnimation {
    _private: [u8; 0],
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvAnimationFrame {
    pub graph_id: c_int,
    pub duration_us: u64,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvAnimationSample {
    pub index: usize,
    pub graph_id: c_int,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MvAnimationState {
    pub elapsed_us: u64,
    pub remainder: u32,
    pub tick_rate: u32,
}
unsafe extern "C" {
    pub fn mv_animation_create(
        frames: *const MvAnimationFrame,
        count: usize,
        r#loop: c_int,
    ) -> *mut MvAnimation;
    pub fn mv_animation_destroy(animation: *mut MvAnimation) -> ();
    pub fn mv_animation_sample(
        animation: *const MvAnimation,
        elapsed_us: u64,
        out: *mut MvAnimationSample,
    ) -> c_int;
    pub fn mv_animation_advance(
        animation: *const MvAnimation,
        state: *mut MvAnimationState,
        tick_rate: u32,
    ) -> c_int;
}

#[cfg(feature = "assets")]
pub mod assets;

#[cfg(feature = "graphics")]
pub mod graphics;

unsafe extern "C" {
    pub fn mv_text_entry_create(
        ctx: *mut MvContext,
        owner: *const MvProcessRef,
        value: *const c_char,
        x: c_int,
        y: c_int,
        alignment: c_int,
        out: *mut u64,
    ) -> c_int;
    pub fn mv_text_entry_update(
        ctx: *mut MvContext,
        id: u64,
        value: *const c_char,
        x: c_int,
        y: c_int,
        alignment: c_int,
    ) -> c_int;
    pub fn mv_text_entry_read(
        ctx: *mut MvContext,
        id: u64,
        value: *mut *const c_char,
        x: *mut c_int,
        y: *mut c_int,
        alignment: *mut c_int,
    ) -> c_int;
    pub fn mv_text_entry_remove(ctx: *mut MvContext, id: u64) -> c_int;
    pub fn mv_text_entries(
        ctx: *mut MvContext,
        ids: *mut u64,
        capacity: usize,
        required: *mut usize,
    ) -> c_int;
    pub fn mv_text_create(
        value: *const c_char,
        x: c_int,
        y: c_int,
        alignment: c_int,
        out: *mut *mut MvText,
    ) -> c_int;
    pub fn mv_text_update(
        text: *mut MvText,
        value: *const c_char,
        x: c_int,
        y: c_int,
        alignment: c_int,
    ) -> c_int;
    pub fn mv_text_read(
        text: *const MvText,
        value: *mut *const c_char,
        x: *mut c_int,
        y: *mut c_int,
        alignment: *mut c_int,
    ) -> c_int;
    pub fn mv_text_destroy(text: *mut MvText);
    pub fn mv_text_aligned_x(x: c_int, width: c_int, alignment: c_int, out: *mut c_int) -> c_int;
    pub fn mv_graphic_rect(
        width: f64,
        height: f64,
        top_left: c_int,
        out: *mut MvCollisionShape,
    ) -> c_int;
    pub fn mv_graphic_circle(radius: f64, out: *mut MvCollisionShape) -> c_int;
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct MvProcessDrawInfo {
    pub id: MvProcessId,
    pub z: f64,
}
unsafe extern "C" {
    pub fn mv_process_position(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: *mut f64,
        y: *mut f64,
    ) -> c_int;
    pub fn mv_process_set_position(
        ctx: *mut MvContext,
        process: MvProcessRef,
        x: f64,
        y: f64,
    ) -> c_int;
    pub fn mv_process_angle(ctx: *mut MvContext, process: MvProcessRef, out: *mut f64) -> c_int;
    pub fn mv_process_set_angle(ctx: *mut MvContext, process: MvProcessRef, value: f64) -> c_int;
    pub fn mv_process_scale(ctx: *mut MvContext, process: MvProcessRef, out: *mut f64) -> c_int;
    pub fn mv_process_set_scale(ctx: *mut MvContext, process: MvProcessRef, value: f64) -> c_int;
    pub fn mv_process_alpha(ctx: *mut MvContext, process: MvProcessRef, out: *mut f64) -> c_int;
    pub fn mv_process_set_alpha(ctx: *mut MvContext, process: MvProcessRef, value: f64) -> c_int;
    pub fn mv_process_tint(ctx: *mut MvContext, process: MvProcessRef, out: *mut MvColor) -> c_int;
    pub fn mv_process_set_tint(ctx: *mut MvContext, process: MvProcessRef, value: MvColor)
    -> c_int;
    pub fn mv_process_blend(ctx: *mut MvContext, process: MvProcessRef, out: *mut c_int) -> c_int;
    pub fn mv_process_set_blend(ctx: *mut MvContext, process: MvProcessRef, value: c_int) -> c_int;
    pub fn mv_process_z(ctx: *mut MvContext, process: MvProcessRef, out: *mut f64) -> c_int;
    pub fn mv_process_set_z(ctx: *mut MvContext, process: MvProcessRef, z: f64) -> c_int;
    pub fn mv_process_draw_order(
        ctx: *mut MvContext,
        out: *mut MvProcessDrawInfo,
        capacity: usize,
        total: *mut usize,
    ) -> c_int;
}

unsafe extern "C" {
    pub fn mv_graphic_sprite(
        width: c_int,
        height: c_int,
        pivot_x: f64,
        pivot_y: f64,
        out: *mut MvCollisionShape,
    ) -> c_int;
}

unsafe extern "C" {
    pub fn mv_animation_retain(animation: *mut MvAnimation) -> c_int;
    pub fn mv_process_animation_clock_set(
        ctx: *mut MvContext,
        process: MvProcessRef,
        animation: *mut MvAnimation,
        tick_rate: u32,
    ) -> c_int;
    pub fn mv_process_animation_clock_get(
        ctx: *mut MvContext,
        process: MvProcessRef,
        state: *mut MvAnimationState,
        sample: *mut MvAnimationSample,
        present: *mut c_int,
    ) -> c_int;
    pub fn mv_process_animation_clock_clear(ctx: *mut MvContext, process: MvProcessRef) -> c_int;
}

unsafe extern "C" {
    pub fn mv_animation_count(animation: *const MvAnimation) -> usize;
}
