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
#ifndef MALVADO_COMPOSITION_H
#define MALVADO_COMPOSITION_H

#include "context_internal.h"
#include "process_graphics.h"

enum { MV_MODULE_GRAPHICS = 1u, MV_MODULE_PRESENTATION = 2u };

typedef struct {
    unsigned id, requires;
    /* A failed start must release its own partial acquisitions. */
    MvResult (*start)(MvContextComposition *);
    void (*stop)(MvContextComposition *);
} MvModule;

typedef struct {
    void *(*detach)(MvContextComposition *, MvContext *, MvProcessId);
    void (*release)(void *);
    void (*retire_late)(MvContextComposition *, MvProcessId);
    uint64_t (*retained_commands)(MvContextComposition *);
} MvPresentationHooks;

struct MvContextComposition {
    const MvModule *const *plan;
    size_t started;
    unsigned active;
    MvProcessGraphics *graphics;
    void *presentation;
    const MvPresentationHooks *presentation_hooks;
};

extern const MvModule malvado_graphics_module;

/* Plans and hooks have static lifetime. Validate before starting any module. */
MvResult malvado_composition_start(MvContextComposition *state, const MvModule *const *plan, size_t count);
void malvado_composition_stop(MvContextComposition *state);
MvContext *malvado_composed_context_create(double rate, unsigned max_steps, const char *directory,
                                         const MvModule *const *plan, size_t count);
MvContext *malvado_composed_context_create_with_game_info(double rate,
    unsigned max_steps, const char *directory, const MvGameInfo *game_info,
    const MvModule *const *plan, size_t count);

#endif
