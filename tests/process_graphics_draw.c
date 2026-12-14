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
#include "malvado/platform.h"
#include "malvado/camera.h"
#include "malvado/process.h"
#include "malvado/process_graphics.h"
#include "../src/platform/render_internal.h"
#include <float.h>
#include "raylib.h"
#include "rlgl.h"
#include <assert.h>
#include <stdlib.h>

static int sample_canvas;

static Image read_style_pixels(void)
{
    mv_window_flush();
    if (!sample_canvas) return LoadImageFromScreen();
    /* Read the bound game framebuffer without ending the frame. Some checks
     * draw again after a sample to verify caller clip and scroll state. */
    assert(rlGetActiveFramebuffer() != 0);
    return (Image){rlReadScreenPixels(64, 64), 64, 64, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}

static MvStepResult step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)id;
    (void)user;
    return MV_STEP_YIELD;
}
static void pixel(int x, int y, int r, int g)
{
    mv_window_flush();
    Image image = LoadImageFromScreen();
    assert(image.data);
    Color color = GetImageColor(image, x * image.width / GetScreenWidth(), y * image.height / GetScreenHeight());
    UnloadImage(image);
    assert(color.r == r && color.g == g);
}
static Color pixel_color(int x, int y)
{
    Image image = read_style_pixels();
    assert(image.data);
    Color color = GetImageColor(image, sample_canvas ? x : x * image.width / GetScreenWidth(),
                                sample_canvas ? y : y * image.height / GetScreenHeight());
    UnloadImage(image);
    return color;
}
static void assert_rgb(Color actual, int r, int g, int b)
{
    assert(abs((int)actual.r - r) <= 4);
    assert(abs((int)actual.g - g) <= 4);
    assert(abs((int)actual.b - b) <= 4);
}
static void assert_red_text(int x, int y, int width, int height)
{
    Image image = read_style_pixels();
    assert(image.data);
    int sx = sample_canvas ? 1 : image.width / GetScreenWidth();
    int sy = sample_canvas ? 1 : image.height / GetScreenHeight();
    int found = 0;
    for (int py = y * sy; py < (y + height) * sy; ++py) {
        for (int px = x * sx; px < (x + width) * sx; ++px) {
            Color color = GetImageColor(image, px, py);
            assert(color.g == 0 && color.b == 0);
            if (color.r) found = 1;
        }
    }
    UnloadImage(image);
    assert(found);
}
static void released(void *data) { ++*(int *)data; }

static void command_checks(MvContext *ctx, MvProcessRef ref)
{
    MvColor red = {255,0,0,255}, green = {0,255,0,255}, black = {0,0,0,255};
    assert(mv_process_set_scale(ctx,ref,0) == MV_OK);
    assert(mv_process_set_position(ctx,ref,1e30,1e30) == MV_OK);
    assert(mv_process_draw_box(ctx,ref,10,10,20,20,1,red) == MV_OK);
    const uint8_t rgba[] = {0,255,0,255};
    MvImage *image = mv_image_from_rgba(1,1,rgba,sizeof(rgba));
    assert(image);
    MvImageRegion region = {0,0,1,1};
    MvImageTransform transform = {12,12,0,0,4,0};
    int releases = 0;
    assert(mv_process_draw_image_region_owned(ctx,ref,image,region,transform,&releases,NULL) == MV_INVALID_ARGUMENT);
    MvImageRegion bad = {0,0,2,1};
    assert(mv_process_draw_image_region_owned(ctx,ref,image,bad,transform,&releases,released) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_image_region_owned(ctx,ref,image,region,transform,&releases,released) == MV_OK);
    mv_image_destroy(image);
    assert(mv_process_draw_circle(ctx,ref,24,24,2,1,green) == MV_OK);
    char text[] = "Native";
    assert(mv_process_draw_text(ctx,ref,text,2,40,-1,green) == MV_OK);
    text[0] = 'X';
    size_t count;
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 4);
    assert(!mv_window_draw_process_commands(ctx,ref));
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(11,11,255,0);
    pixel(13,13,0,255);
    pixel(24,24,0,255);
    mv_window_draw_text("Native",2,50,10,green);
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    int lit = 0;
    for (int y = 0; y < 10; ++y) for (int x = 2; x < 38; ++x) {
        Color a = GetImageColor(screen,x*screen.width/GetScreenWidth(),(40+y)*screen.height/GetScreenHeight());
        Color b = GetImageColor(screen,x*screen.width/GetScreenWidth(),(50+y)*screen.height/GetScreenHeight());
        assert(a.r == b.r && a.g == b.g && a.b == b.b);
        if (a.g) lit = 1;
    }
    assert(lit);
    UnloadImage(screen);
    mv_window_end();
    assert(mv_process_tick(ctx) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_clip_begin(0,0,28,28));
    assert(mv_window_scroll_begin(-10,0));
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_window_scroll_end());
    assert(mv_window_clip_end());
    pixel(23,13,0,255);
    pixel(29,13,0,0);
    mv_window_end();
    assert(mv_process_signal(ctx,ref.id,MV_SIGNAL_SLEEP,0) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(13,13,0,0);
    mv_window_end();
    assert(mv_process_draw_clear(ctx,ref) == MV_OK && releases == 1);
    assert(mv_process_draw_clear(ctx,ref) == MV_OK && releases == 1);
    assert(mv_process_draw_count(ctx,ref,&count) == MV_OK && count == 0);
}

typedef struct {
    MvContext *ctx;
    MvProcessRef *refs;
    MvImage *queued;
    unsigned calls;
} Preparation;
static int prepare_graph(MvProcessRef ref, void *user)
{
    Preparation *state = user;
    assert(ref.id == state->refs[state->calls].id);
    ++state->calls;
    if (state->queued) {
        mv_image_destroy(state->queued);
        state->queued = NULL;
    }
    if (ref.id == state->refs[0].id) return 0;
    assert(mv_process_set_position(state->ctx,ref,40,40) == MV_OK);
    return 1;
}
static void preparation_checks(MvContext *ctx, MvProcessRef *refs)
{
    uint8_t rgba[] = {255,0,0,255};
    MvImage *queued = mv_image_from_rgba(1,1,rgba,sizeof(rgba));
    assert(queued);
    Preparation state = {ctx,refs,queued,0};
    assert(mv_process_draw_box(ctx,refs[0],4,4,2,2,1,(MvColor){255,0,0,255}) == MV_OK);
    assert(mv_debug_set(ctx, MV_DEBUG_PIVOTS, MV_DEBUG_PIVOTS) == MV_OK);
    assert(!malvado_window_draw_process_graphics(ctx,prepare_graph,&state) && !state.calls);
    mv_window_begin((MvColor){0,0,0,255});
    mv_image_draw(queued,50,50);
    assert(malvado_window_draw_process_graphics(ctx,prepare_graph,&state));
    assert(state.calls == 2 && !state.queued);
    pixel(4,4,255,0); /* Graph suppression must not hide stored commands. */
    pixel(20,20,0,0);
    pixel(40,40,YELLOW.r,YELLOW.g); /* The overlay uses the prepared transform. */
    pixel(39,39,0,255);
    pixel(50,50,255,0); /* Queued texture was flushed before callback release. */
    mv_window_end();
    assert(mv_debug_set(ctx, MV_DEBUG_PIVOTS, 0) == MV_OK);
    assert(mv_process_draw_clear(ctx,refs[0]) == MV_OK);
    assert(mv_process_set_position(ctx,refs[1],20,20) == MV_OK);
}

typedef struct { int clip, scroll, injected; } BrokenPreparation;
static int prepare_with_unrestored_scope(MvProcessRef ref, void *user)
{
    (void)ref;
    BrokenPreparation *state = user;
    if (state->injected) return 1;
    if (state->clip) assert(mv_window_clip_begin(0, 0, 32, 32));
    if (state->scroll) assert(mv_window_scroll_begin(3, 4));
    state->injected = 1;
    return 1;
}

static void render_scope_failure_checks(MvContext *ctx, MvProcessRef ref)
{
    MvCameraViewport region = {0, 0, 32, 32};
    assert(mv_process_region_set(ctx, ref, &region) == MV_OK);
    BrokenPreparation state = {.clip = 1};
    mv_window_begin((MvColor){0, 0, 0, 255});
    /* The prepare callback violates its contract by leaving a clip active.
     * There is no host clip to restore, so the renderer's result is observable. */
    assert(!malvado_window_draw_process_graphics(ctx, prepare_with_unrestored_scope, &state));
    assert(mv_window_clip_end());
    mv_window_end();

    state = (BrokenPreparation){.scroll = 1};
    mv_window_begin((MvColor){0, 0, 0, 255});
    /* Likewise, this deliberately leaves an unowned host scroll scope active. */
    assert(!malvado_window_draw_process_graphics(ctx, prepare_with_unrestored_scope, &state));
    assert(mv_window_scroll_end());
    mv_window_end();
    assert(mv_process_region_set(ctx, ref, NULL) == MV_OK);
}

static int has_color(Image screen, int x, int y, int w, int h, Color expected)
{
    int sx = screen.width / GetScreenWidth(), sy = screen.height / GetScreenHeight();
    for (int j = y * sy; j < (y + h) * sy; ++j) {
        for (int i = x * sx; i < (x + w) * sx; ++i) {
            Color c = GetImageColor(screen, i, j);
            if (c.r == expected.r && c.g == expected.g && c.b == expected.b) return 1;
        }
    }
    return 0;
}

static void debug_overlay_checks(void)
{
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    MvProcessRef sprite, asleep;
    MvProcessId id;
    assert(mv_process_spawn(ctx, 0, 0, step, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &sprite) == MV_OK);
    assert(mv_process_set_position(ctx, sprite, 30, 26) == MV_OK);
    assert(mv_process_set_angle(ctx, sprite, 90) == MV_OK);
    assert(mv_process_set_scale(ctx, sprite, 8) == MV_OK);
    const uint8_t rgba[] = {255, 0, 0, 255};
    MvImage *image = mv_image_from_rgba(1, 1, rgba, sizeof(rgba));
    assert(image);
    assert(mv_process_image_set(ctx, sprite, (MvImageGraphic){.image = image,
        .region = {0, 0, 1, 1}, .pivot_x = 0.25, .pivot_y = 0.25}) == MV_OK);
    mv_image_destroy(image);
    assert(mv_process_collider_clear(ctx, sprite) == MV_OK);
    assert(mv_process_spawn(ctx, 0, 0, step, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &asleep) == MV_OK);
    assert(mv_process_set_position(ctx, asleep, 10, 34) == MV_OK);
    MvCollisionShape collider = {.kind = MV_COLLISION_RECT, .width = 6, .height = 2, .offset_x = 2};
    assert(mv_process_collider_set(ctx, asleep, collider, (MvCollisionTransform){40, 36, 90, 2}) == MV_OK);
    assert(mv_process_signal(ctx, id, MV_SIGNAL_SLEEP, 0) == MV_OK);
    MvCameraRef main;
    MvCamera camera;
    MvCameraViewport viewport = {8, 8, 50, 48};
    assert(mv_camera_main(ctx, &main) == MV_OK);
    assert(mv_camera_init(&camera, 4, 3, &viewport));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);

    /* World obstacles: one visible rect, plus two worlds that pin the
     * overlay walk against its obstacle cap. */
    MvCollisionWorld *world = mv_collision_world_create();
    MvCollisionWorld *capped = mv_collision_world_create();
    MvCollisionWorld *open = mv_collision_world_create();
    assert(world && capped && open);
    size_t obstacle;
    assert(mv_collision_world_add_rect(world, (MvRect){4, 40, 6, 3}, &obstacle) && obstacle == 1);
    for (size_t i = 0; i < MV_DEBUG_WORLD_OBSTACLE_CAP; ++i)
        assert(mv_collision_world_add_rect(capped, (MvRect){1, 500 + (double)i, 1, 1}, &obstacle));
    assert(mv_collision_world_add_rect(capped, (MvRect){2, 56, 4, 4}, &obstacle));
    for (size_t i = 0; i < MV_DEBUG_WORLD_OBSTACLE_CAP - 1; ++i)
        assert(mv_collision_world_add_rect(open, (MvRect){1, 500 + (double)i, 1, 1}, &obstacle));
    assert(mv_collision_world_add_rect(open, (MvRect){20, 56, 4, 4}, &obstacle));

    uint32_t cases[] = {0, MV_DEBUG_COLLIDERS, MV_DEBUG_BOUNDS, MV_DEBUG_PIVOTS,
        MV_DEBUG_PROCESS_IDS, MV_DEBUG_FPS, MV_DEBUG_STATS, MV_DEBUG_ALL};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        uint32_t flags = cases[i];
        assert(mv_debug_set(ctx, MV_DEBUG_ALL, flags) == MV_OK);
        mv_window_begin((MvColor){0, 0, 0, 255});
        assert(mv_window_clip_begin(0, 0, 43, 64));
        assert(mv_window_scroll_begin(2, 1));
        assert(mv_window_draw_process_graphics(ctx));
        assert(mv_window_scroll_end());
        assert(mv_window_clip_end());
        assert(mv_window_draw_debug_hud(ctx));
        /* Explicit borrowed-frame world overlay: invalid input never draws,
         * a disabled layer returns 0, and the two projections match the
         * process renderer (window coordinates and the sprite camera). */
        assert(mv_window_draw_world(ctx, NULL, NULL) == 0);
        assert(mv_window_draw_world(NULL, world, NULL) == 0);
        MvProcessRef foreign = {0};
        assert(mv_window_draw_world(ctx, world, &foreign) == 0);
        assert(mv_window_draw_world(ctx, world, NULL) == !!(flags & MV_DEBUG_WORLD));
        assert(mv_window_draw_world(ctx, world, &sprite) == !!(flags & MV_DEBUG_WORLD));
        /* Queued outline drawing must be flushed before reading pixels. */
        mv_window_flush();
        Image screen = LoadImageFromScreen();
        assert(screen.data);
        assert(has_color(screen, 27, 33, 2, 2, (Color){255, 0, 0, 255}));
        assert(has_color(screen, 39, 43, 2, 3, MAGENTA) == !!(flags & MV_DEBUG_COLLIDERS));
        assert(!has_color(screen, 43, 37, 5, 15, MAGENTA));
        assert(has_color(screen, 26, 33, 1, 2, SKYBLUE) == !!(flags & MV_DEBUG_BOUNDS));
        assert(has_color(screen, 32, 27, 1, 2, YELLOW) == !!(flags & MV_DEBUG_PIVOTS));
        assert(has_color(screen, 17, 43, 21, 10, LIME) == !!(flags & MV_DEBUG_PROCESS_IDS));
        assert(has_color(screen, 4, 40, 2, 1, ORANGE) == !!(flags & MV_DEBUG_WORLD));
        assert(has_color(screen, 8, 45, 2, 1, ORANGE) == !!(flags & MV_DEBUG_WORLD));
        if (flags & MV_DEBUG_STATS)
            assert(has_color(screen, 4, 4, 38, 22, WHITE));
        if (!(flags & (MV_DEBUG_FPS | MV_DEBUG_STATS)))
            assert(!has_color(screen, 4, 4, 38, 22, WHITE));
        UnloadImage(screen);
        mv_window_end();
    }
    /* Obstacle cap: the walk stops at MV_DEBUG_WORLD_OBSTACLE_CAP obstacles,
     * so an on-screen obstacle stored past the cap stays undrawn. */
    assert(mv_debug_set(ctx, MV_DEBUG_WORLD, MV_DEBUG_WORLD) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_world(ctx, capped, NULL) == 1);
    assert(mv_window_draw_world(ctx, open, NULL) == 1);
    mv_window_flush();
    Image capped_screen = LoadImageFromScreen();
    assert(capped_screen.data);
    assert(!has_color(capped_screen, 2, 56, 6, 1, ORANGE));
    assert(has_color(capped_screen, 20, 56, 2, 1, ORANGE));
    UnloadImage(capped_screen);
    mv_window_end();
    mv_collision_world_destroy(capped);
    mv_collision_world_destroy(open);
    mv_collision_world_destroy(world);
    MvDiagnosticSnapshot stats = {.size = sizeof(stats), .version = 1};
    assert(mv_diagnostic_snapshot(ctx, &stats) == MV_OK && stats.actual_ticks == 1);
    mv_context_destroy(ctx);
}

static void process_visual_draw_checks(void)
{
    MvContext *ctx = mv_context_create(60, 2);
    assert(ctx);
    MvProcessId id;
    MvProcessRef ref;
    assert(mv_process_spawn(ctx, 0, 0, step, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    assert(mv_process_set_position(ctx, ref, 12, 12) == MV_OK);
    MvGraphic graphic = {.color = {200, 100, 50, 128}};
    assert(mv_graphic_rect(8, 8, 0, &graphic.shape));
    assert(mv_process_graphic_set(ctx, ref, graphic) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){128, 255, 128, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    MvProcessRef ordinary;
    MvProcessId ordinary_id;
    assert(mv_process_spawn(ctx, 0, 1, step, NULL, NULL, &ordinary_id) == MV_OK);
    assert(mv_process_ref_create(ctx, ordinary_id, &ordinary) == MV_OK);
    assert(mv_process_set_position(ctx, ordinary, 36, 12) == MV_OK);
    assert(mv_process_graphic_set(ctx, ordinary,
        (MvGraphic){.shape = graphic.shape, .color = {0, 255, 0, 255}}) == MV_OK);
    const int expected[][3] = {{55, 85, 96}, {65, 105, 126}, {34, 67, 93}};
    for (int blend = MV_BLEND_ALPHA; blend <= MV_BLEND_MULTIPLY; ++blend) {
        assert(mv_process_set_blend(ctx, ref, (MvBlend)blend) == MV_OK);
        if (blend == MV_BLEND_MULTIPLY && rlGetVersion() == RL_OPENGL_33) {
            malvado_test_multiply_shader_failure(1);
            mv_window_begin((MvColor){40, 80, 120, 255});
            assert(mv_window_clip_begin(0, 0, 60, 60));
            assert(mv_window_scroll_begin(2, 1));
            assert(!mv_window_draw_process_graphics(ctx));
            assert(malvado_test_multiply_shader_attempts() == 1);
            assert(malvado_test_multiply_shader_fallback());
            assert(!mv_window_open(64, 64, "Rejected while ready"));
            assert(!mv_window_draw_process_graphics(ctx));
            assert(malvado_test_multiply_shader_attempts() == 1);
            assert(malvado_test_multiply_shader_unloads() == 0);
            assert(mv_window_draw_box(50, 50, 16, 8, 1, (MvColor){0, 0, 255, 255}));
            assert(mv_window_scroll_end());
            assert(mv_window_clip_end());
            assert_rgb(pixel_color(10, 11), 40, 80, 120);
            assert_rgb(pixel_color(34, 11), 0, 255, 0);
            assert_rgb(pixel_color(48, 49), 0, 0, 255);
            assert_rgb(pixel_color(61, 50), 40, 80, 120);
            MvBlend saved_blend;
            MvColor saved_tint;
            double saved_alpha;
            int present;
            assert(mv_process_blend(ctx, ref, &saved_blend) == MV_OK &&
                   saved_blend == MV_BLEND_MULTIPLY);
            assert(mv_process_alpha(ctx, ref, &saved_alpha) == MV_OK && saved_alpha == .5);
            assert(mv_process_tint(ctx, ref, &saved_tint) == MV_OK && saved_tint.r == 128 &&
                   saved_tint.g == 255 && saved_tint.b == 128 && saved_tint.a == 255);
            assert(mv_process_graphic_get(ctx, ref, &graphic, &present) == MV_OK && present &&
                   graphic.color.r == 200);
            mv_window_end();
            mv_window_close();
            malvado_test_multiply_shader_failure(0);
            if (sample_canvas) {
                const MvWindowOptions window = {128, 128, "Canvas shader recovery", MV_WINDOW_MODE_WINDOWED};
                const MvGameResolution game = {64, 64, MV_SCALE_INTEGER};
                assert(mv_window_open_game(&window, &game));
            } else {
                assert(mv_window_open(64, 64, "Multiply shader recovery"));
            }
            mv_window_begin((MvColor){40, 80, 120, 255});
            assert(mv_window_draw_process_graphics(ctx));
            assert(malvado_test_multiply_shader_attempts() == 1);
            Color recovered = pixel_color(12, 12);
            assert_rgb(recovered, expected[MV_BLEND_MULTIPLY][0],
                       expected[MV_BLEND_MULTIPLY][1], expected[MV_BLEND_MULTIPLY][2]);
            Color recovered_alpha = pixel_color(36, 12);
            assert_rgb(recovered_alpha, 0, 255, 0);
            mv_window_end();
            continue;
        }
        mv_window_begin((MvColor){40, 80, 120, 255});
        assert(mv_window_draw_process_graphics(ctx));
        assert_rgb(pixel_color(12, 12), expected[blend][0], expected[blend][1], expected[blend][2]);
        mv_window_end();
    }
    assert(mv_process_signal(ctx, id, MV_SIGNAL_FREEZE, 0) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 128, 255, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 1) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_ADD) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(12, 12), 140, 105, 145); /* Frozen process uses live style. */
    mv_window_end();
    assert(mv_process_signal(ctx, id, MV_SIGNAL_SLEEP, 0) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(12, 12), 40, 80, 120);
    mv_window_end();
    assert(mv_process_signal(ctx, id, MV_SIGNAL_WAKEUP, 0) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){128, 255, 128, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    MvGraphic boundary = graphic;
    boundary.color = (MvColor){255, 255, 255, 1};
    assert(mv_process_graphic_set(ctx, ref, boundary) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 255, 255, 128}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_ALPHA) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(12, 12), 0, 0, 0); /* Combined alpha rounds to zero. */
    mv_window_end();
    assert(mv_process_graphic_set(ctx, ref, graphic) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){128, 255, 128, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 0) == MV_OK);
    for (int blend = MV_BLEND_ALPHA; blend <= MV_BLEND_MULTIPLY; ++blend) {
        assert(mv_process_set_blend(ctx, ref, (MvBlend)blend) == MV_OK);
        mv_window_begin((MvColor){40, 80, 120, 255});
        assert(mv_window_draw_process_graphics(ctx));
        assert_rgb(pixel_color(12, 12), 40, 80, 120);
        mv_window_end();
    }
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_MULTIPLY) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_clip_begin(8, 8, 25, 25));
    assert(mv_window_scroll_begin(2, 1));
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(10, 11), expected[MV_BLEND_MULTIPLY][0],
               expected[MV_BLEND_MULTIPLY][1], expected[MV_BLEND_MULTIPLY][2]);
    assert(mv_window_draw_box(50, 50, 2, 2, 1, (MvColor){255, 0, 0, 255}));
    assert_rgb(pixel_color(50, 50), 40, 80, 120); /* Caller scopes were restored. */
    assert(mv_window_scroll_end());
    assert(mv_window_clip_end());
    assert(mv_window_draw_box(50, 50, 2, 2, 1, (MvColor){255, 0, 0, 255}));
    assert_rgb(pixel_color(50, 50), 255, 0, 0); /* Blend state returned to default. */
    mv_window_end();
    /* The direct retained-command entry point applies the same visual scope. */
    assert(mv_process_draw_box(ctx, ref, 12, 12, 8, 8, 1,
                               (MvColor){200, 100, 50, 128}) == MV_OK);
    for (int blend = MV_BLEND_ALPHA; blend <= MV_BLEND_MULTIPLY; ++blend) {
        assert(mv_process_set_blend(ctx, ref, (MvBlend)blend) == MV_OK);
        mv_window_begin((MvColor){40, 80, 120, 255});
        assert(mv_window_draw_process_commands(ctx, ref));
        assert_rgb(pixel_color(12, 12), expected[blend][0], expected[blend][1], expected[blend][2]);
        mv_window_end();
    }
    assert(mv_process_draw_clear(ctx, ref) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 0, 0, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 1) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_ALPHA) == MV_OK);
    assert(mv_process_draw_text(ctx, ref, "STYLE", 4, 40, 12,
                                (MvColor){255, 255, 255, 255}) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_commands(ctx, ref));
    assert_red_text(4, 40, 40, 14);
    mv_window_end();
    assert(mv_process_draw_clear(ctx, ref) == MV_OK);
    const uint8_t texels[] = {240, 20, 70, 0, 200, 100, 50, 128};
    MvImage *image = mv_image_from_rgba(2, 1, texels, sizeof(texels));
    assert(image);
    assert(mv_process_image_set(ctx, ref, (MvImageGraphic){.image = image,
        .region = {0, 0, 2, 1}, .pivot_x = 0, .pivot_y = 0}) == MV_OK);
    mv_image_destroy(image);
    assert(mv_process_set_position(ctx, ref, 20, 20) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 255, 255, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 1) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_MULTIPLY) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(20, 20), 40, 80, 120); /* Transparent texel is a no-op. */
    assert_rgb(pixel_color(21, 20), 36, 56, 72);
    mv_window_end();
    assert(mv_process_set_alpha(ctx, ref, 0) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert_rgb(pixel_color(21, 20), 40, 80, 120);
    mv_window_end();
    const uint8_t command_pixel[] = {200, 100, 50, 128};
    image = mv_image_from_rgba(1, 1, command_pixel, sizeof(command_pixel));
    assert(image);
    assert(mv_process_draw_image_region(ctx, ref, image, (MvImageRegion){0, 0, 1, 1},
        (MvImageTransform){30, 30, 0, 0, 4, 0}) == MV_OK);
    mv_image_destroy(image);
    assert(mv_process_set_tint(ctx, ref, (MvColor){128, 255, 128, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 1) == MV_OK);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_commands(ctx, ref));
    assert_rgb(pixel_color(31, 31), 28, 56, 66);
    mv_window_end();
    assert(mv_process_draw_clear(ctx, ref) == MV_OK);
    mv_context_destroy(ctx);
}

int main(void)
{
    MvContext *empty = mv_context_create(60, 4);
    MvContext *process_only = mv_process_context_create(60, 4);
    MvContext *selected_graphics = mv_process_graphics_context_create(60, 4);
    assert(empty && process_only && selected_graphics);
    assert(mv_window_open(64, 64, "Native process graphics"));
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_graphics(empty));
    assert(!mv_window_draw_process_graphics(process_only));
    assert(!mv_window_draw_process_graphics(selected_graphics));
    mv_window_end();
    mv_context_destroy(empty);
    mv_context_destroy(process_only);
    mv_context_destroy(selected_graphics);
    mv_window_close();
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    MvProcessRef refs[2];
    MvGraphic graphic = {.color = {255, 0, 0, 255}};
    assert(mv_graphic_rect(10, 4, 0, &graphic.shape));
    for (unsigned i = 0; i < 2; ++i) {
        MvProcessId id;
        assert(mv_process_spawn(ctx, 0, 100 - i, step, NULL, NULL, &id) == MV_OK);
        assert(mv_process_ref_create(ctx, id, &refs[i]) == MV_OK);
        assert(mv_process_set_position(ctx, refs[i], 20, 20) == MV_OK);
        graphic.color = i ? (MvColor){0, 255, 0, 255} : (MvColor){255, 0, 0, 255};
        assert(mv_process_graphic_set(ctx, refs[i], graphic) == MV_OK);
    }
    assert(!mv_window_draw_process_graphics(ctx));
    assert(mv_window_open(64, 64, "Native process graphics"));
    preparation_checks(ctx,refs);
    MvColor black = {0, 0, 0, 255};
    MvColor ink = {255, 255, 0, 255};
    assert(mv_process_draw_line(ctx, refs[0], 10, 20, 30, 20, 1, ink) == MV_OK);
    mv_window_begin(black);
    assert(!mv_window_draw_process_graphics(NULL));
    assert(mv_window_draw_process_graphics(ctx));
    pixel(20, 20, 0, 255);
    pixel(12, 20, 255, 255);
    mv_window_end();
    assert(mv_process_set_z(ctx, refs[0], 1) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(20, 20, 255, 255);
    mv_window_end();
    assert(mv_process_draw_clear(ctx, refs[0]) == MV_OK);
    assert(mv_process_set_angle(ctx, refs[0], 90) == MV_OK);
    assert(mv_process_set_scale(ctx, refs[0], 2) == MV_OK);
    assert(mv_process_signal(ctx, refs[0].id, MV_SIGNAL_FREEZE, 0) == MV_OK);
    assert(mv_process_signal(ctx, refs[1].id, MV_SIGNAL_SLEEP, 0) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(20, 27, 255, 0);
    pixel(27, 20, 0, 0);
    mv_window_end();
    assert(mv_process_set_scale(ctx, refs[0], 0) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(20, 20, 0, 0);
    mv_window_end();
    assert(mv_process_set_scale(ctx, refs[0], 1) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_clip_begin(0, 0, 10, 10));
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_window_clip_end());
    pixel(20, 20, 0, 0);
    assert(mv_window_scroll_begin(-20, -20));
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_window_scroll_end());
    pixel(40, 40, 255, 0);
    mv_window_end();
    MvCameraRef main;
    MvCamera camera;
    assert(mv_camera_main(ctx, &main) == MV_OK);
    assert(mv_camera_init(&camera, FLT_MAX / 64, 0, NULL));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, refs[0], (double)(FLT_MAX / 16) + FLT_MAX / 64, 20) == MV_OK);
    assert(mv_process_draw_box(ctx, refs[0], 10, 10, 4, 4, 1, (MvColor){255, 0, 0, 255}) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_scroll_begin(FLT_MAX / 16, 0));
    /* Camera and host scroll inputs are individually within the public limit,
     * but their projected command translation is not representable by scroll. */
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_window_scroll_end());
    pixel(0, 20, 0, 0);
    mv_window_end();
    size_t oversized_view_commands;
    assert(mv_process_draw_count(ctx, refs[0], &oversized_view_commands) == MV_OK &&
           oversized_view_commands == 1);
    assert(mv_process_draw_clear(ctx, refs[0]) == MV_OK);
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, refs[0], 20, 20) == MV_OK);
    /* A resolved but empty view is an ordinary skip, not a scope failure. */
    MvCameraViewport empty_region = {100, 100, 8, 8};
    assert(mv_process_region_set(ctx, refs[0], &empty_region) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_end();
    assert(mv_process_region_set(ctx, refs[0], NULL) == MV_OK);
    render_scope_failure_checks(ctx, refs[0]);
    assert(mv_process_graphic_clear(ctx, refs[0]) == MV_OK);
    mv_window_begin(black);
    assert(mv_window_draw_process_graphics(ctx));
    pixel(20, 20, 0, 0);
    mv_window_end();
    assert(!mv_window_draw_process_graphics(ctx));
    command_checks(ctx, refs[0]);
    mv_context_destroy(ctx);
    debug_overlay_checks();
    process_visual_draw_checks();
    mv_window_close();
#ifdef MALVADO_TEST_VIRTUAL_RESOLUTION
    const MvWindowOptions window = {128, 128, "Native process graphics on a canvas", MV_WINDOW_MODE_WINDOWED};
    const MvGameResolution game = {64, 64, MV_SCALE_INTEGER};
    assert(mv_window_open_game(&window, &game));
    sample_canvas = 1;
    process_visual_draw_checks();
    mv_window_close();
#endif
    return 0;
}
