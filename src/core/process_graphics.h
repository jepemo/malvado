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

typedef struct MvProcessGraphics MvProcessGraphics;

MvProcessGraphics **malvado_process_graphics_slot(MvContext *ctx);
void malvado_graphics_retire(MvProcessGraphics *service, MvProcessId id);
void malvado_graphics_destroy(MvProcessGraphics *service);
MvResult malvado_graphics_advance(MvProcessGraphics *service, MvContext *ctx, uint64_t tick);
#endif
