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
#include <assert.h>
#include <float.h>
#include "raylib.h"
#include "malvado/camera.h"
#include "malvado/graphic.h"
#include "malvado/platform.h"

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static Image render(MvContext *ctx)
{
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_process_graphics(ctx));
    Image image = LoadImageFromScreen();
    assert(image.data);
    mv_window_end();
    return image;
}

static int black(Color color)
{
    return color.r < 10 && color.g < 10 && color.b < 10;
}

static int green(Color color)
{
    return color.r < 10 && color.g > 240 && color.b < 10;
}

static int stroke_pixels(Image image, int y, Color color)
{
    int count = 0;
    for (int x = 98; x <= 102; ++x) {
        Color actual = GetImageColor(image, x, y);
        count += actual.r == color.r && actual.g == color.g && actual.b == color.b;
    }
    return count;
}

int main(void)
{
    assert(mv_window_open(160, 120, "Camera zoom precision"));
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    MvProcessId id;
    MvProcessRef world;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &world) == MV_OK);
    MvCameraRef main;
    MvCamera camera;
    assert(mv_camera_main(ctx, &main) == MV_OK);

    /* Rebase before float submission: absolute world and camera values both
     * lose the 32-unit delta if narrowed independently. */
    const double origin = 1073741824.0; /* 2^30 */
    const double world_x = origin + 32, world_y = origin + 32;
    assert(mv_camera_init(&camera, origin, origin, NULL));
    assert(mv_camera_set_zoom(&camera, 2));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, world, world_x, world_y) == MV_OK);
    MvGraphic graph = {.color = {0, 0, 255, 255}};
    assert(mv_graphic_rect(8, 8, 0, &graph.shape));
    assert(mv_process_graphic_set(ctx, world, graph) == MV_OK);
    assert(mv_process_draw_box(ctx, world, (int)origin + 40, (int)origin + 32,
                               4, 4, 1, (MvColor){0, 255, 0, 255}) == MV_OK);
    assert(mv_process_draw_triangle(ctx, world,
        (int)origin + 48, (int)origin + 32,
        (int)origin + 56, (int)origin + 32,
        (int)origin + 52, (int)origin + 40, 1, 1,
        (MvColor){0, 255, 255, 255}) == MV_OK);
    MvImage *image_asset = NULL;
    assert(mv_image_create(4, 4, (MvColor){255, 0, 0, 255}, &image_asset) == MV_OK);
    assert(mv_process_draw_image_region(ctx, world, image_asset,
        (MvImageRegion){0, 0, 4, 4},
        (MvImageTransform){.x = DBL_MAX, .y = 0, .scale = 1}) == MV_INVALID_ARGUMENT);
    assert(mv_process_draw_image_region(ctx, world, image_asset, (MvImageRegion){0, 0, 4, 4},
        (MvImageTransform){.x = origin + 64, .y = origin + 32, .scale = 1}) == MV_OK);
    assert(mv_debug_set(ctx, MV_DEBUG_PIVOTS, MV_DEBUG_PIVOTS) == MV_OK);
    double screen_x = 0, screen_y = 0;
    assert(mv_camera_to_screen(&camera, world_x, world_y, &screen_x, &screen_y));
    assert(screen_x == 64 && screen_y == 64);
    Image image = render(ctx);
    Color pivot = GetImageColor(image, 64, 64);
    Color sprite = GetImageColor(image, 60, 60);
    Color command = GetImageColor(image, 82, 66);
    Color mesh = GetImageColor(image, 104, 70);
    Color legacy_image = GetImageColor(image, 130, 66);
    assert(pivot.r > 240 && pivot.g > 240 && pivot.b < 10);
    assert(sprite.b > 240 && sprite.r < 10 && sprite.g < 10);
    assert(green(command));
    assert(mesh.g > 240 && mesh.b > 240 && mesh.r < 10);
    assert(legacy_image.r > 240 && legacy_image.g < 10 && legacy_image.b < 10);
    UnloadImage(image);
    assert(mv_debug_set(ctx, MV_DEBUG_PIVOTS, 0) == MV_OK);
    assert(mv_process_draw_clear(ctx, world) == MV_OK);
    mv_image_destroy(image_asset);

    /* A non-unit view must not project world zero before rebasing. That
     * projection is out of range here, while the camera-origin graph is valid. */
    const double distant_camera = (double)FLT_MAX / 128;
    MvCameraViewport distant_view = {40, 30, 80, 60};
    assert(mv_camera_init(&camera, distant_camera, distant_camera, &distant_view));
    assert(mv_camera_set_zoom(&camera, 1024));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, world, distant_camera, distant_camera) == MV_OK);
    assert(mv_graphic_rect(8, 8, 0, &graph.shape));
    assert(mv_process_graphic_set(ctx, world, graph) == MV_OK);
    image = render(ctx);
    Color distant_graph = GetImageColor(image, 40, 30);
    assert(distant_graph.b > 240 && distant_graph.r < 10 && distant_graph.g < 10);
    UnloadImage(image);

    /* Keep a fractional scroll separate from a large camera origin. The
     * projected center must agree with the shared camera projection API. */
    const double large_origin = 4503599627370496.0; /* 2^52 */
    assert(mv_camera_init(&camera, large_origin, large_origin, NULL));
    assert(mv_camera_set_zoom(&camera, 16));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, world, large_origin + 2, large_origin + 2) == MV_OK);
    assert(mv_process_scroll_set(ctx, world, .25f, .25f) == MV_OK);
    assert(mv_graphic_rect(1, 1, 0, &graph.shape));
    assert(mv_process_graphic_set(ctx, world, graph) == MV_OK);
    double expected_x = 0, expected_y = 0;
    assert(mv_camera_project(&camera, large_origin + 2, large_origin + 2, .25, .25,
                             &expected_x, &expected_y));
    assert(expected_x == 28 && expected_y == 28);
    image = render(ctx);
    Color scroll_pixel = GetImageColor(image, 22, 28);
    Color outside_pixel = GetImageColor(image, 38, 28);
    assert(scroll_pixel.b > 240 && scroll_pixel.r < 10 && scroll_pixel.g < 10);
    assert(black(outside_pixel));
    UnloadImage(image);
    assert(mv_process_scroll_set(ctx, world, 0, 0) == MV_OK);

    /* A large local scroll also needs a world rebase before float submission.
     * C=0, S=2^30 and W=S+32 at zoom 2 must land at x=64. */
    const double large_scroll = 1073741824.0; /* 2^30 */
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_set_zoom(&camera, 2));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, world, large_scroll + 32, 32) == MV_OK);
    assert(mv_process_scroll_set(ctx, world, (float)large_scroll, 0) == MV_OK);
    assert(mv_graphic_rect(8, 8, 0, &graph.shape));
    assert(mv_process_graphic_set(ctx, world, graph) == MV_OK);
    image = render(ctx);
    Color large_scroll_pixel = GetImageColor(image, 64, 64);
    assert(large_scroll_pixel.b > 240 && large_scroll_pixel.r < 10 &&
           large_scroll_pixel.g < 10);
    UnloadImage(image);
    assert(mv_process_scroll_set(ctx, world, 0, 0) == MV_OK);

    /* Reject projected extents before matrix/float submission. A fixed UI
     * neighbor must still draw and the process pass must restore its scopes. */
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_set_zoom(&camera, 1024));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_set_position(ctx, world, 0, 0) == MV_OK);
    assert(mv_process_set_angle(ctx, world, 30) == MV_OK);
    assert(mv_graphic_rect(FLT_MAX / 16, 8, 0, &graph.shape));
    assert(mv_process_graphic_set(ctx, world, graph) == MV_OK);
    MvProcessRef neighbor;
    assert(mv_process_spawn(ctx, 0, 1, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &neighbor) == MV_OK);
    MvGraphic ui = {.color = {0, 255, 0, 255}};
    assert(mv_graphic_rect(8, 8, 0, &ui.shape));
    assert(mv_process_set_position(ctx, neighbor, 20, 20) == MV_OK);
    assert(mv_process_graphic_set(ctx, neighbor, ui) == MV_OK);
    MvCameraRef screen = {0};
    assert(mv_process_camera_set(ctx, neighbor, &screen) == MV_OK);
    image = render(ctx);
    assert(green(GetImageColor(image, 20, 20)));
    assert(black(GetImageColor(image, 60, 60)));
    UnloadImage(image);

    /* Basic retained circle outlines and circular collider diagnostics use
     * triangle rings at non-unit zoom, so their one-world-unit stroke scales. */
    assert(mv_process_graphic_clear(ctx, world) == MV_OK);
    assert(mv_process_set_angle(ctx, world, 0) == MV_OK);
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_set_zoom(&camera, 2));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    assert(mv_process_draw_circle(ctx, world, 40, 40, 10, 0,
                                  (MvColor){0, 255, 0, 255}) == MV_OK);
    image = render(ctx);
    assert(stroke_pixels(image, 80, (Color){0, 255, 0, 255}) >= 2);
    assert(black(GetImageColor(image, 80, 80)));
    assert(black(GetImageColor(image, 104, 80)));
    UnloadImage(image);
    assert(mv_process_draw_clear(ctx, world) == MV_OK);

    /* A process ID label begins five world units from its process origin.
     * The origin is outside the left edge, but the label anchor is visible. */
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_set_zoom(&camera, 2));
    assert(mv_camera_put(ctx, main, camera) == MV_OK);
    MvProcessRef edge_process;
    assert(mv_process_spawn(ctx, 0, 2, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &edge_process) == MV_OK);
    assert(mv_process_set_position(ctx, edge_process, -3, 20) == MV_OK);
    assert(mv_debug_set(ctx, MV_DEBUG_PROCESS_IDS, MV_DEBUG_PROCESS_IDS) == MV_OK);
    image = render(ctx);
    int label_pixels = 0;
    for (int y = 45; y < 62; ++y)
        for (int x = 0; x < 30; ++x) {
            Color actual = GetImageColor(image, x, y);
            label_pixels += actual.g > 100 && actual.r < 10 && actual.b < 100;
        }
    assert(label_pixels > 0);
    UnloadImage(image);
    assert(mv_debug_set(ctx, MV_DEBUG_PROCESS_IDS, 0) == MV_OK);

    MvCollisionShape circle;
    assert(mv_graphic_circle(10, &circle));
    assert(mv_process_set_position(ctx, world, 40, 40) == MV_OK);
    assert(mv_process_collider_bind(ctx, world, &circle) == MV_OK);
    assert(mv_debug_set(ctx, MV_DEBUG_COLLIDERS, MV_DEBUG_COLLIDERS) == MV_OK);
    image = render(ctx);
    assert(stroke_pixels(image, 80, (Color){255, 0, 255, 255}) >= 2);
    assert(black(GetImageColor(image, 80, 80)));
    assert(black(GetImageColor(image, 104, 80)));
    UnloadImage(image);
    assert(mv_debug_set(ctx, MV_DEBUG_COLLIDERS, 0) == MV_OK);

    mv_context_destroy(ctx);
    mv_window_close();
    return 0;
}
