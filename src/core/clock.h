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

#ifndef MALVADO_CLOCK_H
#define MALVADO_CLOCK_H

#include <stdint.h>
#include "malvado/malvado.h"

typedef struct {
    double rate;          /* Configured ticks per second. */
    double tick_seconds;
    double remainder;
    unsigned max_steps;
    double dropped_seconds;
} MalvadoClock;

int malvado_clock_init(MalvadoClock *clock, double ticks_per_second, unsigned max_steps);
unsigned malvado_clock_advance(MalvadoClock *clock, double elapsed_seconds);

/* Convert a duration in milliseconds to whole ticks: the exact ceiling of
 * duration * rate / 1000 computed from the binary64 values, without
 * intermediate rounding and without long double, so every platform agrees.
 * A zero duration converts to zero ticks.
 * @param rate Finite, positive tick rate in hertz.
 * @param milliseconds Finite, nonnegative duration.
 * @param ticks Receives the tick count; must not be NULL.
 * @return MV_OK, MV_INVALID_ARGUMENT for invalid inputs, or MV_OVERFLOW
 * when the tick count does not fit in uint64_t. On failure the output is
 * unchanged. */
MvResult malvado_clock_duration_ticks(double rate, double milliseconds, uint64_t *ticks);

#endif