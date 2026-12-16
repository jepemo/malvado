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
#ifndef MALVADO_TIMING_H
#define MALVADO_TIMING_H

#include "malvado/malvado.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Game clocks. All timing operations use the context owner thread. */

/** Copy monotonic wall time in milliseconds from the same source as the
 *  diagnostic timestamps. This needs no context or platform initialization.
 *  @param milliseconds Receives a nonnegative value; must not be NULL.
 *  @return MV_OK, MV_INVALID_ARGUMENT for a NULL output, or MV_IO_ERROR
 *  when the platform clock cannot be read. On failure the output is
 *  unchanged. */
MvResult mv_time_ms(double *milliseconds);
/** Copy the number of logical scheduler ticks this context executed. Each
 *  successful mv_process_tick entry counts once, including manual calls.
 *  Planned mv_context_advance steps do not count until the host runs them.
 *  @param ctx Live context; must not be NULL.
 *  @param ticks Receives the tick count; must not be NULL.
 *  @return MV_OK or MV_INVALID_ARGUMENT. On failure the output is unchanged. */
MvResult mv_game_ticks(MvContext *ctx, uint64_t *ticks);
/** Copy executed game time in milliseconds: scheduler ticks scaled by the
 *  configured ticks-per-second rate, in binary64 arithmetic. This is the
 *  time timers and process waits use. The configured rate is not modified.
 *  @param ctx Live context; must not be NULL.
 *  @param milliseconds Receives elapsed game time; must not be NULL.
 *  @return MV_OK, MV_INVALID_ARGUMENT or MV_OVERFLOW. On failure the output
 *  is unchanged. */
MvResult mv_game_time_ms(MvContext *ctx, double *milliseconds);

/* Process waits. A wait delays one process without touching the scheduler
 * or the other processes. The scheduler compares deadlines with logical tick
 * counts, so waits are deterministic and never depend on wall time. */

/** Make this process wait before its next step. Only the process named by
 *  id, from its own step callback on the context owner thread, may wait.
 *  Requests from another callback, process, thread or context, and unknown
 *  or dead processes, return MV_INVALID_ARGUMENT or MV_NOT_FOUND. The
 *  scheduler gates the ordinary step callback before invoking it: ticks that
 *  start before the deadline skip the callback, and the first tick at or
 *  after the deadline clears the wait and runs the callback. Durations are
 *  finite, nonnegative milliseconds converted with the exact ceiling of
 *  duration * configured rate / 1000 computed from the binary64 values; a
 *  zero duration still waits for the next tick, and a wait never resumes
 *  early, including at exact tick boundaries. A killed process discards its
 *  deadlines with its state. On failure the process is unchanged.
 *  @param ctx Live context; must not be NULL.
 *  @param id The process requesting its own wait; must not be zero.
 *  @param milliseconds Finite, nonnegative wait duration.
 *  @return MV_OK, MV_INVALID_ARGUMENT, MV_NOT_FOUND, MV_BUSY during context
 *  shutdown, or MV_OVERFLOW when the duration or the tick count cannot be
 *  represented. */
MvResult mv_process_wait(MvContext *ctx, MvProcessId id, double milliseconds);
/** Register a deferred wait and copy its nonzero token. The scheduler does
 *  not gate the step callback; a language binding runs its own cadence and
 *  then polls mv_process_wait_ready after it. Validation, conversion and
 *  deadlines follow mv_process_wait. An existing deferred wait must finish
 *  or be cancelled first. On failure the output and process are unchanged.
 *  @param ctx Live context; must not be NULL.
 *  @param id The process requesting its own wait; must not be zero.
 *  @param milliseconds Finite, nonnegative wait duration.
 *  @param token Receives the token that names this deferred wait.
 *  @return MV_OK, MV_INVALID_ARGUMENT, MV_NOT_FOUND, MV_BUSY or MV_OVERFLOW. */
MvResult mv_process_wait_deferred(MvContext *ctx, MvProcessId id, double milliseconds,
                                  uint64_t *token);
/** Copy the state of the deferred wait of this process, and consume the due
 *  state. Identity, context and error rules follow mv_process_wait; the
 *  same process consumes its own state from its own callback. The output
 *  distinguishes an expired wait from a pending one and from none: 1 means
 *  the wait expired and its due state was consumed, 0 means a wait is
 *  pending and blocks this tick, and -1 means no deferred wait is
 *  registered. On failure the output is unchanged.
 *  @param ctx Live context; must not be NULL.
 *  @param id The process consuming its own deferred wait; must not be zero.
 *  @param ready Receives 1 for expired, 0 for pending, or -1 for none.
 *  @return MV_OK, MV_INVALID_ARGUMENT, MV_NOT_FOUND or MV_BUSY. */
MvResult mv_process_wait_ready(MvContext *ctx, MvProcessId id, int *ready);
/** Cancel the deferred wait that matches token. Identity and error rules
 *  follow mv_process_wait. Cancelling a token that no longer matches, or
 *  cancelling with no registered wait, is harmless and returns MV_OK; the
 *  process keeps its current state.
 *  @param ctx Live context; must not be NULL.
 *  @param id The process cancelling its own deferred wait; must not be zero.
 *  @param token Token returned by mv_process_wait_deferred.
 *  @return MV_OK, MV_INVALID_ARGUMENT, MV_NOT_FOUND or MV_BUSY. */
MvResult mv_process_wait_cancel(MvContext *ctx, MvProcessId id, uint64_t token);

/* Timers. A timer measures one duration in game time, accumulated tick by
 * tick across pauses without per-tick rounding. */

typedef struct MvTimer MvTimer;

/** Create a timer that starts immediately, running and not paused. The
 *  caller owns the timer and destroys it with mv_timer_destroy, also after
 *  the context closes. A zero duration starts finished. Durations are
 *  finite, nonnegative milliseconds converted with the exact ceiling of
 *  duration * configured rate / 1000 computed from the binary64 values.
 *  On failure the output is unchanged and nothing is allocated.
 *  @param ctx Live context; must not be NULL.
 *  @param duration_ms Finite, nonnegative timer duration.
 *  @param out Receives the owned timer; must not be NULL.
 *  @return MV_OK, MV_INVALID_ARGUMENT, MV_BUSY during context shutdown,
 *  MV_OVERFLOW for an unrepresentable duration, or MV_OUT_OF_MEMORY. */
MvResult mv_timer_create(MvContext *ctx, double duration_ms, MvTimer **out);
/** Copy elapsed game time in milliseconds, clamped to [0, duration]. This
 *  stops while the timer is paused and holds the duration once finished.
 *  @param ctx Live context that created the timer.
 *  @param timer Timer created by that same context.
 *  @param out Receives the elapsed time; must not be NULL.
 *  @return MV_OK, or MV_INVALID_ARGUMENT for NULL outputs and NULL, stale
 *  or foreign timers. On failure the output is unchanged. */
MvResult mv_timer_elapsed(MvContext *ctx, const MvTimer *timer, double *out);
/** Copy the remaining time, max(0, duration - elapsed). Rules follow
 *  mv_timer_elapsed. */
MvResult mv_timer_remaining(MvContext *ctx, const MvTimer *timer, double *out);
/** Copy whether the timer finished. Finished is sticky until
 *  mv_timer_reset. Rules follow mv_timer_elapsed. */
MvResult mv_timer_finished(MvContext *ctx, const MvTimer *timer, int *out);
/** Copy whether the timer is paused. A finished timer is never paused.
 *  Rules follow mv_timer_elapsed. */
MvResult mv_timer_paused(MvContext *ctx, const MvTimer *timer, int *out);
/** Restart the timer. A NULL duration reuses the current one. Validation
 *  and conversion follow mv_timer_create; a failed call changes nothing.
 *  Restarting clears pause and finished state, and a zero duration restarts
 *  finished. Rules follow mv_timer_elapsed.
 *  @param duration_ms New duration, or NULL to keep the current one.
 *  @return MV_OK, MV_INVALID_ARGUMENT or MV_OVERFLOW. */
MvResult mv_timer_reset(MvContext *ctx, MvTimer *timer, const double *duration_ms);
/** Pause the timer. Pausing is idempotent and does not affect a finished
 *  timer. Rules follow mv_timer_elapsed.
 *  @return MV_OK or MV_INVALID_ARGUMENT. */
MvResult mv_timer_pause(MvContext *ctx, MvTimer *timer);
/** Resume the timer. Resuming is idempotent. Rules follow mv_timer_elapsed.
 *  @return MV_OK, MV_INVALID_ARGUMENT or MV_OVERFLOW. */
MvResult mv_timer_resume(MvContext *ctx, MvTimer *timer);
/** Destroy an owned timer. NULL is safe. Also valid after the context
 *  closes: a timer stores the runtime identity without retaining the context.
 *  For other timer operations, pass a live context. A different context
 *  cannot access the timer. */
void mv_timer_destroy(MvTimer *timer);

#ifdef __cplusplus
}
#endif
#endif
