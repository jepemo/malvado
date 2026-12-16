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
#include <float.h>
#include <math.h>

_Static_assert(FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "Exact deadlines require binary64 double");

int malvado_clock_init(MalvadoClock *clock, double rate, unsigned max_steps) {
    if (!clock || !isfinite(rate) || rate <= 0 || max_steps == 0) return 0;
    double tick_seconds = 1.0 / rate;
    if (!isfinite(tick_seconds) || tick_seconds <= 0) return 0;
    clock->rate = rate;
    clock->tick_seconds = tick_seconds;
    clock->remainder = 0;
    clock->max_steps = max_steps;
    clock->dropped_seconds = 0;
    return 1;
}

unsigned malvado_clock_advance(MalvadoClock *clock, double elapsed) {
    if (!clock || !isfinite(elapsed) || elapsed <= 0) return 0;
    clock->remainder += elapsed;
    unsigned steps = 0;
    while (clock->remainder + clock->tick_seconds * 1e-9 >= clock->tick_seconds && steps < clock->max_steps) {
        double next = clock->remainder - clock->tick_seconds;
        if (next == clock->remainder) {
            /* Further subtractions cannot change this floating-point value. */
            steps = clock->max_steps;
            break;
        }
        clock->remainder = next;
        if (clock->remainder < 0) clock->remainder = 0;
        steps++;
    }
    if (clock->remainder >= clock->tick_seconds) {
        double remainder = fmod(clock->remainder, clock->tick_seconds);
        clock->dropped_seconds += clock->remainder - remainder;
        clock->remainder = remainder;
    }
    return steps;
}

/* Little-endian 128-bit unsigned integer used to hold the exact product of
 * two 53-bit binary64 mantissas, which needs at most 106 bits. Every helper
 * below works on plain uint32_t limbs, so no platform-specific wider type or
 * long double is required. */
typedef struct { uint32_t limb[4]; } MalvadoTick128;

#define TICK_LIMB_MASK UINT32_C(0xffffffff)

static MalvadoTick128
tick128_mul(uint64_t a, uint64_t b)
{
    uint32_t a0 = (uint32_t)a, a1 = (uint32_t)(a >> 32);
    uint32_t b0 = (uint32_t)b, b1 = (uint32_t)(b >> 32);
    uint64_t p0 = (uint64_t)a0 * b0;
    uint64_t p1 = (uint64_t)a0 * b1;
    uint64_t p2 = (uint64_t)a1 * b0;
    uint64_t p3 = (uint64_t)a1 * b1;
    /* Add the partial products with carries across the 32-bit limbs. Each
     * intermediate sum below stays below 2^34, so uint64_t cannot overflow. */
    uint64_t middle = (p0 >> 32) + (p1 & TICK_LIMB_MASK) + (p2 & TICK_LIMB_MASK);
    uint64_t high = (middle >> 32) + (p1 >> 32) + (p2 >> 32) + (p3 & TICK_LIMB_MASK);
    MalvadoTick128 out;
    out.limb[0] = (uint32_t)p0;
    out.limb[1] = (uint32_t)middle;
    out.limb[2] = (uint32_t)high;
    /* The high half of p3 completes the top limb; it can only carry out of
     * 128 bits when the product itself does. */
    out.limb[3] = (uint32_t)(high >> 32) + (uint32_t)(p3 >> 32);
    return out;
}

/* Compare two values: -1 when a < b, 0 when equal, 1 when a > b. */
static int
tick128_compare(const MalvadoTick128 *a, const MalvadoTick128 *b)
{
    for (int i = 3; i >= 0; --i) {
        if (a->limb[i] != b->limb[i])
            return a->limb[i] < b->limb[i] ? -1 : 1;
    }
    return 0;
}

static MalvadoTick128
tick128_add(const MalvadoTick128 *a, const MalvadoTick128 *b)
{
    MalvadoTick128 out;
    uint64_t carry = 0;
    for (unsigned i = 0; i < 4; ++i) {
        uint64_t sum = (uint64_t)a->limb[i] + b->limb[i] + carry;
        out.limb[i] = (uint32_t)sum;
        carry = sum >> 32;
    }
    /* The caller only adds values whose sum stays below 2^128. */
    return out;
}

/* Shift left into a 256-bit accumulator. Returns 1 when a nonzero bit moved
 * above bit 127, which the caller treats as an overflow. */
static int
tick128_shift_left(MalvadoTick128 *out, const MalvadoTick128 *value, unsigned shift)
{
    uint32_t shifted[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    unsigned limb_shift = shift / 32, bit_shift = shift % 32;
    for (unsigned i = 0; i < 4; ++i) {
        uint64_t bits = (uint64_t)value->limb[i] << bit_shift;
        shifted[i + limb_shift] |= (uint32_t)bits;
        shifted[i + limb_shift + 1] |= (uint32_t)(bits >> 32);
    }
    int lost = !!(shifted[4] | shifted[5] | shifted[6] | shifted[7]);
    out->limb[0] = shifted[0];
    out->limb[1] = shifted[1];
    out->limb[2] = shifted[2];
    out->limb[3] = shifted[3];
    return lost;
}

/* Shift right; the low bits are discarded, and the caller loses nothing
 * because the shifted-out part is smaller than one tick. */
static void
tick128_shift_right(MalvadoTick128 *out, const MalvadoTick128 *value, unsigned shift)
{
    unsigned limb_shift = shift / 32, bit_shift = shift % 32;
    for (unsigned i = 0; i < 4; ++i) {
        uint64_t part = 0;
        if (i + limb_shift < 4)
            part |= (uint64_t)value->limb[i + limb_shift] >> bit_shift;
        if (bit_shift && i + limb_shift + 1 < 4)
            part |= (uint64_t)value->limb[i + limb_shift + 1] << (32 - bit_shift);
        out->limb[i] = (uint32_t)part;
    }
}

/* The value (1 << bits) - 1, with all bits below the given position set. */
static MalvadoTick128
tick128_low_bits(unsigned bits)
{
    MalvadoTick128 out = {{0, 0, 0, 0}};
    unsigned full = bits / 32;
    for (unsigned i = 0; i < full && i < 4; ++i)
        out.limb[i] = TICK_LIMB_MASK;
    if (full < 4)
        out.limb[full] = (UINT32_C(1) << (bits % 32)) - 1;
    return out;
}

/* The exact ceiling of value / 1000, with a 128-bit quotient. The caller
 * guarantees that the quotient fits in 64 bits. */
static MalvadoTick128
tick128_ceil_div_1000(const MalvadoTick128 *value)
{
    MalvadoTick128 out;
    uint64_t remainder = 0;
    for (int i = 3; i >= 0; --i) {
        /* remainder < 1000, so this product stays below 2^42. */
        uint64_t current = remainder * (UINT64_C(1) << 32) + value->limb[i];
        out.limb[i] = (uint32_t)(current / 1000);
        remainder = current % 1000;
    }
    if (remainder) {
        uint64_t carry = 1;
        for (unsigned i = 0; i < 4 && carry; ++i) {
            uint64_t sum = (uint64_t)out.limb[i] + carry;
            out.limb[i] = (uint32_t)sum;
            carry = sum >> 32;
        }
    }
    return out;
}

/* Decode a positive finite binary64 value into an exact integer mantissa
 * below 2^53 and a power-of-two exponent: value == mantissa * 2^exponent. */
static void
tick_decode(double value, uint64_t *mantissa, int *exponent)
{
    int shift;
    double fraction = frexp(value, &shift);
    uint64_t bits = (uint64_t)(fraction * 9007199254740992.0); /* fraction * 2^53 */
    *mantissa = bits;
    *exponent = shift - 53;
}

MvResult
malvado_clock_duration_ticks(double rate, double milliseconds, uint64_t *ticks)
{
    if (!ticks || !isfinite(rate) || rate <= 0 ||
        !isfinite(milliseconds) || milliseconds < 0)
        return MV_INVALID_ARGUMENT;
    if (milliseconds == 0) {
        *ticks = 0;
        return MV_OK;
    }
    /* The duration and the rate are exact binary64 values, so their product
     * is two integer mantissas times a common power of two. Ceil-divide that
     * exact rational by 1000; never round the product or the per-tick span. */
    uint64_t duration_mantissa, rate_mantissa;
    int duration_exponent, rate_exponent;
    tick_decode(milliseconds, &duration_mantissa, &duration_exponent);
    tick_decode(rate, &rate_mantissa, &rate_exponent);
    MalvadoTick128 product = tick128_mul(duration_mantissa, rate_mantissa);
    int shift = duration_exponent + rate_exponent;
    /* The ceiling of value / 1000 fits in uint64_t exactly when the value
     * itself stays at or below 1000 * UINT64_MAX. */
    MalvadoTick128 limit = tick128_mul(UINT64_MAX, 1000);
    MalvadoTick128 scaled;
    if (shift >= 0) {
        if (shift > 127) return MV_OVERFLOW;
        if (tick128_shift_left(&scaled, &product, (unsigned)shift)) return MV_OVERFLOW;
    } else {
        unsigned bits = (unsigned)-shift;
        if (bits >= 128) {
            /* The exact value is positive and below one tick. */
            *ticks = 1;
            return MV_OK;
        }
        /* ceil(value / 1000) == ceil(ceil(value / 2^bits) / 1000). */
        MalvadoTick128 mask = tick128_low_bits(bits);
        MalvadoTick128 rounded = tick128_add(&product, &mask);
        tick128_shift_right(&scaled, &rounded, bits);
    }
    if (tick128_compare(&scaled, &limit) > 0) return MV_OVERFLOW;
    MalvadoTick128 quotient = tick128_ceil_div_1000(&scaled);
    *ticks = (uint64_t)quotient.limb[0] | ((uint64_t)quotient.limb[1] << 32);
    return MV_OK;
}
