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
#include "malvado/platform.h"
#include "malvado/collision.h"
#include "malvado/camera.h"
#include "malvado/animation.h"
#include "malvado/graphic.h"
#include "malvado/text.h"
#include "malvado/color.h"
#include "malvado/palette.h"
#include "malvado/timing.h"
#include "malvado/storage.h"
_Static_assert(_Generic(&mv_game_ticks, MvResult (*)(MvContext *, uint64_t *): 1, default: 0), "mv_game_ticks signature");
_Static_assert(_Generic(&mv_game_time_ms, MvResult (*)(MvContext *, double *): 1, default: 0), "mv_game_time_ms signature");
_Static_assert(_Generic(&mv_process_wait_deferred, MvResult (*)(MvContext *, MvProcessId, double, uint64_t *): 1, default: 0), "mv_process_wait_deferred signature");
_Static_assert(_Generic(&mv_timer_create, MvResult (*)(MvContext *, double, MvTimer **): 1, default: 0), "mv_timer_create signature");
_Static_assert(_Generic(&mv_time_ms, MvResult (*)(double *): 1, default: 0), "mv_time_ms signature");
_Static_assert(_Generic(&mv_process_wait, MvResult (*)(MvContext *, MvProcessId, double): 1, default: 0), "mv_process_wait signature");
_Static_assert(_Generic(&mv_process_wait_ready, MvResult (*)(MvContext *, MvProcessId, int *): 1, default: 0), "mv_process_wait_ready signature");
_Static_assert(_Generic(&mv_process_wait_cancel, MvResult (*)(MvContext *, MvProcessId, uint64_t): 1, default: 0), "mv_process_wait_cancel signature");
_Static_assert(_Generic(&mv_timer_elapsed, MvResult (*)(MvContext *, const MvTimer *, double *): 1, default: 0), "mv_timer_elapsed signature");
_Static_assert(_Generic(&mv_timer_remaining, MvResult (*)(MvContext *, const MvTimer *, double *): 1, default: 0), "mv_timer_remaining signature");
_Static_assert(_Generic(&mv_timer_finished, MvResult (*)(MvContext *, const MvTimer *, int *): 1, default: 0), "mv_timer_finished signature");
_Static_assert(_Generic(&mv_timer_paused, MvResult (*)(MvContext *, const MvTimer *, int *): 1, default: 0), "mv_timer_paused signature");
_Static_assert(_Generic(&mv_timer_reset, MvResult (*)(MvContext *, MvTimer *, const double *): 1, default: 0), "mv_timer_reset signature");
_Static_assert(_Generic(&mv_timer_pause, MvResult (*)(MvContext *, MvTimer *): 1, default: 0), "mv_timer_pause signature");
_Static_assert(_Generic(&mv_timer_resume, MvResult (*)(MvContext *, MvTimer *): 1, default: 0), "mv_timer_resume signature");
_Static_assert(_Generic(&mv_timer_destroy, void (*)(MvTimer *): 1, default: 0), "mv_timer_destroy signature");
#include <stdio.h>
#include <string.h>
_Static_assert(_Generic(&mv_abi_version, uint32_t (*)(void): 1, default: 0), "mv_abi_version signature");
_Static_assert(_Generic(&mv_version_string, const char * (*)(void): 1, default: 0), "mv_version_string signature");
_Static_assert(_Generic(&mv_context_create, MvContext * (*)(double, unsigned): 1, default: 0), "mv_context_create signature");
_Static_assert(_Generic(&mv_context_create_with_game_dir, MvContext * (*)(double, unsigned, const char *): 1, default: 0), "mv_context_create_with_game_dir signature");
_Static_assert(_Generic(&mv_context_create_with_game_dir_and_info, MvContext * (*)(double, unsigned, const char *, const MvGameInfo *): 1, default: 0), "mv_context_create_with_game_dir_and_info signature");
_Static_assert(_Generic(&mv_game_info, MvResult (*)(const MvContext *, MvGameInfo *): 1, default: 0), "mv_game_info signature");
_Static_assert(_Generic(&mv_debug_set, MvResult (*)(MvContext *, uint32_t, uint32_t): 1, default: 0), "mv_debug_set signature");
_Static_assert(_Generic(&mv_debug_config, MvResult (*)(const MvContext *, uint32_t *): 1, default: 0), "mv_debug_config signature");
_Static_assert(MV_DEBUG_DEFAULT == (MV_DEBUG_FPS | MV_DEBUG_STATS | MV_DEBUG_COLLIDERS | MV_DEBUG_WORLD), "native debug preset");
_Static_assert(_Generic(&mv_resolve_asset_path, MvResult (*)(const MvContext *, const char *, char *, size_t, size_t *): 1, default: 0), "mv_resolve_asset_path signature");
_Static_assert(_Generic(&mv_asset_read, MvResult (*)(const MvContext *, const char *, char **, size_t *): 1, default: 0), "mv_asset_read signature");
_Static_assert(_Generic(&mv_asset_bytes_free, void (*)(char *): 1, default: 0), "mv_asset_bytes_free signature");
_Static_assert(_Generic(&mv_context_destroy, void (*)(MvContext *): 1, default: 0), "mv_context_destroy signature");
_Static_assert(_Generic(&mv_context_runtime_id, MvResult (*)(MvContext *, MvRuntimeId *): 1, default: 0), "mv_context_runtime_id signature");
_Static_assert(_Generic(&mv_context_advance, MvResult (*)(MvContext *, double, unsigned *): 1, default: 0), "mv_context_advance signature");
_Static_assert(_Generic(&mv_context_ticks, uint64_t (*)(const MvContext *): 1, default: 0), "mv_context_ticks signature");
_Static_assert(_Generic(&mv_diagnostic_set_level, MvResult (*)(MvContext *, MvDiagnosticLevel): 1, default: 0), "mv_diagnostic_set_level signature");
_Static_assert(_Generic(&mv_diagnostic_get_level, MvResult (*)(MvContext *, MvDiagnosticLevel *): 1, default: 0), "mv_diagnostic_get_level signature");
_Static_assert(_Generic(&mv_diagnostic_log, MvResult (*)(MvContext *, MvDiagnosticLevel, MvDiagnosticOrigin, const void *, size_t): 1, default: 0), "mv_diagnostic_log signature");
_Static_assert(_Generic(&mv_diagnostic_snapshot, MvResult (*)(MvContext *, MvDiagnosticSnapshot *): 1, default: 0), "mv_diagnostic_snapshot signature");
_Static_assert(_Generic(&mv_platform_diagnostic_snapshot, MvResult (*)(MvPlatformDiagnosticSnapshot *): 1, default: 0), "mv_platform_diagnostic_snapshot signature");
_Static_assert(_Generic(&mv_context_dropped_seconds, double (*)(const MvContext *): 1, default: 0), "mv_context_dropped_seconds signature");
_Static_assert(_Generic(&mv_cadence_step, int (*)(MvCadence *, unsigned): 1, default: 0), "mv_cadence_step signature");
_Static_assert(_Generic(&mv_process_spawn, MvResult (*)(MvContext *, uint64_t, int64_t, MvProcessStep, MvProcessDestroy, void *, uint64_t *): 1, default: 0), "mv_process_spawn signature");
_Static_assert(_Generic(&mv_process_spawn_related, MvResult (*)(MvContext *, uint64_t, uint64_t, int64_t, MvProcessStep, MvProcessDestroy, void *, uint64_t *): 1, default: 0), "mv_process_spawn_related signature");
_Static_assert(_Generic(&mv_process_spawn_related_with_visual, MvResult (*)(MvContext *, uint64_t, uint64_t, int64_t, MvProcessStep, MvProcessDestroy, void *, MvProcessVisual, uint64_t *): 1, default: 0), "mv_process_spawn_related_with_visual signature");
_Static_assert(_Generic(&mv_process_alpha, MvResult (*)(MvContext *, MvProcessRef, double *): 1, default: 0), "mv_process_alpha signature");
_Static_assert(_Generic(&mv_process_set_alpha, MvResult (*)(MvContext *, MvProcessRef, double): 1, default: 0), "mv_process_set_alpha signature");
_Static_assert(_Generic(&mv_process_tint, MvResult (*)(MvContext *, MvProcessRef, MvColor *): 1, default: 0), "mv_process_tint signature");
_Static_assert(_Generic(&mv_process_set_tint, MvResult (*)(MvContext *, MvProcessRef, MvColor): 1, default: 0), "mv_process_set_tint signature");
_Static_assert(_Generic(&mv_process_blend, MvResult (*)(MvContext *, MvProcessRef, MvBlend *): 1, default: 0), "mv_process_blend signature");
_Static_assert(_Generic(&mv_process_set_blend, MvResult (*)(MvContext *, MvProcessRef, MvBlend): 1, default: 0), "mv_process_set_blend signature");
_Static_assert(sizeof(MvBlend) == sizeof(int), "blend enum size");
_Static_assert(MV_BLEND_ALPHA == 0 && MV_BLEND_ADD == 1 && MV_BLEND_MULTIPLY == 2, "blend enum values");
_Static_assert(_Generic(&mv_process_tick, MvResult (*)(MvContext *): 1, default: 0), "mv_process_tick signature");
_Static_assert(_Generic(&mv_process_count, size_t (*)(const MvContext *): 1, default: 0), "mv_process_count signature");
_Static_assert(_Generic(&mv_process_signal, MvResult (*)(MvContext *, uint64_t, MvSignal, int): 1, default: 0), "mv_process_signal signature");
_Static_assert(_Generic(&mv_process_kill, MvResult (*)(MvContext *, MvProcessRef, int *): 1, default: 0), "mv_process_kill signature");
_Static_assert(_Generic(&mv_process_ref_create, MvResult (*)(MvContext *, uint64_t, MvProcessRef *): 1, default: 0), "mv_process_ref_create signature");
_Static_assert(_Generic(&mv_process_ref_resolve, MvResult (*)(MvContext *, MvProcessRef, uint64_t *): 1, default: 0), "mv_process_ref_resolve signature");
_Static_assert(_Generic(&mv_process_handle_create, MvResult (*)(MvContext *, MvProcessRef, MvProcessHandle * *): 1, default: 0), "mv_process_handle_create signature");
_Static_assert(_Generic(&mv_process_handle_snapshot, MvResult (*)(const MvProcessHandle *, MvProcessHandleInfo *): 1, default: 0), "mv_process_handle_snapshot signature");
_Static_assert(_Generic(&mv_process_handle_destroy, void (*)(MvProcessHandle *): 1, default: 0), "mv_process_handle_destroy signature");
_Static_assert(_Generic(&mv_process_info, MvResult (*)(MvContext *, MvProcessRef, MvProcessInfo *): 1, default: 0), "mv_process_info signature");
_Static_assert(_Generic(&mv_process_set_priority, MvResult (*)(MvContext *, uint64_t, int64_t): 1, default: 0), "mv_process_set_priority signature");
_Static_assert(_Generic(&mv_process_set_type, MvResult (*)(MvContext *, uint64_t, uint64_t): 1, default: 0), "mv_process_set_type signature");
_Static_assert(_Generic(&mv_resource_create, MvResult (*)(MvContext *, const MvProcessRef *, void *, MvResourceDestroy, MvResource * *): 1, default: 0), "mv_resource_create signature");
_Static_assert(_Generic(&mv_resource_transfer, MvResult (*)(MvResource *, const MvProcessRef *): 1, default: 0), "mv_resource_transfer signature");
_Static_assert(_Generic(&mv_resource_retain, MvResult (*)(MvResource *): 1, default: 0), "mv_resource_retain signature");
_Static_assert(_Generic(&mv_resource_release, MvResult (*)(MvResource *): 1, default: 0), "mv_resource_release signature");
_Static_assert(_Generic(&mv_resource_data, void * (*)(const MvResource *): 1, default: 0), "mv_resource_data signature");
_Static_assert(_Generic(&mv_process_find, MvResult (*)(MvContext *, uint64_t, MvProcessInfo *, size_t, size_t *): 1, default: 0), "mv_process_find signature");
_Static_assert(_Generic(&mv_process_children, MvResult (*)(MvContext *, uint64_t, uint64_t, MvProcessInfo *, size_t, size_t *): 1, default: 0), "mv_process_children signature");
_Static_assert(_Generic(&mv_process_descendants, MvResult (*)(MvContext *, uint64_t, uint64_t, MvProcessInfo *, size_t, size_t *): 1, default: 0), "mv_process_descendants signature");
_Static_assert(_Generic(&mv_process_creation_children, MvResult (*)(MvContext *, uint64_t, uint64_t, MvProcessInfo *, size_t, size_t *): 1, default: 0), "mv_process_creation_children signature");
_Static_assert(_Generic(&mv_process_creation_descendants, MvResult (*)(MvContext *, uint64_t, uint64_t, MvProcessInfo *, size_t, size_t *): 1, default: 0), "mv_process_creation_descendants signature");
_Static_assert(_Generic(&mv_process_lineage_snapshot, MvResult (*)(MvContext *, MvLineageInfo *, size_t, size_t *): 1, default: 0), "lineage signature");
_Static_assert(_Generic(&mv_process_signal_creation_tree, MvResult (*)(MvContext *, uint64_t, MvSignal): 1, default: 0), "creation tree signal signature");
_Static_assert(_Generic(&mv_rect_overlaps, int (*)(MvRect, MvRect): 1, default: 0), "mv_rect_overlaps signature");
_Static_assert(_Generic(&mv_rect_contains, int (*)(MvRect, double, double): 1, default: 0), "mv_rect_contains signature");
_Static_assert(_Generic(&mv_collision_overlap, int (*)(MvCollisionShape, MvCollisionTransform, MvCollisionShape, MvCollisionTransform): 1, default: 0), "mv_collision_overlap signature");
_Static_assert(_Generic(&mv_collision_contains, int (*)(MvCollisionShape, MvCollisionTransform, MvCollisionPoint): 1, default: 0), "mv_collision_contains signature");
_Static_assert(_Generic(&mv_collision_raycast, int (*)(MvCollisionShape, MvCollisionTransform, MvCollisionPoint, MvCollisionPoint, MvCollisionRayHit *): 1, default: 0), "mv_collision_raycast signature");
_Static_assert(_Generic(&mv_process_query, MvResult (*)(MvContext *, MvCollisionShape, MvCollisionTransform, MvCollisionFilter, MvProcessRef *, size_t, size_t *): 1, default: 0), "mv_process_query signature");
_Static_assert(_Generic(&mv_process_raycast, MvResult (*)(MvContext *, MvCollisionPoint, MvCollisionPoint, MvCollisionFilter, MvProcessRef *, MvCollisionRayHit *): 1, default: 0), "mv_process_raycast signature");
_Static_assert(_Generic(&mv_collision_world_raycast, int (*)(const MvCollisionWorld *, MvCollisionPoint, MvCollisionPoint, MvCollisionRayHit *): 1, default: 0), "mv_collision_world_raycast signature");
_Static_assert(_Generic(&mv_collision_world_overlap_all, MvResult (*)(const MvCollisionWorld *, MvCollisionShape, MvCollisionTransform, size_t *, size_t, size_t *): 1, default: 0), "mv_collision_world_overlap_all signature");
_Static_assert(_Generic(&mv_collision_world_get_rect, int (*)(const MvCollisionWorld *, size_t, MvRect *): 1, default: 0), "mv_collision_world_get_rect signature");
_Static_assert(_Generic(&mv_collision_world_update_rect, int (*)(MvCollisionWorld *, size_t, MvRect): 1, default: 0), "mv_collision_world_update_rect signature");
_Static_assert(_Generic(&mv_collision_world_remove_rect, int (*)(MvCollisionWorld *, size_t): 1, default: 0), "mv_collision_world_remove_rect signature");
_Static_assert(_Generic(&mv_collision_world_rects, MvResult (*)(const MvCollisionWorld *, MvCollisionWorldRect *, size_t, size_t *): 1, default: 0), "mv_collision_world_rects signature");
_Static_assert(_Generic(&mv_process_collider_bind, MvResult (*)(MvContext *, MvProcessRef, const MvCollisionShape *): 1, default: 0), "mv_process_collider_bind signature");
_Static_assert(_Generic(&mv_process_collider_set, MvResult (*)(MvContext *, MvProcessRef, MvCollisionShape, MvCollisionTransform): 1, default: 0), "mv_process_collider_set signature");
_Static_assert(_Generic(&mv_process_collider_clear, MvResult (*)(MvContext *, MvProcessRef): 1, default: 0), "mv_process_collider_clear signature");
_Static_assert(_Generic(&mv_process_collider_test, MvResult (*)(MvContext *, MvProcessRef, MvProcessRef, int *): 1, default: 0), "mv_process_collider_test signature");
_Static_assert(_Generic(&mv_process_collider_first, MvResult (*)(MvContext *, MvProcessRef, uint64_t, MvProcessRef *): 1, default: 0), "mv_process_collider_first signature");
_Static_assert(_Generic(&mv_process_collider_find, MvResult (*)(MvContext *, MvProcessRef, uint64_t, MvProcessRef *, size_t, size_t *): 1, default: 0), "mv_process_collider_find signature");
_Static_assert(_Generic(&mv_collision_world_create, MvCollisionWorld * (*)(void): 1, default: 0), "mv_collision_world_create signature");
_Static_assert(_Generic(&mv_collision_world_destroy, void (*)(MvCollisionWorld *): 1, default: 0), "mv_collision_world_destroy signature");
_Static_assert(_Generic(&mv_collision_world_add_rect, int (*)(MvCollisionWorld *, MvRect, size_t *): 1, default: 0), "mv_collision_world_add_rect signature");
_Static_assert(_Generic(&mv_collision_world_query, int (*)(const MvCollisionWorld *, MvCollisionShape, MvCollisionTransform, size_t *): 1, default: 0), "mv_collision_world_query signature");
_Static_assert(_Generic(&mv_collision_world_sweep, int (*)(const MvCollisionWorld *, MvCollisionShape, MvCollisionTransform, double, double, MvCollisionSweep *): 1, default: 0), "mv_collision_world_sweep signature");
_Static_assert(_Generic(&mv_process_world_query_selected, MvResult (*)(MvContext *, MvProcessRef, const MvCollisionWorld *, size_t *): 1, default: 0), "mv_process_world_query_selected signature");
_Static_assert(_Generic(&mv_process_world_move_selected, MvResult (*)(MvContext *, MvProcessRef, const MvCollisionWorld *, double, double, MvCollisionSweep *): 1, default: 0), "mv_process_world_move_selected signature");
_Static_assert(_Generic(&mv_process_world_query, MvResult (*)(MvContext *, MvProcessRef, const MvCollisionWorld *, const MvCollisionShape *, size_t *): 1, default: 0), "mv_process_world_query signature");
_Static_assert(_Generic(&mv_process_world_move, MvResult (*)(MvContext *, MvProcessRef, const MvCollisionWorld *, const MvCollisionShape *, double, double, MvCollisionSweep *): 1, default: 0), "mv_process_world_move signature");
_Static_assert(_Generic(&mv_collision_world_move, int (*)(const MvCollisionWorld *, MvCollisionShape, MvCollisionTransform *, double, double, MvCollisionSweep *): 1, default: 0), "mv_collision_world_move signature");
_Static_assert(_Generic(&mv_collision_world_visit, int (*)(const MvCollisionWorld *, MvCollisionObstacleVisitor, void *): 1, default: 0), "mv_collision_world_visit signature");
_Static_assert(_Generic(&mv_window_draw_world, int (*)(MvContext *, const MvCollisionWorld *, const MvProcessRef *): 1, default: 0), "mv_window_draw_world signature");
_Static_assert(_Generic(&mv_process_region_set, MvResult (*)(MvContext *, MvProcessRef, const MvCameraViewport *): 1, default: 0), "mv_process_region_set signature");
_Static_assert(_Generic(&mv_process_region_get, MvResult (*)(MvContext *, MvProcessRef, MvCameraViewport *, int *): 1, default: 0), "mv_process_region_get signature");
_Static_assert(_Generic(&mv_process_scroll_set, MvResult (*)(MvContext *, MvProcessRef, float, float): 1, default: 0), "mv_process_scroll_set signature");
_Static_assert(_Generic(&mv_process_scroll_get, MvResult (*)(MvContext *, MvProcessRef, float *, float *): 1, default: 0), "mv_process_scroll_get signature");
_Static_assert(_Generic(&mv_process_view_clip, MvResult (*)(MvContext *, MvProcessRef, const MvCameraViewport *, int, int, MvCameraViewport *): 1, default: 0), "mv_process_view_clip signature");
_Static_assert(_Generic(&mv_process_view_offset, MvResult (*)(MvContext *, MvProcessRef, double *, double *): 1, default: 0), "mv_process_view_offset signature");
_Static_assert(_Generic(&mv_camera_main, MvResult (*)(MvContext *, MvCameraRef *): 1, default: 0), "mv_camera_main signature");
_Static_assert(_Generic(&mv_camera_create, MvResult (*)(MvContext *, MvCamera, MvCameraRef *): 1, default: 0), "mv_camera_create signature");
_Static_assert(_Generic(&mv_camera_get, MvResult (*)(MvContext *, MvCameraRef, MvCamera *): 1, default: 0), "mv_camera_get signature");
_Static_assert(_Generic(&mv_camera_put, MvResult (*)(MvContext *, MvCameraRef, MvCamera): 1, default: 0), "mv_camera_put signature");
_Static_assert(_Generic(&mv_camera_close, MvResult (*)(MvContext *, MvCameraRef): 1, default: 0), "mv_camera_close signature");
_Static_assert(_Generic(&mv_process_camera_set, MvResult (*)(MvContext *, MvProcessRef, const MvCameraRef *): 1, default: 0), "mv_process_camera_set signature");
_Static_assert(_Generic(&mv_process_camera_get, MvResult (*)(MvContext *, MvProcessRef, MvCameraRef *): 1, default: 0), "mv_process_camera_get signature");
_Static_assert(_Generic(&mv_process_camera_resolve, MvResult (*)(MvContext *, MvProcessRef, MvCamera *): 1, default: 0), "mv_process_camera_resolve signature");
_Static_assert(_Generic(&mv_camera_init, int (*)(MvCamera *, double, double, const MvCameraViewport *): 1, default: 0), "mv_camera_init signature");
_Static_assert(_Generic(&mv_camera_set, int (*)(MvCamera *, double, double): 1, default: 0), "mv_camera_set signature");
_Static_assert(_Generic(&mv_camera_move, int (*)(MvCamera *, double, double): 1, default: 0), "mv_camera_move signature");
_Static_assert(_Generic(&mv_camera_set_zoom, int (*)(MvCamera *, double): 1, default: 0), "mv_camera_set_zoom signature");
_Static_assert(_Generic(&mv_camera_zoom, int (*)(const MvCamera *, double *): 1, default: 0), "mv_camera_zoom signature");
_Static_assert(_Generic(&mv_camera_project, int (*)(const MvCamera *, double, double, double, double, double *, double *): 1, default: 0), "mv_camera_project signature");
_Static_assert(_Generic(&mv_camera_to_screen, int (*)(const MvCamera *, double, double, double *, double *): 1, default: 0), "mv_camera_to_screen signature");
_Static_assert(_Generic(&mv_camera_to_world, int (*)(const MvCamera *, double, double, double *, double *): 1, default: 0), "mv_camera_to_world signature");
_Static_assert(_Generic(&mv_camera_follow_step, MvResult (*)(MvCamera *, MvContext *, MvProcessRef *, int, int): 1, default: 0), "mv_camera_follow_step signature");
_Static_assert(_Generic(&mv_camera_center, int (*)(MvCamera *, double, double, int, int): 1, default: 0), "mv_camera_center signature");
_Static_assert(_Generic(&mv_camera_clip, int (*)(const MvCamera *, const MvCameraViewport *, int, int, MvCameraViewport *): 1, default: 0), "mv_camera_clip signature");
_Static_assert(_Generic(&mv_animation_create, MvAnimation * (*)(const MvAnimationFrame *, size_t, int): 1, default: 0), "mv_animation_create signature");
_Static_assert(_Generic(&mv_animation_destroy, void (*)(MvAnimation *): 1, default: 0), "mv_animation_destroy signature");
_Static_assert(_Generic(&mv_animation_sample, int (*)(const MvAnimation *, uint64_t, MvAnimationSample *): 1, default: 0), "mv_animation_sample signature");
_Static_assert(_Generic(&mv_animation_advance, int (*)(const MvAnimation *, MvAnimationState *, unsigned): 1, default: 0), "mv_animation_advance signature");
_Static_assert(_Generic(&mv_graphic_rect, int (*)(double, double, int, MvCollisionShape *): 1, default: 0), "mv_graphic_rect signature");
_Static_assert(_Generic(&mv_process_graphic_set, MvResult (*)(MvContext *, MvProcessRef, MvGraphic): 1, default: 0), "mv_process_graphic_set signature");
_Static_assert(_Generic(&mv_process_graphic_get, MvResult (*)(MvContext *, MvProcessRef, MvGraphic *, int *): 1, default: 0), "mv_process_graphic_get signature");
_Static_assert(_Generic(&mv_process_draw_box, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, int, MvColor): 1, default: 0), "mv_process_draw_box signature");
_Static_assert(_Generic(&mv_process_draw_circle, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, MvColor): 1, default: 0), "mv_process_draw_circle signature");
_Static_assert(sizeof(MvDrawPoint) == 2 * sizeof(int) && offsetof(MvDrawPoint, y) == sizeof(int) && MV_DRAW_MAX_POINTS == 256, "draw point layout");
_Static_assert(_Generic(&mv_process_draw_point, MvResult (*)(MvContext *, MvProcessRef, int, int, MvColor): 1, default: 0), "mv_process_draw_point signature");
_Static_assert(_Generic(&mv_process_draw_line, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, double, MvColor): 1, default: 0), "mv_process_draw_line signature");
_Static_assert(_Generic(&mv_process_draw_rect, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, double, int, double, MvColor): 1, default: 0), "mv_process_draw_rect signature");
_Static_assert(_Generic(&mv_process_draw_circle_styled, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, double, MvColor): 1, default: 0), "mv_process_draw_circle_styled signature");
_Static_assert(_Generic(&mv_process_draw_triangle, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, int, int, int, double, MvColor): 1, default: 0), "mv_process_draw_triangle signature");
_Static_assert(_Generic(&mv_process_draw_ellipse, MvResult (*)(MvContext *, MvProcessRef, int, int, int, int, double, int, double, MvColor): 1, default: 0), "mv_process_draw_ellipse signature");
_Static_assert(_Generic(&mv_process_draw_polygon, MvResult (*)(MvContext *, MvProcessRef, const MvDrawPoint *, size_t, int, double, MvColor): 1, default: 0), "mv_process_draw_polygon signature");
_Static_assert(_Generic(&mv_process_draw_polyline, MvResult (*)(MvContext *, MvProcessRef, const MvDrawPoint *, size_t, int, double, MvColor): 1, default: 0), "mv_process_draw_polyline signature");
_Static_assert(_Generic(&mv_process_draw_arc, MvResult (*)(MvContext *, MvProcessRef, int, int, int, double, double, double, MvColor): 1, default: 0), "mv_process_draw_arc signature");
_Static_assert(_Generic(&mv_process_draw_sector, MvResult (*)(MvContext *, MvProcessRef, int, int, int, double, double, int, double, MvColor): 1, default: 0), "mv_process_draw_sector signature");
_Static_assert(_Generic(&mv_process_draw_bezier, MvResult (*)(MvContext *, MvProcessRef, const MvDrawPoint *, size_t, double, MvColor): 1, default: 0), "mv_process_draw_bezier signature");
_Static_assert(MV_TEXT_ALIGN_LEFT == 0 && MV_TEXT_ALIGN_CENTER == 1 && MV_TEXT_ALIGN_RIGHT == 2, "text alignment values");
_Static_assert(_Generic(&mv_process_draw_text_aligned, MvResult (*)(MvContext *, MvProcessRef, const char *, int, int, int, int, MvColor): 1, default: 0), "mv_process_draw_text_aligned signature");
_Static_assert(_Generic(&mv_process_draw_text, MvResult (*)(MvContext *, MvProcessRef, const char *, int, int, int, MvColor): 1, default: 0), "mv_process_draw_text signature");
_Static_assert(_Generic(&mv_process_draw_count, MvResult (*)(MvContext *, MvProcessRef, size_t *): 1, default: 0), "mv_process_draw_count signature");
_Static_assert(_Generic(&mv_process_draw_clear, MvResult (*)(MvContext *, MvProcessRef): 1, default: 0), "mv_process_draw_clear signature");
_Static_assert(_Generic(&mv_process_graphic_clear, MvResult (*)(MvContext *, MvProcessRef): 1, default: 0), "mv_process_graphic_clear signature");
_Static_assert(_Generic(&mv_graphic_circle, int (*)(double, MvCollisionShape *): 1, default: 0), "mv_graphic_circle signature");
_Static_assert(_Generic(&mv_process_position, MvResult (*)(MvContext *, MvProcessRef, double *, double *): 1, default: 0), "mv_process_position signature");
_Static_assert(_Generic(&mv_process_set_position, MvResult (*)(MvContext *, MvProcessRef, double, double): 1, default: 0), "mv_process_set_position signature");
_Static_assert(_Generic(&mv_process_angle, MvResult (*)(MvContext *, MvProcessRef, double *): 1, default: 0), "mv_process_angle signature");
_Static_assert(_Generic(&mv_process_set_angle, MvResult (*)(MvContext *, MvProcessRef, double): 1, default: 0), "mv_process_set_angle signature");
_Static_assert(_Generic(&mv_process_scale, MvResult (*)(MvContext *, MvProcessRef, double *): 1, default: 0), "mv_process_scale signature");
_Static_assert(_Generic(&mv_process_set_scale, MvResult (*)(MvContext *, MvProcessRef, double): 1, default: 0), "mv_process_set_scale signature");
_Static_assert(_Generic(&mv_lerp, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_lerp signature");
_Static_assert(_Generic(&mv_inverse_lerp, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_inverse_lerp signature");
_Static_assert(_Generic(&mv_clamp, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_clamp signature");
_Static_assert(_Generic(&mv_wrap, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_wrap signature");
_Static_assert(_Generic(&mv_remap, MvResult (*)(double, double, double, double, double, double *): 1, default: 0), "mv_remap signature");
_Static_assert(_Generic(&mv_approach, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_approach signature");
_Static_assert(_Generic(&mv_normalize_angle, MvResult (*)(double, double *): 1, default: 0), "mv_normalize_angle signature");
_Static_assert(_Generic(&mv_lerp_angle, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_lerp_angle signature");
_Static_assert(_Generic(&mv_angle_difference, MvResult (*)(double, double, double *): 1, default: 0), "mv_angle_difference signature");
_Static_assert(_Generic(&mv_angle_towards, MvResult (*)(double, double, double, double *): 1, default: 0), "mv_angle_towards signature");
_Static_assert(_Generic(&mv_displacement, MvResult (*)(double, double, double *, double *): 1, default: 0), "mv_displacement signature");
_Static_assert(_Generic(&mv_distance, MvResult (*)(double, double, double, double, double *): 1, default: 0), "mv_distance signature");
_Static_assert(_Generic(&mv_angle_between, MvResult (*)(double, double, double, double, double *): 1, default: 0), "mv_angle_between signature");
_Static_assert(_Generic(&mv_direction, MvResult (*)(double, double, double, double, double *, double *): 1, default: 0), "mv_direction signature");
_Static_assert(_Generic(&mv_process_advance, MvResult (*)(MvContext *, MvProcessRef, double, const double *): 1, default: 0), "mv_process_advance signature");
_Static_assert(_Generic(&mv_process_move, MvResult (*)(MvContext *, MvProcessRef, double, double): 1, default: 0), "mv_process_move signature");
_Static_assert(_Generic(&mv_process_move_towards, MvResult (*)(MvContext *, MvProcessRef, double, double, double): 1, default: 0), "mv_process_move_towards signature");
_Static_assert(_Generic(&mv_process_turn, MvResult (*)(MvContext *, MvProcessRef, double): 1, default: 0), "mv_process_turn signature");
_Static_assert(_Generic(&mv_process_turn_towards, MvResult (*)(MvContext *, MvProcessRef, double, double, const double *): 1, default: 0), "mv_process_turn_towards signature");
_Static_assert(_Generic(&mv_process_z, MvResult (*)(MvContext *, MvProcessRef, double *): 1, default: 0), "mv_process_z signature");
_Static_assert(_Generic(&mv_process_set_z, MvResult (*)(MvContext *, MvProcessRef, double): 1, default: 0), "mv_process_set_z signature");
_Static_assert(_Generic(&mv_process_draw_order, MvResult (*)(MvContext *, MvProcessDrawInfo *, size_t, size_t *): 1, default: 0), "mv_process_draw_order signature");
int main(void) {
    if (mv_abi_version() != 4) { fputs("incompatible Malvado native ABI revision\n", stderr); return 1; }
    if (strcmp(mv_version_string(), EXPECTED_VERSION)) { fputs("incompatible Malvado native release\n", stderr); return 1; }
    /* Check the byte layout before calling library functions that pass colors
     * by value. A mismatched header can otherwise break the probe itself. */
    if (sizeof(MvColor) != 4 || _Alignof(MvColor) != 1 || offsetof(MvColor, r) != 0 ||
        offsetof(MvColor, g) != 1 || offsetof(MvColor, b) != 2 || offsetof(MvColor, a) != 3) {
        fputs("native ABI layout/value mismatch: MvColor\n", stderr);
        return 1;
    }
    MvColor color = {0}, other = {0};
    double hue, saturation, component;
    unsigned char alpha;
    char hex[10];
    if (mv_color_rgb(1, 2, 3, &color) != MV_OK ||
        mv_color_rgba(4, 5, 6, 7, &other) != MV_OK ||
        mv_color_hsv(30, 1, 1, 255, &color) != MV_OK ||
        mv_color_hsl(30, 1, 0.5, 255, &color) != MV_OK ||
        mv_color_to_hsv(color, &hue, &saturation, &component, &alpha) != MV_OK ||
        mv_color_to_hsl(color, &hue, &saturation, &component, &alpha) != MV_OK ||
        mv_color_from_hex("#010203", 7, &color) != MV_OK ||
        mv_color_to_hex(color, hex, sizeof(hex)) != MV_OK ||
        mv_color_lerp(color, other, 0.5, &color) != MV_OK ||
        mv_color_lighten(color, 0.5, &color) != MV_OK ||
        mv_color_darken(color, 0.5, &color) != MV_OK ||
        mv_color_with_alpha(color, 128, &color) != MV_OK) return 1;
    color = mv_color_grayscale(color);
    MvPalette *palette = NULL, *copy = NULL;
    size_t palette_size = 0, palette_index = 0;
    MvColor palette_colors[2];
    if (mv_palette_create(&color, 1, &palette) != MV_OK ||
        mv_palette_retain(palette) != MV_OK ||
        mv_palette_size(palette, &palette_size) != MV_OK || palette_size != 1 ||
        mv_palette_get(palette, 0, &other) != MV_OK ||
        mv_palette_set(palette, 0, other) != MV_OK ||
        mv_palette_copy(palette, palette_colors, 2) != MV_OK ||
        mv_palette_clone(palette, &copy) != MV_OK ||
        mv_palette_find(palette, other, &palette_index) != MV_OK || palette_index != 0 ||
        mv_palette_rotate(palette, 0, 0, INT64_MIN) != MV_OK ||
        mv_palette_release(copy) != MV_OK || mv_palette_release(palette) != MV_OK ||
        mv_palette_release(palette) != MV_OK) return 1;
    if (mv_asset_read(NULL, NULL, NULL, NULL) != MV_INVALID_ARGUMENT) return 1;
    mv_asset_bytes_free(NULL);
    double visual_alpha = 1;
    MvColor visual_tint = {255, 255, 255, 255};
    MvBlend visual_blend = MV_BLEND_ALPHA;
    MvProcessRef visual_ref = {0};
    MvProcessId visual_id = 17;
    MvProcessVisual visual = {1, {255, 255, 255, 255}, MV_BLEND_ALPHA};
    if (mv_process_alpha(NULL, visual_ref, &visual_alpha) != MV_INVALID_ARGUMENT ||
        mv_process_set_alpha(NULL, visual_ref, visual_alpha) != MV_INVALID_ARGUMENT ||
        mv_process_tint(NULL, visual_ref, &visual_tint) != MV_INVALID_ARGUMENT ||
        mv_process_set_tint(NULL, visual_ref, visual_tint) != MV_INVALID_ARGUMENT ||
        mv_process_blend(NULL, visual_ref, &visual_blend) != MV_INVALID_ARGUMENT ||
        mv_process_set_blend(NULL, visual_ref, visual_blend) != MV_INVALID_ARGUMENT ||
        mv_process_spawn_related_with_visual(NULL, 0, 0, 0, NULL, NULL, NULL, visual,
                                             &visual_id) != MV_INVALID_ARGUMENT || visual_id != 17)
        return 1;
    printf("%zu %zu ", sizeof(MvCadence), _Alignof(MvCadence));
    printf("%zu ", offsetof(MvCadence, phase));
    printf("%zu %zu ", sizeof(MvRuntimeId), _Alignof(MvRuntimeId));
    printf("%zu ", offsetof(MvRuntimeId, high));
    printf("%zu ", offsetof(MvRuntimeId, low));
    printf("%zu ", offsetof(MvRuntimeId, sequence));
    printf("%zu %zu ", sizeof(MvProcessRef), _Alignof(MvProcessRef));
    printf("%zu ", offsetof(MvProcessRef, runtime));
    printf("%zu ", offsetof(MvProcessRef, id));
    printf("%zu %zu ", sizeof(MvProcessInfo), _Alignof(MvProcessInfo));
    printf("%zu ", offsetof(MvProcessInfo, id));
    printf("%zu ", offsetof(MvProcessInfo, parent));
    printf("%zu ", offsetof(MvProcessInfo, type));
    printf("%zu ", offsetof(MvProcessInfo, priority));
    printf("%zu ", offsetof(MvProcessInfo, status));
    printf("%zu ", offsetof(MvProcessInfo, messages));
    printf("%zu ", offsetof(MvProcessInfo, creator_id));
    printf("%zu ", offsetof(MvProcessInfo, attached));
    printf("%zu %zu ", sizeof(MvProcessHandleInfo), _Alignof(MvProcessHandleInfo));
    printf("%zu ", offsetof(MvProcessHandleInfo, reference));
    printf("%zu ", offsetof(MvProcessHandleInfo, alive));
    printf("%zu ", offsetof(MvProcessHandleInfo, process));
    printf("%zu ", offsetof(MvProcessHandleInfo, reason));
    printf("%zu %zu ", sizeof(MvDiagnosticSnapshot), _Alignof(MvDiagnosticSnapshot));
    printf("%zu %zu %zu ", offsetof(MvDiagnosticSnapshot, size),
           offsetof(MvDiagnosticSnapshot, runtime), offsetof(MvDiagnosticSnapshot, planned_ticks));
    printf("%zu %zu %zu %zu %zu %zu ", offsetof(MvDiagnosticSnapshot, dropped_seconds),
           offsetof(MvDiagnosticSnapshot, queued_messages), offsetof(MvDiagnosticSnapshot, retained_commands),
           offsetof(MvDiagnosticSnapshot, callback_active), offsetof(MvDiagnosticSnapshot, timestamp_available),
           offsetof(MvDiagnosticSnapshot, availability));
    printf("%zu %zu ", sizeof(MvPlatformDiagnosticSnapshot), _Alignof(MvPlatformDiagnosticSnapshot));
    printf("%zu %zu %zu %zu %zu %zu %zu %zu ",
           offsetof(MvPlatformDiagnosticSnapshot, availability),
           offsetof(MvPlatformDiagnosticSnapshot, window_end_calls),
           offsetof(MvPlatformDiagnosticSnapshot, textures), offsetof(MvPlatformDiagnosticSnapshot, fonts),
           offsetof(MvPlatformDiagnosticSnapshot, decoded_sound_samples),
           offsetof(MvPlatformDiagnosticSnapshot, music_streams),
           offsetof(MvPlatformDiagnosticSnapshot, sound_instances),
           offsetof(MvPlatformDiagnosticSnapshot, reserved));
    printf("%u %u %u %u %u %u ", (unsigned)MV_DIAG_TRACE, (unsigned)MV_DIAG_DEBUG,
           (unsigned)MV_DIAG_INFO, (unsigned)MV_DIAG_WARN, (unsigned)MV_DIAG_ERROR,
           (unsigned)MV_DIAG_OFF);
    printf("%u %u %u %u %u %u ", (unsigned)MV_DIAG_ORIGIN_HOST,
           (unsigned)MV_DIAG_ORIGIN_GAME_LUA, (unsigned)MV_DIAG_ORIGIN_GAME_RUST,
           (unsigned)MV_DIAG_ORIGIN_BINDING, (unsigned)MV_DIAG_ORIGIN_ENGINE,
           (unsigned)MV_DIAG_ORIGIN_BACKEND);
    printf("%u %u %u %u ", (unsigned)MV_DIAGNOSTIC_CORE_AVAILABLE,
           (unsigned)MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE,
           (unsigned)MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE,
           (unsigned)MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE);
    _Static_assert(sizeof(MvResult) == sizeof(int), "enum size");
    printf("%u ", (unsigned)MV_OK);
    printf("%u ", (unsigned)MV_INVALID_ARGUMENT);
    printf("%u ", (unsigned)MV_OVERFLOW);
    printf("%u ", (unsigned)MV_NOT_FOUND);
    printf("%u ", (unsigned)MV_OUT_OF_MEMORY);
    printf("%u ", (unsigned)MV_BUSY);
    printf("%u ", (unsigned)MV_PROCESS_ERROR);
    printf("%u ", (unsigned)MV_QUEUE_FULL);
    printf("%u ", (unsigned)MV_QUEUE_EMPTY);
    printf("%u ", (unsigned)MV_BUFFER_TOO_SMALL);
    printf("%u ", (unsigned)MV_IO_ERROR);
    _Static_assert(sizeof(MvSignal) == sizeof(int), "enum size");
    printf("%u ", (unsigned)MV_SIGNAL_SLEEP);
    printf("%u ", (unsigned)MV_SIGNAL_FREEZE);
    printf("%u ", (unsigned)MV_SIGNAL_WAKEUP);
    printf("%u ", (unsigned)MV_SIGNAL_KILL);
    _Static_assert(sizeof(MvStepResult) == sizeof(int), "enum size");
    printf("%u ", (unsigned)MV_STEP_YIELD);
    printf("%u ", (unsigned)MV_STEP_DONE);
    printf("%u ", (unsigned)MV_STEP_ERROR);
    _Static_assert(sizeof(MvProcessStatus) == sizeof(int), "enum size");
    printf("%u ", (unsigned)MV_PROCESS_RUNNING);
    printf("%u ", (unsigned)MV_PROCESS_SLEEPING);
    printf("%u ", (unsigned)MV_PROCESS_FROZEN);
    _Static_assert(sizeof(MvEndReason) == sizeof(int), "enum size");
    printf("%u ", (unsigned)MV_END_KILLED);
    printf("%u ", (unsigned)MV_END_RETURNED);
    printf("%u ", (unsigned)MV_END_ERROR);
    printf("%zu %zu %zu %zu %zu ", sizeof(MvLineageInfo), _Alignof(MvLineageInfo),
           offsetof(MvLineageInfo, id), offsetof(MvLineageInfo, creator_id), offsetof(MvLineageInfo, alive));
    printf("%zu %zu ", sizeof(MvRect), _Alignof(MvRect));
    printf("%zu ", offsetof(MvRect, x));
    printf("%zu ", offsetof(MvRect, y));
    printf("%zu ", offsetof(MvRect, width));
    printf("%zu ", offsetof(MvRect, height));
    printf("%zu %zu ", sizeof(MvCollisionShape), _Alignof(MvCollisionShape));
    printf("%zu ", offsetof(MvCollisionShape, kind));
    printf("%zu ", offsetof(MvCollisionShape, width));
    printf("%zu ", offsetof(MvCollisionShape, height));
    printf("%zu ", offsetof(MvCollisionShape, radius));
    printf("%zu ", offsetof(MvCollisionShape, offset_x));
    printf("%zu ", offsetof(MvCollisionShape, offset_y));
    printf("%zu %zu ", sizeof(MvCollisionTransform), _Alignof(MvCollisionTransform));
    printf("%zu ", offsetof(MvCollisionTransform, x));
    printf("%zu ", offsetof(MvCollisionTransform, y));
    printf("%zu ", offsetof(MvCollisionTransform, angle));
    printf("%zu ", offsetof(MvCollisionTransform, scale));
    printf("%zu %zu ", sizeof(MvCollisionSweep), _Alignof(MvCollisionSweep));
    printf("%zu ", offsetof(MvCollisionSweep, hit));
    printf("%zu ", offsetof(MvCollisionSweep, id));
    printf("%zu ", offsetof(MvCollisionSweep, fraction));
    printf("%zu ", offsetof(MvCollisionSweep, normal_x));
    printf("%zu ", offsetof(MvCollisionSweep, normal_y));
    printf("%zu %zu %zu %zu ", sizeof(MvCollisionPoint), _Alignof(MvCollisionPoint),
           offsetof(MvCollisionPoint, x), offsetof(MvCollisionPoint, y));
    printf("%zu %zu ", sizeof(MvCollisionRayHit), _Alignof(MvCollisionRayHit));
    printf("%zu %zu %zu %zu %zu %zu %zu %zu ", offsetof(MvCollisionRayHit, hit),
           offsetof(MvCollisionRayHit, id), offsetof(MvCollisionRayHit, fraction),
           offsetof(MvCollisionRayHit, distance), offsetof(MvCollisionRayHit, point_x),
           offsetof(MvCollisionRayHit, point_y), offsetof(MvCollisionRayHit, normal_x),
           offsetof(MvCollisionRayHit, normal_y));
    printf("%zu %zu %zu %zu ", sizeof(MvCollisionFilter), _Alignof(MvCollisionFilter),
           offsetof(MvCollisionFilter, type), offsetof(MvCollisionFilter, exclude));
    printf("%zu %zu %zu %zu ", sizeof(MvCollisionWorldRect), _Alignof(MvCollisionWorldRect),
           offsetof(MvCollisionWorldRect, id), offsetof(MvCollisionWorldRect, rect));
    _Static_assert(sizeof(MvCollisionKind) == sizeof(int), "collision enum size");
    printf("%u %u ", (unsigned)MV_COLLISION_CIRCLE, (unsigned)MV_COLLISION_RECT);
    printf("%zu %zu ", sizeof(MvCameraViewport), _Alignof(MvCameraViewport));
    printf("%zu ", offsetof(MvCameraViewport, x));
    printf("%zu ", offsetof(MvCameraViewport, y));
    printf("%zu ", offsetof(MvCameraViewport, width));
    printf("%zu ", offsetof(MvCameraViewport, height));
    printf("%zu %zu ", sizeof(MvCamera), _Alignof(MvCamera));
    printf("%zu ", offsetof(MvCamera, x));
    printf("%zu ", offsetof(MvCamera, y));
    printf("%zu ", offsetof(MvCamera, viewport));
    printf("%zu ", offsetof(MvCamera, zoom));
    printf("%zu %zu ", sizeof(MvAnimationFrame), _Alignof(MvAnimationFrame));
    printf("%zu ", offsetof(MvAnimationFrame, graph_id));
    printf("%zu ", offsetof(MvAnimationFrame, duration_us));
    printf("%zu %zu ", sizeof(MvAnimationSample), _Alignof(MvAnimationSample));
    printf("%zu ", offsetof(MvAnimationSample, index));
    printf("%zu ", offsetof(MvAnimationSample, graph_id));
    printf("%zu %zu ", sizeof(MvAnimationState), _Alignof(MvAnimationState));
    printf("%zu ", offsetof(MvAnimationState, elapsed_us));
    printf("%zu ", offsetof(MvAnimationState, remainder));
    printf("%zu ", offsetof(MvAnimationState, tick_rate));
    printf("%zu %zu ", sizeof(MvProcessDrawInfo), _Alignof(MvProcessDrawInfo));
    printf("%zu ", offsetof(MvProcessDrawInfo, id));
    printf("%zu ", offsetof(MvProcessDrawInfo, z));
    printf("%zu %zu ", sizeof(MvColor), _Alignof(MvColor));
    printf("%zu %zu %zu %zu ", offsetof(MvColor, r), offsetof(MvColor, g), offsetof(MvColor, b), offsetof(MvColor, a));
    printf("%zu %zu %zu %zu %zu ", sizeof(MvProcessVisual), _Alignof(MvProcessVisual),
           offsetof(MvProcessVisual, alpha), offsetof(MvProcessVisual, tint),
           offsetof(MvProcessVisual, blend));
    printf("%zu %zu ", sizeof(MvGraphic), _Alignof(MvGraphic));
    printf("%zu %zu ", offsetof(MvGraphic, shape), offsetof(MvGraphic, color));
    printf("%zu %zu %zu %zu ", sizeof(MvCameraRef), _Alignof(MvCameraRef), offsetof(MvCameraRef, runtime), offsetof(MvCameraRef, id));
    printf("%zu %zu %zu %zu %zu ", sizeof(MvStorageConfig), _Alignof(MvStorageConfig),
           offsetof(MvStorageConfig, app_id), offsetof(MvStorageConfig, directory),
           offsetof(MvStorageConfig, android_internal_base));
    printf("%zu %zu %zu %zu ", sizeof(MvStorageEntry), _Alignof(MvStorageEntry),
           offsetof(MvStorageEntry, name), offsetof(MvStorageEntry, kind));
    _Static_assert(sizeof(MvStorageStatus) == sizeof(int), "storage status enum size");
    _Static_assert(sizeof(MvStorageKind) == sizeof(int), "storage kind enum size");
    printf("%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u ",
           (unsigned)MV_STORAGE_OK, (unsigned)MV_STORAGE_INVALID_ARGUMENT,
           (unsigned)MV_STORAGE_MISSING, (unsigned)MV_STORAGE_INVALID_IDENTITY,
           (unsigned)MV_STORAGE_UNCONFIGURED, (unsigned)MV_STORAGE_INVALID_PATH,
           (unsigned)MV_STORAGE_WRONG_KIND, (unsigned)MV_STORAGE_UNSUPPORTED,
           (unsigned)MV_STORAGE_LIMIT, (unsigned)MV_STORAGE_OUT_OF_MEMORY,
           (unsigned)MV_STORAGE_PERMISSION, (unsigned)MV_STORAGE_IO,
           (unsigned)MV_STORAGE_POST_COMMIT, (unsigned)MV_STORAGE_KIND_FILE,
           (unsigned)MV_STORAGE_KIND_DIRECTORY);
    return 0;
}

_Static_assert(_Generic(&mv_graphic_sprite, int (*)(int, int, double, double, MvCollisionShape *): 1, default: 0), "mv_graphic_sprite signature");

_Static_assert(_Generic(&mv_animation_retain, int (*)(MvAnimation *): 1, default: 0), "mv_animation_retain signature");
_Static_assert(_Generic(&mv_process_animation_clock_set, MvResult (*)(MvContext *, MvProcessRef, MvAnimation *, unsigned): 1, default: 0), "mv_process_animation_clock_set signature");
_Static_assert(_Generic(&mv_process_animation_clock_get, MvResult (*)(MvContext *, MvProcessRef, MvAnimationState *, MvAnimationSample *, int *): 1, default: 0), "mv_process_animation_clock_get signature");
_Static_assert(_Generic(&mv_process_animation_clock_clear, MvResult (*)(MvContext *, MvProcessRef): 1, default: 0), "mv_process_animation_clock_clear signature");

_Static_assert(_Generic(&mv_animation_count, size_t (*)(const MvAnimation *): 1, default: 0), "mv_animation_count signature");

_Static_assert(_Generic(&mv_text_aligned_x, int (*)(int, int, int, int *): 1, default: 0), "mv_text_aligned_x signature");

_Static_assert(_Generic(&mv_text_create, MvResult (*)(const char *, int, int, int, MvText **): 1, default: 0), "mv_text_create signature");
_Static_assert(_Generic(&mv_text_update, MvResult (*)(MvText *, const char *, int, int, int): 1, default: 0), "mv_text_update signature");
_Static_assert(_Generic(&mv_text_read, MvResult (*)(const MvText *, const char **, int *, int *, int *): 1, default: 0), "mv_text_read signature");
_Static_assert(_Generic(&mv_text_destroy, void (*)(MvText *): 1, default: 0), "mv_text_destroy signature");

_Static_assert(_Generic(&mv_text_entry_create, MvResult (*)(MvContext *, const MvProcessRef *, const char *, int, int, int, uint64_t *): 1, default: 0), "mv_text_entry_create signature");
_Static_assert(_Generic(&mv_text_entry_update, MvResult (*)(MvContext *, uint64_t, const char *, int, int, int): 1, default: 0), "mv_text_entry_update signature");
_Static_assert(_Generic(&mv_text_entry_read, MvResult (*)(MvContext *, uint64_t, const char **, int *, int *, int *): 1, default: 0), "mv_text_entry_read signature");
_Static_assert(_Generic(&mv_text_entry_remove, MvResult (*)(MvContext *, uint64_t): 1, default: 0), "mv_text_entry_remove signature");
_Static_assert(_Generic(&mv_text_entries, MvResult (*)(MvContext *, uint64_t *, size_t, size_t *): 1, default: 0), "mv_text_entries signature");

_Static_assert(_Generic(&mv_storage_create, MvStorageStatus (*)(const MvStorageConfig *, MvStorage **): 1, default: 0), "mv_storage_create signature");
_Static_assert(_Generic(&mv_storage_read, MvStorageStatus (*)(MvStorage *, const char *, uint8_t **, size_t *): 1, default: 0), "mv_storage_read signature");
_Static_assert(_Generic(&mv_storage_write, MvStorageStatus (*)(MvStorage *, const char *, const void *, size_t): 1, default: 0), "mv_storage_write signature");
_Static_assert(_Generic(&mv_storage_list, MvStorageStatus (*)(MvStorage *, const char *, MvStorageEntry **, size_t *): 1, default: 0), "mv_storage_list signature");
_Static_assert(_Generic(&mv_context_create_with_storage, MvContext * (*)(double, unsigned, const char *, const MvGameInfo *, const MvStorageConfig *, MvStorageStatus *): 1, default: 0), "mv_context_create_with_storage signature");

_Static_assert(_Generic(&mv_color_rgb, MvResult (*)(uint32_t, uint32_t, uint32_t, MvColor *): 1, default: 0), "mv_color_rgb signature");
_Static_assert(_Generic(&mv_color_rgba, MvResult (*)(uint32_t, uint32_t, uint32_t, uint32_t, MvColor *): 1, default: 0), "mv_color_rgba signature");
_Static_assert(_Generic(&mv_color_hsv, MvResult (*)(double, double, double, uint32_t, MvColor *): 1, default: 0), "mv_color_hsv signature");
_Static_assert(_Generic(&mv_color_hsl, MvResult (*)(double, double, double, uint32_t, MvColor *): 1, default: 0), "mv_color_hsl signature");
_Static_assert(_Generic(&mv_color_to_hsv, MvResult (*)(MvColor, double *, double *, double *, unsigned char *): 1, default: 0), "mv_color_to_hsv signature");
_Static_assert(_Generic(&mv_color_to_hsl, MvResult (*)(MvColor, double *, double *, double *, unsigned char *): 1, default: 0), "mv_color_to_hsl signature");
_Static_assert(_Generic(&mv_color_from_hex, MvResult (*)(const char *, size_t, MvColor *): 1, default: 0), "mv_color_from_hex signature");
_Static_assert(_Generic(&mv_color_to_hex, MvResult (*)(MvColor, char *, size_t): 1, default: 0), "mv_color_to_hex signature");
_Static_assert(_Generic(&mv_color_lerp, MvResult (*)(MvColor, MvColor, double, MvColor *): 1, default: 0), "mv_color_lerp signature");
_Static_assert(_Generic(&mv_color_lighten, MvResult (*)(MvColor, double, MvColor *): 1, default: 0), "mv_color_lighten signature");
_Static_assert(_Generic(&mv_color_darken, MvResult (*)(MvColor, double, MvColor *): 1, default: 0), "mv_color_darken signature");
_Static_assert(_Generic(&mv_color_grayscale, MvColor (*)(MvColor): 1, default: 0), "mv_color_grayscale signature");
_Static_assert(_Generic(&mv_color_with_alpha, MvResult (*)(MvColor, uint32_t, MvColor *): 1, default: 0), "mv_color_with_alpha signature");
_Static_assert(_Generic(&mv_palette_create, MvResult (*)(const MvColor *, size_t, MvPalette **): 1, default: 0), "mv_palette_create signature");
_Static_assert(_Generic(&mv_palette_retain, MvResult (*)(MvPalette *): 1, default: 0), "mv_palette_retain signature");
_Static_assert(_Generic(&mv_palette_release, MvResult (*)(MvPalette *): 1, default: 0), "mv_palette_release signature");
_Static_assert(_Generic(&mv_palette_size, MvResult (*)(const MvPalette *, size_t *): 1, default: 0), "mv_palette_size signature");
_Static_assert(_Generic(&mv_palette_get, MvResult (*)(const MvPalette *, size_t, MvColor *): 1, default: 0), "mv_palette_get signature");
_Static_assert(_Generic(&mv_palette_set, MvResult (*)(MvPalette *, size_t, MvColor): 1, default: 0), "mv_palette_set signature");
_Static_assert(_Generic(&mv_palette_copy, MvResult (*)(const MvPalette *, MvColor *, size_t): 1, default: 0), "mv_palette_copy signature");
_Static_assert(_Generic(&mv_palette_clone, MvResult (*)(const MvPalette *, MvPalette **): 1, default: 0), "mv_palette_clone signature");
_Static_assert(_Generic(&mv_palette_find, MvResult (*)(const MvPalette *, MvColor, size_t *): 1, default: 0), "mv_palette_find signature");
_Static_assert(_Generic(&mv_palette_rotate, MvResult (*)(MvPalette *, size_t, size_t, int64_t): 1, default: 0), "mv_palette_rotate signature");
