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

#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/core/draw_geometry.h"
#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static void release(void *data) { ++*(int *)data; }

typedef struct {
    MvContext *ctx;
    int releases;
    MvProcessId spawned;
} CleanupState;

static MvStepResult finish(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_DONE;
}

static void release_before_destructor(void *data)
{
    ++((CleanupState *)data)->releases;
}

static void spawn_from_destructor(void *data)
{
    CleanupState *state = data;
    assert(state->releases == 1);
    assert(mv_process_spawn(state->ctx,0,0,idle,NULL,NULL,&state->spawned) == MV_OK);
}

static void spawn_during_shutdown(void *data)
{
    CleanupState *state = data;
    assert(state->releases == 1);
    assert(mv_process_spawn(state->ctx,0,0,idle,NULL,NULL,&state->spawned) == MV_BUSY);
}

static void inspect(const MvStoredDraw *command, void *user)
{
    unsigned *index = user;
    if (*index == 0) {
        assert(command->kind == MV_STORED_BOX && command->width == 4 && command->color.r == 1);
    } else if (*index == 1) {
        assert(command->kind == MV_STORED_CIRCLE && command->radius == 2 && command->filled == 0);
    } else if (*index == 2) {
        assert(command->kind == MV_STORED_LINE && command->thickness == 1.5f);
        assert(command->x == INT_MIN && command->y == 2 && command->x2 == INT_MAX && command->y2 == 3);
        assert(command->color.a == 127);
    } else if (*index == 3) {
        assert(command->kind == MV_STORED_TEXT && !strcmp(command->text,"copied"));
        assert(command->size == -1 && command->alignment == MV_TEXT_ALIGN_LEFT);
    } else if (*index == 4) {
        assert(command->kind == MV_STORED_TEXT && !strcmp(command->text, "line\ntext"));
        assert(command->size == 20 && command->alignment == MV_TEXT_ALIGN_RIGHT);
    } else assert(command->kind == MV_STORED_CUSTOM);
    ++*index;
}

static void inspect_vectors(const MvStoredDraw *command, void *user)
{
    unsigned *index = user;
    const MvStoredDrawKind kinds[] = {MV_STORED_BOX, MV_STORED_BOX, MV_STORED_CIRCLE};
    assert(command->kind == (*index < 3 ? kinds[*index] : MV_STORED_MESH));
    if (*index >= 3) {
        const MvDrawMesh *mesh = command->data;
        assert(mesh->count && command->destroy);
        /* The caller changed its points to 900 after each call. */
        for (size_t i = 0; i < mesh->count * 6; ++i) assert(mesh->points[i] < 100);
    }
    ++*index;
}

static void vector_commands(MvContext *other)
{
    MvContext *ctx = mv_context_create(60,4);
    MvProcessId id;
    MvProcessRef ref;
    const MvColor color = {1,2,3,255};
    assert(ctx);
    assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&id) == MV_OK);
    assert(mv_process_ref_create(ctx,id,&ref) == MV_OK);
    assert(mv_process_draw_point(ctx,ref,3,4,color) == MV_OK);
    assert(mv_process_draw_rect(ctx,ref,0,0,9,9,0,0,1,color) == MV_OK);
    assert(mv_process_draw_circle_styled(ctx,ref,9,9,4,0,1,color) == MV_OK);
    assert(mv_process_draw_rect(ctx,ref,0,0,9,9,3,1,1,color) == MV_OK);
    assert(mv_process_draw_circle_styled(ctx,ref,9,9,4,0,2,color) == MV_OK);
    assert(mv_process_draw_triangle(ctx,ref,0,0,9,0,0,9,1,1,color) == MV_OK);
    assert(mv_process_draw_ellipse(ctx,ref,9,9,5,3,30,1,1,color) == MV_OK);
    assert(mv_process_draw_arc(ctx,ref,9,9,5,0,90,1,color) == MV_OK);
    assert(mv_process_draw_sector(ctx,ref,9,9,5,0,90,1,1,color) == MV_OK);
    for (int shape = 0; shape < 3; ++shape) {
        MvDrawPoint points[] = {{0,0},{9,0},{9,9},{0,9}};
        assert((shape == 0 ? mv_process_draw_polygon(ctx,ref,points,4,1,1,color) :
                shape == 1 ? mv_process_draw_polyline(ctx,ref,points,4,1,1,color) :
                             mv_process_draw_bezier(ctx,ref,points,4,1,color)) == MV_OK);
        for (int i = 0; i < 4; ++i) points[i] = (MvDrawPoint){900,900};
    }
    size_t count;
    unsigned index = 0;
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 12);
    assert(malvado_process_draw_visit(ctx,ref,inspect_vectors,&index) == MV_OK && index == 12);

    /* A zero sweep is valid and adds nothing. Bad input also adds nothing. */
    const MvDrawPoint bow_tie[] = {{0,0},{9,9},{9,0},{0,9}};
    assert(mv_process_draw_arc(ctx,ref,9,9,5,0,0,1,color) == MV_OK);
    assert(mv_process_draw_sector(ctx,ref,9,9,5,0,0,1,1,color) == MV_OK);
    assert(mv_process_draw_point(ctx,ref,INT_MAX,0,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_rect(ctx,ref,0,0,9,9,-1,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_circle_styled(ctx,ref,0,0,0,0,2,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_triangle(ctx,ref,0,0,1,1,2,2,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_ellipse(ctx,ref,0,0,1,1,NAN,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_polygon(ctx,ref,bow_tie,4,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_polyline(ctx,ref,bow_tie,1,0,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_arc(ctx,ref,0,0,1,0,361,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_sector(ctx,ref,0,0,1,INFINITY,1,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_bezier(ctx,ref,bow_tie,2,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_polyline(other,ref,bow_tie,4,0,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_arc(other,ref,9,9,5,0,0,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 12);

    assert(mv_process_draw_clear(ctx,ref) == MV_OK);
    assert(mv_process_draw_polyline(ctx,ref,bow_tie,4,0,1,color) == MV_OK);
    int killed;
    assert(mv_process_kill(ctx,ref,&killed) == MV_OK && killed);
    assert(mv_process_draw_polyline(ctx,ref,bow_tie,4,0,1,color) == MV_NOT_FOUND);
    assert(mv_process_draw_arc(ctx,ref,9,9,5,0,0,1,color) == MV_NOT_FOUND);
    mv_context_destroy(ctx);
}

int main(void)
{
    MvContext *ctx = mv_context_create(60,4), *other = mv_context_create(60,4);
    MvProcessId id;
    MvProcessRef ref;
    assert(ctx && other);
    assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&id) == MV_OK);
    assert(mv_process_ref_create(ctx,id,&ref) == MV_OK);
    MvProcessId other_id;
    MvProcessRef other_ref;
    assert(mv_process_spawn(other,0,0,idle,NULL,NULL,&other_id) == MV_OK);
    assert(other_id == id);
    assert(mv_process_ref_create(other,other_id,&other_ref) == MV_OK);
    assert(mv_process_draw_box(ctx,ref,1,1,1,1,1,(MvColor){0}) == MV_OK);
    assert(mv_process_draw_box(other,other_ref,1,1,1,1,1,(MvColor){0}) == MV_OK);
    size_t other_count = 0;
    assert(mv_process_draw_count(ctx,ref,&other_count) == MV_OK && other_count == 1);
    assert(mv_process_draw_count(other,other_ref,&other_count) == MV_OK && other_count == 1);
    assert(mv_process_draw_clear(ctx,ref) == MV_OK);
    size_t count = 99;
    MvColor color = {1,2,3,255};
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 0);
    assert(mv_process_draw_box(ctx,ref,0,0,4,6,1,color) == MV_OK);
    assert(mv_process_draw_circle(ctx,ref,0,0,2,0,color) == MV_OK);
    assert(mv_process_draw_line(ctx,ref,INT_MIN,2,INT_MAX,3,1.5,
        (MvColor){1,2,3,127}) == MV_OK);
    const double invalid[] = {0, -1, NAN, INFINITY, FLT_MIN / 2.0, FLT_MAX};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        assert(mv_process_draw_line(ctx,ref,0,0,0,0,invalid[i],color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_line(other,ref,0,0,1,1,1,color) == MV_INVALID_ARGUMENT);
    char text[] = "copied";
    assert(mv_process_draw_text(ctx,ref,text,INT_MIN,INT_MAX,-1,color) == MV_OK);
    text[0] = 'X';
    assert(mv_process_draw_text_aligned(ctx,ref,"line\ntext",10,20,20,
        MV_TEXT_ALIGN_RIGHT,color) == MV_OK);
    assert(mv_process_draw_text_aligned(ctx,ref,"invalid",0,0,20,-1,color) == MV_INVALID_ARGUMENT);
    int releases = 0;
    MvStoredDraw owned = {.kind = MV_STORED_CUSTOM, .data = &releases, .destroy = release};
    assert(malvado_process_draw_owned(ctx,ref,owned) == MV_OK);
    assert(mv_process_draw_box(ctx,ref,INT_MAX,0,1,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_box(ctx,ref,0,0,0,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_box(ctx,ref,0,0,1,1,2,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_circle(ctx,ref,INT_MIN,0,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_circle(ctx,ref,0,INT_MAX,1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_circle(ctx,ref,0,0,-1,1,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_text(ctx,ref,NULL,0,0,20,color) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_clear(other,ref) == MV_INVALID_ARGUMENT);
    count = 99;
    assert(mv_process_draw_count(other,ref,&count) == MV_INVALID_ARGUMENT && count == 99);
    assert(mv_process_draw_count(NULL,ref,&count) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_count(ctx,ref,NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(mv_process_signal(ctx,id,MV_SIGNAL_SLEEP,0) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(mv_process_signal(ctx,id,MV_SIGNAL_FREEZE,0) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    unsigned index = 0;
    assert(malvado_process_draw_visit(ctx,ref,inspect,&index) == MV_OK && index == 6);
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 6);
    assert(mv_process_graphic_clear(ctx,ref) == MV_OK);
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 6);
    assert(mv_process_draw_clear(ctx,ref) == MV_OK && releases == 1);
    assert(mv_process_draw_clear(ctx,ref) == MV_OK && releases == 1);
    for (unsigned i = 0; i < 4; ++i) {
        assert(malvado_process_draw_owned(ctx,ref,owned) == MV_OK);
        assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 1);
        assert(mv_process_draw_clear(ctx,ref) == MV_OK);
        assert(releases == (int)i + 2);
    }
    assert(malvado_process_draw_owned(ctx,ref,owned) == MV_OK);
    int killed;
    assert(mv_process_kill(ctx,ref,&killed) == MV_OK && killed && releases == 5);
    count = 99;
    assert(mv_process_draw_count(ctx,ref,&count) == MV_NOT_FOUND && count == 99);
    assert(malvado_process_draw_owned(ctx,ref,owned) == MV_NOT_FOUND && releases == 5);
    assert(mv_process_draw_line(ctx,ref,0,0,1,1,1,color) == MV_NOT_FOUND);
    assert(mv_process_tick(ctx) == MV_OK && releases == 6);
    assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&id) == MV_OK);
    assert(mv_process_ref_create(ctx,id,&ref) == MV_OK);
    assert(malvado_process_draw_owned(ctx,ref,owned) == MV_OK);
    MvProcessId survivor_id;
    MvProcessRef survivor;
    assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&survivor_id) == MV_OK);
    assert(mv_process_ref_create(ctx,survivor_id,&survivor) == MV_OK);
    assert(malvado_process_draw_owned(ctx,survivor,owned) == MV_OK);
    assert(mv_process_kill(ctx,ref,&killed) == MV_OK && killed);
    assert(mv_process_tick(ctx) == MV_OK && releases == 7);
    assert(mv_process_draw_count(ctx,survivor,&count) == MV_OK && count == 1);
    assert(mv_process_draw_clear(ctx,survivor) == MV_OK && releases == 8);
    mv_context_destroy(ctx);
    assert(releases == 8);
    vector_commands(other);
    mv_context_destroy(other);

    MvContext *cleanup = mv_context_create(60,4);
    assert(cleanup);
    CleanupState tick_cleanup = {cleanup,0,0};
    MvProcessId cleanup_id;
    MvProcessRef cleanup_ref;
    assert(mv_process_spawn(cleanup,0,0,finish,spawn_from_destructor,&tick_cleanup,&cleanup_id) == MV_OK);
    assert(mv_process_ref_create(cleanup,cleanup_id,&cleanup_ref) == MV_OK);
    assert(malvado_process_draw_owned(cleanup,cleanup_ref,(MvStoredDraw){
        .kind = MV_STORED_CUSTOM, .data = &tick_cleanup, .destroy = release_before_destructor}) == MV_OK);
    /* Fill the initial process capacity so the destructor's spawn moves items. */
    for (unsigned i = 1; i < 16; ++i)
        assert(mv_process_spawn(cleanup,0,0,idle,NULL,NULL,&cleanup_id) == MV_OK);
    assert(mv_process_tick(cleanup) == MV_OK);
    assert(tick_cleanup.releases == 1 && tick_cleanup.spawned != 0);
    assert(mv_process_count(cleanup) == 16);
    mv_context_destroy(cleanup);

    cleanup = mv_context_create(60,4);
    assert(cleanup);
    CleanupState shutdown_cleanup = {cleanup,0,0};
    assert(mv_process_spawn(cleanup,0,0,idle,spawn_during_shutdown,&shutdown_cleanup,&cleanup_id) == MV_OK);
    assert(mv_process_ref_create(cleanup,cleanup_id,&cleanup_ref) == MV_OK);
    assert(malvado_process_draw_owned(cleanup,cleanup_ref,(MvStoredDraw){
        .kind = MV_STORED_CUSTOM, .data = &shutdown_cleanup,
        .destroy = release_before_destructor}) == MV_OK);
    mv_context_destroy(cleanup);
    assert(shutdown_cleanup.releases == 1 && shutdown_cleanup.spawned == 0);

    cleanup = mv_context_create(60,4);
    assert(cleanup);
    MvProcessRef clustered[64];
    for (unsigned i = 0; i < 64; ++i) {
        assert(mv_process_spawn(cleanup,0,0,idle,NULL,NULL,&cleanup_id) == MV_OK);
        assert(mv_process_ref_create(cleanup,cleanup_id,&clustered[i]) == MV_OK);
    }
    for (unsigned round = 0; round < 4; ++round) {
        int present[64];
        for (unsigned i = 0; i < 64; ++i)
            assert(mv_process_draw_box(cleanup,clustered[i],0,0,1,1,1,color) == MV_OK);
        for (unsigned i = 0; i < 64; ++i) present[i] = 1;
        for (unsigned i = 0; i < 64; ++i) {
            unsigned index = (i * 17 + round * 11) % 64;
            assert(mv_process_draw_clear(cleanup,clustered[index]) == MV_OK);
            present[index] = 0;
            for (unsigned j = 0; j < 64; ++j) {
                size_t current = 99;
                assert(mv_process_draw_count(cleanup,clustered[j],&current) == MV_OK);
                assert(current == (size_t)present[j]);
            }
        }
    }
    mv_context_destroy(cleanup);
    return 0;
}
