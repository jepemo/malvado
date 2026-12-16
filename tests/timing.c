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
#undef NDEBUG
#include "malvado/process.h"
#include "malvado/timing.h"
#include <assert.h>
#include <math.h>

static MvStepResult step(MvContext *ctx, MvProcessId id, void *user)
{
    int *state = user;
    uint64_t ticks;
    assert(mv_game_ticks(ctx, &ticks) == MV_OK);
    assert(mv_process_tick(ctx) == MV_BUSY);
    if ((*state)++ == 0) {
        assert(ticks == 1);
        assert(mv_process_wait(ctx, id + 1, 0) == MV_INVALID_ARGUMENT);
        assert(mv_process_wait(ctx, id, nextafter(400.0, INFINITY)) == MV_OK);
        assert(mv_process_wait(ctx, id, NAN) == MV_INVALID_ARGUMENT);
        return MV_STEP_YIELD;
    }
    assert(ticks == 3);
    return MV_STEP_ERROR;
}

static void check_deadline_overflow(void)
{
    const double duration = 281470681808895.0;
    MvContext *game = mv_process_context_create(65537000.0, 2);
    assert(game);
    MvTimer *timer = NULL;
    assert(mv_timer_create(game, duration, &timer) == MV_OK);
    assert(mv_timer_pause(game, timer) == MV_OK);
    assert(mv_process_tick(game) == MV_OK);
    assert(mv_timer_reset(game, timer, NULL) == MV_OVERFLOW);
    assert(mv_timer_reset(game, timer, &duration) == MV_OVERFLOW);
    assert(mv_timer_resume(game, timer) == MV_OVERFLOW);
    double ms;
    int flag;
    assert(mv_timer_elapsed(game, timer, &ms) == MV_OK && ms == 0);
    assert(mv_timer_remaining(game, timer, &ms) == MV_OK && ms == duration);
    assert(mv_timer_paused(game, timer, &flag) == MV_OK && flag);
    assert(mv_timer_finished(game, timer, &flag) == MV_OK && !flag);
    assert(mv_timer_create(game, duration, &timer) == MV_OVERFLOW);
    mv_timer_destroy(timer);
    mv_context_destroy(game);
}

int main(void)
{
    check_deadline_overflow();
    MvContext *game = mv_process_context_create(2.5, 2);
    MvContext *other = mv_process_context_create(60, 2);
    assert(game && other);
    uint64_t ticks;
    double ms;
    assert(mv_game_ticks(game, &ticks) == MV_OK && ticks == 0);
    assert(mv_game_time_ms(game, &ms) == MV_OK && ms == 0);
    unsigned steps;
    assert(mv_context_advance(game, 4, &steps) == MV_OK && steps == 2);
    assert(mv_context_dropped_seconds(game) > 0);
    assert(mv_game_ticks(game, &ticks) == MV_OK && ticks == 0);

    MvTimer *timer = NULL;
    assert(mv_timer_create(game, 400.25, &timer) == MV_OK);
    MvProcessId id;
    int state = 0, flag;
    assert(mv_process_spawn(game, 0, 0, step, NULL, &state, &id) == MV_OK);
    assert(mv_process_wait(game, id, 1000) == MV_INVALID_ARGUMENT);
    assert(mv_process_tick(game) == MV_OK && state == 1);
    assert(mv_game_time_ms(game, &ms) == MV_OK && ms == 400.0);
    assert(mv_timer_pause(game, timer) == MV_OK);
    assert(mv_timer_pause(game, timer) == MV_OK);
    assert(mv_process_tick(game) == MV_OK && state == 1);
    assert(mv_timer_paused(game, timer, &flag) == MV_OK && flag);
    assert(mv_timer_remaining(game, timer, &ms) == MV_OK && ms == 0.25);
    double invalid = INFINITY;
    assert(mv_timer_reset(game, timer, &invalid) == MV_INVALID_ARGUMENT);
    assert(mv_timer_resume(game, timer) == MV_OK);
    assert(mv_process_tick(game) == MV_PROCESS_ERROR && state == 2);
    assert(mv_game_ticks(game, &ticks) == MV_OK && ticks == 3);
    assert(mv_game_ticks(other, &ticks) == MV_OK && ticks == 0);
    assert(mv_context_ticks(game) == 2);
    assert(mv_timer_finished(game, timer, &flag) == MV_OK && flag);
    assert(mv_timer_pause(game, timer) == MV_OK);
    assert(mv_timer_paused(game, timer, &flag) == MV_OK && !flag);
    assert(mv_timer_elapsed(game, timer, &ms) == MV_OK && ms == 400.25);
    assert(mv_timer_reset(game, timer, NULL) == MV_OK);
    assert(mv_timer_elapsed(game, timer, &ms) == MV_OK && ms == 0);
    assert(mv_timer_elapsed(other, timer, &ms) == MV_INVALID_ARGUMENT);
    mv_context_destroy(game);
    assert(mv_timer_elapsed(other, timer, &ms) == MV_INVALID_ARGUMENT);
    mv_timer_destroy(timer);
    mv_context_destroy(other);
    return 0;
}
