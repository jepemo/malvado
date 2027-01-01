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

#ifndef MALVADO_RENDER_INTERNAL_H
#define MALVADO_RENDER_INTERNAL_H
#include "malvado/malvado.h"
#include "malvado/platform.h"
/* Private development-watch image replacement. The native image identity and
 * all compatible references stay live. A rejected candidate changes nothing. */
int malvado_image_reload(MvContext *ctx, const char *path, const char **diagnostic);
void malvado_image_reload_tracking(int enabled);
int malvado_image_reload_tracking_enabled(void);
const char *malvado_image_consumers_reload(MvContext *ctx, MvImage *image,
    int old_width, int old_height, int width, int height, int apply);
/* Live atlas descriptors are deliberately outside the initial reload scope. */
void malvado_image_reload_complex(MvImage *image, int acquire);
/* Record file provenance for an independently decoded image during watch. */
int malvado_image_reload_source(MvImage *image, const char *path);
/* Lua preserves whole-image and symbolic-center intent across a reload. */
MvResult malvado_process_image_set_reloadable(MvContext *ctx, MvProcessRef process,
    MvImageGraphic graphic, int dynamic_center);
int malvado_process_image_reload_dynamic(MvContext *ctx, MvProcessRef process, int *dynamic_center);
MvResult malvado_process_draw_image_reloadable(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform,
    int whole, int dynamic_center);
/* Binding-only preparation before native graph/command collection. Return 0
 * to suppress only the graph, nonzero to include it. Commands remain visible.
 * IDs/order are snapshotted; native values are read after preparation. The host
 * may synchronize descriptors/resources, but must not tick, draw, enter scopes,
 * destroy the context or close services. Queued drawing is flushed before each
 * callback so binding allocation/GC can safely release prior image references.
 * No callback/data is retained. NULL prepares every graph unchanged. */
typedef int (*MvRenderPrepare)(MvProcessRef process, void *user);
int malvado_window_draw_process_graphics(MvContext *ctx, MvRenderPrepare prepare, void *user);
/* Composite a configured virtual frame once, after all drawing passes and
 * before mv_window_end. Safe to call again; the normal window end calls it. */
void malvado_window_present(void);
/* Visual-test builds can force a shader link failure and inspect its fallback. */
void malvado_test_multiply_shader_failure(int enabled);
unsigned malvado_test_multiply_shader_attempts(void);
unsigned malvado_test_multiply_shader_unloads(void);
int malvado_test_multiply_shader_fallback(void);
#endif
