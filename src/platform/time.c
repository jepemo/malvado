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

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#else
#include <windows.h>
#endif
#include "malvado/platform.h"
#include "../core/context_internal.h"
#include <limits.h>
#include <math.h>

int
mv_monotonic_time(double *seconds)
{
    return malvado_monotonic_seconds(seconds);
}

double
mv_platform_time(void)
{
    double seconds;
    return mv_monotonic_time(&seconds) ? seconds : 0;
}

void
mv_platform_wait(double seconds)
{
    if (!isfinite(seconds) || seconds <= 0)
        return;
#ifdef _WIN32
    /* UINT32_MAX is the infinite wait sentinel for Sleep. */
    if (seconds >= (double)UINT32_MAX / 1000.0)
        return;
    Sleep((DWORD)(seconds * 1000));
#else
    /* Keep the conversion representable even with a 32-bit time_t. */
    if (seconds >= (double)INT_MAX)
        return;
    struct timespec duration = {(time_t)seconds, (long)((seconds - (time_t)seconds) * 1e9)};
    nanosleep(&duration, NULL);
#endif
}
