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
#ifndef MALVADO_PROCESS_GRAPHICS_H
#define MALVADO_PROCESS_GRAPHICS_H
#include "process_manager.h"
#include "collision_internal.h"

typedef struct MvProcessGraphics MvProcessGraphics;

MvProcessGraphics **malvado_process_graphics_slot(MvContext *ctx);
void malvado_graphics_retire(MvProcessGraphics *service, MvProcessId id);
void malvado_graphics_destroy(MvProcessGraphics *service);
MvResult malvado_graphics_advance(MvProcessGraphics *service, MvContext *ctx, uint64_t tick);
/* Two-phase visual update used only by the private graphical development watcher. */
typedef const char *(*MalvadoGraphicsVisualVisitor)(void *visual,
    MvCollisionShape *shape, void *user);
const char *malvado_graphics_visual_visit(MvContext *ctx,
    MalvadoGraphicsVisualVisitor visitor, void *user);
/* Resolve the same effective collider as the queries, from a current live copy. */
int malvado_process_collider_geometry(MvContext *ctx, MvLiveProcess live,
                                      MvCollisionGeometry *out);
#endif
