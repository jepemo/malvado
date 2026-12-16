/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |_| | ( (| ( (_| | |_| |
 * |_||_||_|\_||_|\____|\_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/timing.h"
#include "process_manager.h"
#include "clock.h"
#include <math.h>
#include <stdlib.h>

struct MvTimer {
    MvRuntimeId runtime;
    uint64_t start, accumulated, duration_ticks;
    double duration_ms;
    int paused;
};

MvResult
mv_game_ticks(MvContext *ctx, uint64_t *out)
{
    if (!ctx || !out) return MV_INVALID_ARGUMENT;
    *out = malvado_process_ticks(ctx);
    return MV_OK;
}

static double
ticks_to_ms(MvContext *ctx, uint64_t ticks)
{
    return ((double)ticks * 1000.0) / malvado_context_rate(ctx);
}

MvResult
mv_game_time_ms(MvContext *ctx, double *out)
{
    if (!ctx || !out) return MV_INVALID_ARGUMENT;
    double ms = ticks_to_ms(ctx, malvado_process_ticks(ctx));
    if (!isfinite(ms)) return MV_OVERFLOW;
    *out = ms;
    return MV_OK;
}

static MvResult
timer_now(MvContext *ctx, const MvTimer *timer, uint64_t *now)
{
    MvRuntimeId runtime;
    if (!timer || mv_context_runtime_id(ctx, &runtime) != MV_OK ||
        timer->runtime.sequence != runtime.sequence || timer->runtime.high != runtime.high ||
        timer->runtime.low != runtime.low) return MV_INVALID_ARGUMENT;
    *now = malvado_process_ticks(ctx);
    return MV_OK;
}

static uint64_t
timer_span(const MvTimer *timer, uint64_t now)
{
    /* These intervals are disjoint subsets of the context's executed ticks. */
    return timer->accumulated + (timer->paused ? 0 : now - timer->start);
}

static MvResult
timer_start(MvContext *ctx, MvTimer *timer, uint64_t now, double ms)
{
    uint64_t span;
    MvResult result = malvado_clock_duration_ticks(malvado_context_rate(ctx), ms, &span);
    if (result != MV_OK) return result;
    if (span > UINT64_MAX - now) return MV_OVERFLOW;
    *timer = (MvTimer){.runtime = timer->runtime, .start = now,
                       .duration_ticks = span, .duration_ms = ms == 0 ? 0 : ms};
    return MV_OK;
}

MvResult
mv_timer_create(MvContext *ctx, double ms, MvTimer **out)
{
    MvTimer value;
    if (!out || mv_context_runtime_id(ctx, &value.runtime) != MV_OK) return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    MvResult result = timer_start(ctx, &value, malvado_process_ticks(ctx), ms);
    if (result != MV_OK) return result;
    MvTimer *timer = malloc(sizeof(*timer));
    if (!timer) return MV_OUT_OF_MEMORY;
    *timer = value;
    *out = timer;
    return MV_OK;
}

MvResult
mv_timer_elapsed(MvContext *ctx, const MvTimer *timer, double *out)
{
    uint64_t now;
    if (!out || timer_now(ctx, timer, &now) != MV_OK) return MV_INVALID_ARGUMENT;
    uint64_t span = timer_span(timer, now);
    *out = span >= timer->duration_ticks ? timer->duration_ms :
        fmin(timer->duration_ms, ticks_to_ms(ctx, span));
    return MV_OK;
}

MvResult
mv_timer_remaining(MvContext *ctx, const MvTimer *timer, double *out)
{
    double elapsed;
    if (!out) return MV_INVALID_ARGUMENT;
    MvResult result = mv_timer_elapsed(ctx, timer, &elapsed);
    if (result == MV_OK) *out = timer->duration_ms - elapsed;
    return result;
}

MvResult
mv_timer_finished(MvContext *ctx, const MvTimer *timer, int *out)
{
    uint64_t now;
    if (!out || timer_now(ctx, timer, &now) != MV_OK) return MV_INVALID_ARGUMENT;
    *out = timer_span(timer, now) >= timer->duration_ticks;
    return MV_OK;
}

MvResult
mv_timer_paused(MvContext *ctx, const MvTimer *timer, int *out)
{
    uint64_t now;
    if (!out || timer_now(ctx, timer, &now) != MV_OK) return MV_INVALID_ARGUMENT;
    *out = timer->paused;
    return MV_OK;
}

MvResult
mv_timer_reset(MvContext *ctx, MvTimer *timer, const double *ms)
{
    uint64_t now;
    MvResult result = timer_now(ctx, timer, &now);
    return result == MV_OK ? timer_start(ctx, timer, now, ms ? *ms : timer->duration_ms) : result;
}

MvResult
mv_timer_pause(MvContext *ctx, MvTimer *timer)
{
    uint64_t now;
    MvResult result = timer_now(ctx, timer, &now);
    if (result != MV_OK || timer->paused) return result;
    uint64_t span = timer_span(timer, now);
    if (span < timer->duration_ticks) {
        timer->accumulated = span;
        timer->paused = 1;
    }
    return MV_OK;
}

MvResult
mv_timer_resume(MvContext *ctx, MvTimer *timer)
{
    uint64_t now;
    MvResult result = timer_now(ctx, timer, &now);
    if (result != MV_OK || !timer->paused) return result;
    if (timer->duration_ticks - timer->accumulated > UINT64_MAX - now) return MV_OVERFLOW;
    timer->start = now;
    timer->paused = 0;
    return MV_OK;
}

void mv_timer_destroy(MvTimer *timer) { free(timer); }
