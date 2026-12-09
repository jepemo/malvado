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
#ifndef MALVADO_PROCESS_H
#define MALVADO_PROCESS_H

#include "malvado/malvado.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Create a context with the scheduler and process services only. This profile
 * does not enable graphics, animation, collision, text, camera, or drawing. */
MvContext *mv_process_context_create(double ticks_per_second, unsigned max_steps);
MvContext *mv_process_context_create_with_game_dir(double ticks_per_second,
                                                    unsigned max_steps,
                                                    const char *directory);
/** Scheduler-only context with copied optional project identity. */
MvContext *mv_process_context_create_with_game_info(double ticks_per_second,
    unsigned max_steps, const MvGameInfo *game_info);
/** Scheduler-only context with an explicit directory and copied identity. */
MvContext *mv_process_context_create_with_game_dir_and_info(double ticks_per_second,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info);

#ifdef __cplusplus
}
#endif
#endif
