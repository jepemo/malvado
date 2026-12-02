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
#ifndef MALVADO_DRAW_SERVICE_H
#define MALVADO_DRAW_SERVICE_H

#include "process.h"

typedef struct MvDrawService MvDrawService;
typedef struct DrawNode DrawNode;

MvDrawService **malvado_process_draw_service_slot(MvContext *ctx);
void malvado_draw_service_destroy(MvDrawService *service);
DrawNode *malvado_draw_service_detach(MvDrawService *service, MvProcessId id);
void malvado_draw_service_release(DrawNode *commands);
uint64_t malvado_draw_service_command_count(const MvDrawService *service);

#endif
