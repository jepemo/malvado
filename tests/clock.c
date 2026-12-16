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

#include "clock.h"
#include <assert.h>
#include <float.h>
#include <math.h>

static void check_duration_ticks(void)
{
    /* Expected results use exact rational products of the input doubles.
     * For the powers of two, use ceil(2^(104 - shift) / 1000). */
    const double limit_rate = 65537000.0;
    const double limit_ms = 281470681808895.0;
    const struct { double rate, ms; MvResult result; uint64_t ticks; } cases[] = {
        {60, 0, MV_OK, 0},
        {60, -0.0, MV_OK, 0},
        {60, -1, MV_INVALID_ARGUMENT, 0},
        {60, NAN, MV_INVALID_ARGUMENT, 0},
        {60, INFINITY, MV_INVALID_ARGUMENT, 0},
        {60, -INFINITY, MV_INVALID_ARGUMENT, 0},
        {0, 1, MV_INVALID_ARGUMENT, 0},
        {-1, 1, MV_INVALID_ARGUMENT, 0},
        {NAN, 1, MV_INVALID_ARGUMENT, 0},
        {INFINITY, 1, MV_INVALID_ARGUMENT, 0},
        {60, nextafter(50, 0), MV_OK, 3},
        {60, 50, MV_OK, 3},
        {60, nextafter(50, INFINITY), MV_OK, 4},
        {2.5, nextafter(400, 0), MV_OK, 1},
        {2.5, 400, MV_OK, 1},
        {2.5, nextafter(400, INFINITY), MV_OK, 2},
        {60, DBL_MIN, MV_OK, 1},
        {60, nextafter(0, 1), MV_OK, 1},
        {1, 0x1p73, MV_OK, UINT64_C(9444732965739290428)},
        {1, 0x1p72, MV_OK, UINT64_C(4722366482869645214)},
        {1, 0x1p71, MV_OK, UINT64_C(2361183241434822607)},
        {1, 0x1p41, MV_OK, UINT64_C(2199023256)},
        {1, 0x1p40, MV_OK, UINT64_C(1099511628)},
        {1, 0x1p39, MV_OK, UINT64_C(549755814)},
        {1, 0x1p9, MV_OK, 1}, {1, 0x1p8, MV_OK, 1}, {1, 0x1p7, MV_OK, 1},
        {1, 0x1p-23, MV_OK, 1}, {1, 0x1p-24, MV_OK, 1}, {1, 0x1p-25, MV_OK, 1},
        {0x1p53, 0x1p53, MV_OVERFLOW, 0},
        {0x1p64, 0x1p64, MV_OVERFLOW, 0},
        {0x1p80, 0x1p80, MV_OVERFLOW, 0},
        {DBL_MAX, DBL_MAX, MV_OVERFLOW, 0},
        {limit_rate, limit_ms, MV_OK, UINT64_MAX},
        {limit_rate, nextafter(limit_ms, INFINITY), MV_OVERFLOW, 0},
    };
    assert(malvado_clock_duration_ticks(60, 0, NULL) == MV_INVALID_ARGUMENT);
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        uint64_t out = 42;
        assert(malvado_clock_duration_ticks(cases[i].rate, cases[i].ms, &out) == cases[i].result);
        assert(out == (cases[i].result == MV_OK ? cases[i].ticks : 42));
    }
}

int main(void) {
    check_duration_ticks();
    MalvadoClock c = {.tick_seconds = 7, .remainder = 2, .max_steps = 3, .dropped_seconds = 4};
    assert(!malvado_clock_init(&c, 0, 5));
    assert(!malvado_clock_init(&c, DBL_MIN / 16, 5));
    assert(c.tick_seconds == 7 && c.remainder == 2 && c.max_steps == 3 && c.dropped_seconds == 4);
    assert(malvado_clock_init(&c, 10, 5));
    assert(malvado_clock_advance(&c, 0.04) == 0);
    assert(malvado_clock_advance(&c, 0.06) == 1);
    assert(malvado_clock_advance(&c, 0.25) == 2);
    assert(malvado_clock_advance(&c, 0.05) == 1);
    assert(malvado_clock_advance(&c, 1.03) == 5);
    assert(fabs(c.dropped_seconds - 0.5) < 0.00001);
    assert(malvado_clock_advance(&c, -1) == 0);
    assert(malvado_clock_advance(&c, NAN) == 0);
    return 0;
}
