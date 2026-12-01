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
#ifndef MALVADO_TEXT_SERVICE_H
#define MALVADO_TEXT_SERVICE_H
#include "malvado/malvado.h"
#include "malvado/text.h"
#include "process.h"

typedef struct MvTextService MvTextService;

MvTextService **malvado_process_text_service_slot(MvContext *ctx);
void malvado_text_service_retire(MvTextService *service, MvProcessId owner);
void malvado_text_service_destroy(MvTextService *service);
#endif
