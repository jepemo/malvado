/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | (_| | |_| |
 * |_||_||_\_||_|_| \_/ \_||_|\____|\___/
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
#include <stdio.h>
#include "malvado/platform.h"
#include "malvado/camera.h"
#include "render_internal.h"
#include "presentation_internal.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "raylib.h"
#include "rlgl.h"

static Image
read_drawable(void)
{
    Image image = {.mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    glfwGetFramebufferSize(glfwGetCurrentContext(), &image.width, &image.height);
    assert(image.width > 0 && image.height > 0);
    mv_window_flush();
    image.data = rlReadScreenPixels(image.width, image.height);
    assert(image.data);
    return image;
}

static int
matches(Color pixel, int r, int g, int b, int tolerance)
{
    return fabs(pixel.r - (double)r) <= tolerance && fabs(pixel.g - (double)g) <= tolerance &&
           fabs(pixel.b - (double)b) <= tolerance;
}

static void
wait_for_window_size(int expected_width, int expected_height, const char *label)
{
    GLFWwindow *window = glfwGetCurrentContext();
    assert(window);
    const double deadline = glfwGetTime() + 5.0;
    int ww = 0, wh = 0, fw = 0, fh = 0, sw = 0, sh = 0, rw = 0, rh = 0;
    do {
        glfwPollEvents();
        glfwGetWindowSize(window, &ww, &wh);
        glfwGetFramebufferSize(window, &fw, &fh);
        sw = GetScreenWidth();
        sh = GetScreenHeight();
        rw = GetRenderWidth();
        rh = GetRenderHeight();
        if (ww == expected_width && wh == expected_height && sw == expected_width &&
            sh == expected_height && fw > 0 && fh > 0 && fw == rw && fh == rh)
            return;
        glfwWaitEventsTimeout(0.01);
    } while (glfwGetTime() < deadline);
    fprintf(stderr,
            "%s resize timed out: GLFW window=%dx%d framebuffer=%dx%d, "
            "raylib screen=%dx%d render=%dx%d, expected window/screen=%dx%d\n",
            label, ww, wh, fw, fh, sw, sh, rw, rh, expected_width, expected_height);
    assert(!"window resize did not synchronize");
}

static void
check_hud(MvContext *ctx)
{
    assert(mv_window_set_size(320, 240));
    wait_for_window_size(320, 240, "HUD");
    /* Swap once after resize before sampling the back buffer. Under Xvfb,
     * the first read after resizing a newly opened HiDPI window was black. */
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_window_end();
    assert(mv_debug_set(ctx, MV_DEBUG_STATS, MV_DEBUG_STATS) == MV_OK);
    const MvColor fade = {12, 34, 56, 255};
    mv_window_begin((MvColor){0, 100, 0, 255});
    assert(mv_window_draw_fade(fade));
    assert(mv_window_draw_debug_hud(ctx));
    DrawRectangle(156, 116, 8, 8, MAGENTA);
    malvado_window_present();
    Image hud = read_drawable();
    assert(matches(GetImageColor(hud, hud.width / 2, hud.height / 2), 255, 0, 255, 0));
    assert(matches(GetImageColor(hud, hud.width / 3, hud.height / 2), 12, 34, 56, 0));
    assert(matches(GetImageColor(hud, hud.width - 1, 0), 0, 0, 0, 0));
    assert(matches(GetImageColor(hud, hud.width / 2, hud.height - 1), 0, 0, 0, 0));
    mv_window_end();

    mv_window_begin((MvColor){0, 100, 0, 255});
    assert(mv_window_draw_fade(fade));
    malvado_window_present();
    const char *line = "Ticks: 0  Live: 0";
    DrawText(line, 4, 4, 10, WHITE);
    Image expected = read_drawable();
    assert(hud.width == expected.width && hud.height == expected.height);
    int white = 0;
    int text_right = (4 + MeasureText(line, 10) + 2) * hud.width / 320;
    for (int y = 0; y < 16 * hud.height / 240; ++y) {
        for (int x = 0; x < text_right; ++x) {
            Color pixel = GetImageColor(expected, x, y);
            white += matches(pixel, 255, 255, 255, 0);
            assert(matches(GetImageColor(hud, x, y), pixel.r, pixel.g, pixel.b, 0));
        }
    }
    assert(white > 0);
    UnloadImage(expected);
    UnloadImage(hud);
    mv_window_end();
}

static MvStepResult
keep_process(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)id;
    (void)user;
    return MV_STEP_YIELD;
}

static void
add_blend(MvContext *ctx, int z, MvBlend blend, MvColor color)
{
    MvProcessId id;
    MvProcessRef ref;
    MvGraphic graphic = {.color = color};
    assert(mv_process_spawn(ctx, 0, z, keep_process, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    assert(mv_graphic_rect(128, 128, 0, &graphic.shape));
    assert(mv_process_set_position(ctx, ref, 256, 192) == MV_OK);
    assert(mv_process_graphic_set(ctx, ref, graphic) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, blend) == MV_OK);
}

static MvCameraRef
add_camera_target(MvContext *ctx)
{
    MvCamera value;
    MvCameraRef camera;
    assert(mv_camera_init(&value, 0, 0, NULL));
    assert(mv_camera_set_zoom(&value, 2));
    assert(mv_camera_create(ctx, value, &camera) == MV_OK);
    MvProcessId id;
    MvProcessRef target;
    MvGraphic graphic = {.color = {0, 255, 0, 255}};
    assert(mv_process_spawn(ctx, 0, -1, keep_process, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &target) == MV_OK);
    assert(mv_graphic_rect(32, 32, 0, &graphic.shape));
    assert(mv_process_set_position(ctx, target, 64, 48) == MV_OK);
    assert(mv_process_graphic_set(ctx, target, graphic) == MV_OK);
    assert(mv_process_camera_set(ctx, target, &camera) == MV_OK);
    return camera;
}

static void
check_fit_frame(MvContext *ctx, MvCameraRef picking_camera, int downscale, int check_cursor)
{
    GLFWwindow *window = glfwGetCurrentContext();
    int ww, wh;
    glfwGetWindowSize(window, &ww, &wh);
    mv_window_begin((MvColor){40, 80, 120, 255});
    assert(mv_window_draw_process_graphics(ctx));
    malvado_window_present();
    Image screen = read_drawable();
    int fw = screen.width, fh = screen.height;
    int left = 0, right = fw - 1, top = 0, bottom = fh - 1;
    while (left < fw && matches(GetImageColor(screen, left, fh / 5), 0, 0, 0, 0)) ++left;
    while (right > left && matches(GetImageColor(screen, right, fh / 5), 0, 0, 0, 0)) --right;
    while (top < fh && matches(GetImageColor(screen, fw / 2, top), 0, 0, 0, 0)) ++top;
    while (bottom > top && matches(GetImageColor(screen, fw / 2, bottom), 0, 0, 0, 0)) --bottom;
    int width = right - left + 1, height = bottom - top + 1;
    assert(width > 0 && height > 0 && (width == fw || height == fh));
    assert(fabs(width - height * (512.0 / 384.0)) < 1.34);
    assert(left == (fw - width) / 2 && top == (fh - height) / 2);
    if (downscale) assert(width < 512 && height < 384);
    assert(matches(GetImageColor(screen, fw / 2, fh / 2), 84, 96, 140, 2));
    double x = (left + width * .25) * ww / fw + .25;
    double y = (top + height * .25) * wh / fh + .25;
    int warp = check_cursor && glfwGetPlatform() != GLFW_PLATFORM_WAYLAND &&
               glfwGetWindowAttrib(window, GLFW_FOCUSED);
    if (warp) {
        glfwSetCursorPos(window, x, y);
        glfwPollEvents();
        glfwGetCursorPos(window, &x, &y);
    } else if (check_cursor) {
        puts("Live cursor warp unavailable. Check explicit coordinates against the drawable.");
    }
    double px = x * fw / ww, py = y * fh / wh;
    double gx, gy;
    assert(warp ? mv_mouse_game_position(&gx, &gy) : mv_window_to_game(x, y, &gx, &gy));
    assert(fabs(gx - (px - left) * 512 / width) < 1e-8);
    assert(fabs(gy - (py - top) * 384 / height) < 1e-8);
    assert(matches(GetImageColor(screen, (int)px, (int)py), 0, 255, 0, 0));

    /* The sampled green target is rendered by this same registered zoomed
     * camera. Presentation conversion precedes camera conversion every time. */
    MvCamera camera;
    assert(mv_camera_get(ctx, picking_camera, &camera) == MV_OK);
    double zoom = 0;
    assert(mv_camera_zoom(&camera, &zoom) && zoom == 2);
    double before_x, before_y, after_x, after_y, screen_x, screen_y;
    assert(mv_camera_to_world(&camera, gx, gy, &before_x, &before_y));
    assert(fabs(before_x - gx / 2) < 1e-8 && fabs(before_y - gy / 2) < 1e-8);
    assert(before_x >= 48 && before_x < 80 && before_y >= 32 && before_y < 64);
    assert(mv_camera_set_zoom(&camera, 4));
    assert(mv_camera_to_world(&camera, gx, gy, &after_x, &after_y));
    assert(mv_camera_move(&camera, before_x - after_x, before_y - after_y));
    assert(mv_camera_to_world(&camera, gx, gy, &after_x, &after_y));
    assert(fabs(after_x - before_x) < 1e-8 && fabs(after_y - before_y) < 1e-8);
    assert(mv_camera_to_screen(&camera, before_x, before_y, &screen_x, &screen_y));
    assert(fabs(screen_x - gx) < 1e-8 && fabs(screen_y - gy) < 1e-8);
    if (left > 0 || top > 0) {
        x = left > 0 ? .25 : ww / 2;
        y = top > 0 ? .25 : wh / 2;
        if (warp) {
            glfwSetCursorPos(window, x, y);
            glfwPollEvents();
        }
        gx = gy = -1;
        assert(!(warp ? mv_mouse_game_position(&gx, &gy) : mv_window_to_game(x, y, &gx, &gy)));
        assert(gx == -1 && gy == -1);
    }
    UnloadImage(screen);
    mv_window_end();
}

static void
check_fit(MvWindowOptions window)
{
    window.width = 230;
    window.height = 150;
    const MvGameResolution game = {512, 384, MV_SCALE_FIT};
    assert(mv_window_open_game(&window, &game));
    wait_for_window_size(window.width, window.height, "fit window");
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    add_blend(ctx, 0, MV_BLEND_ALPHA, (MvColor){200, 80, 40, 255});
    add_blend(ctx, 1, MV_BLEND_ADD, (MvColor){40, 80, 120, 255});
    add_blend(ctx, 2, MV_BLEND_MULTIPLY, (MvColor){51, 153, 255, 255});
    MvCameraRef picking_camera = add_camera_target(ctx);
    glfwPollEvents();
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) {
        GLFWwindow *glfw_window = glfwGetCurrentContext();
        glfwFocusWindow(glfw_window);
        for (int i = 0; i < 10 && !glfwGetWindowAttrib(glfw_window, GLFW_FOCUSED); ++i)
            glfwWaitEventsTimeout(.02);
    }
    check_fit_frame(ctx, picking_camera, 1, 1);
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) {
        const MvWindowMode modes[] = {MV_WINDOW_MODE_BORDERLESS, MV_WINDOW_MODE_WINDOWED,
                                      MV_WINDOW_MODE_FULLSCREEN, MV_WINDOW_MODE_WINDOWED};
        for (size_t i = 0; i < sizeof(modes) / sizeof(*modes); ++i) {
            MvWindowMode mode;
            assert(mv_window_set_mode(modes[i]));
            glfwPollEvents();
            assert(mv_window_mode(&mode) && mode == modes[i]);
            if (mode == MV_WINDOW_MODE_WINDOWED) {
                int w, h;
                assert(mv_window_size(&w, &h) && w == window.width && h == window.height);
            }
            check_fit_frame(ctx, picking_camera, mode == MV_WINDOW_MODE_WINDOWED, 0);
        }
    } else {
        assert(!mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
        assert(!mv_window_set_mode(MV_WINDOW_MODE_FULLSCREEN));
        puts("Wayland: cursor warp and non-windowed modes unavailable");
    }
    /* Explicit resize changes the FIT bars. The same registered zoomed target
     * must still render and pick through the resized logical canvas. */
    assert(mv_window_set_size(320, 180));
    wait_for_window_size(320, 180, "explicit fit resize");
    check_fit_frame(ctx, picking_camera, 1, 0);
    mv_context_destroy(ctx);
    mv_window_close();
}

static Color
screen_pixel(Image image, int x, int y, int logical_width, int logical_height)
{
    int px = x * image.width / logical_width;
    int py = y * image.height / logical_height;
    return GetImageColor(image, px, py);
}

static Color
canvas_pixel(Image image, MvGameResolution game, MvPresentationRect rect, int x, int y)
{
    int px = rect.x + (2 * x + 1) * rect.width / (2 * game.width);
    int py = rect.y + (2 * y + 1) * rect.height / (2 * game.height);
    return GetImageColor(image, px, py);
}

static void
check_canvas_overlay_clip_scroll(void)
{
    const MvGameResolution game = {32, 20, MV_SCALE_INTEGER};
    MvWindowOptions window = {128, 96, "Logical canvas overlay test", MV_WINDOW_MODE_WINDOWED};
    assert(mv_window_open_game(&window, &game));
    mv_window_begin((MvColor){0, 100, 0, 255});
    assert(mv_window_clip_begin(4, 4, 8, 8));
    assert(mv_window_scroll_begin(2, 0));
    assert(mv_window_draw_box(4, 4, 8, 8, 1, (MvColor){255, 0, 0, 255}));
    assert(mv_window_scroll_end());
    assert(mv_window_clip_end());
    assert(mv_window_draw_box(20, 4, 4, 4, 1, (MvColor){0, 0, 255, 255}));
    malvado_window_present();
    Image screen = read_drawable();
    MvPresentationRect rect;
    assert(mv_presentation_rect(&game, screen.width, screen.height, &rect));
    Color clipped = canvas_pixel(screen, game, rect, 5, 5);
    Color clip_outside = canvas_pixel(screen, game, rect, 3, 5);
    Color scroll_outside = canvas_pixel(screen, game, rect, 12, 5);
    Color restored = canvas_pixel(screen, game, rect, 21, 5);
    assert(clipped.r == 255 && clipped.g == 0 && clipped.b == 0);
    assert(clip_outside.r == 0 && clip_outside.g == 100 && clip_outside.b == 0);
    assert(scroll_outside.r == 0 && scroll_outside.g == 100 && scroll_outside.b == 0);
    assert(restored.r == 0 && restored.g == 0 && restored.b == 255);
    UnloadImage(screen);
    mv_window_end();
    mv_window_close();
}

int
main(void)
{
    MvWindowOptions window = {128, 96, "Virtual resolution test", MV_WINDOW_MODE_WINDOWED};
    MvGameResolution game = {32, 20, MV_SCALE_INTEGER};
    assert(mv_window_open_options(&window));
    assert(!IsWindowState(FLAG_WINDOW_HIGHDPI));
    assert(!mv_window_open_game(&window, &game));
    assert(!IsWindowState(FLAG_WINDOW_HIGHDPI));
    mv_window_close();
    const MvGameResolution invalid_game = {4097, 20, MV_SCALE_INTEGER};
    assert(!mv_window_open_game(&window, &invalid_game));
    assert(!IsWindowReady());
    assert(mv_window_open_game(&window, &game));
    assert(!IsWindowState(FLAG_WINDOW_HIGHDPI));
    wait_for_window_size(window.width, window.height, "initial game window");
    int width = 0, height = 0;
    assert(mv_game_size(&width, &height) && width == 32 && height == 20);
    const unsigned char pixels[] = {255, 0, 0, 255, 0, 0, 0, 0};
    Image rgba = {.data = (void *)pixels, .width = 2, .height = 1,
        .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    int png_length;
    unsigned char *png = ExportImageToMemory(rgba, ".png", &png_length);
    assert(png && png_length > 0);
    MvPalette *palette;
    MvImage *indexed;
    assert(mv_palette_create(&(MvColor){255, 0, 0, 255}, 1, &palette) == MV_OK);
    assert(mv_image_from_indexed_png(png, (size_t)png_length, palette, &indexed, NULL, 0) == MV_OK);
    MemFree(png);
    assert(mv_palette_set(palette, 0, (MvColor){40, 100, 160, 255}) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_clip_begin(0, 0, 8, 8));
    assert(mv_window_draw_box(0, 0, 32, 20, 1, (MvColor){255, 0, 0, 255}));
    assert(mv_window_clip_end());
    assert(mv_window_draw_box(28, 16, 4, 4, 1, (MvColor){0, 255, 0, 255}));
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            MvColor color = ((x + y) & 1) ? (MvColor){0, 255, 0, 255}
                                           : (MvColor){255, 255, 0, 255};
            assert(mv_window_draw_box(12 + x, 4 + y, 1, 1, 1, color));
        }
    }
    mv_window_draw_text("A", 1, 1, 12, (MvColor){255, 255, 255, 255});
    assert(mv_image_draw_region(indexed, (MvImageRegion){0, 0, 2, 1},
        (MvImageTransform){22, 4, 0, 0, 3, 0}));
    malvado_window_present();
    Image screen = read_drawable();
    MvPresentationRect rect;
    assert(mv_presentation_rect(&game, screen.width, screen.height, &rect) && rect.y > 0);
    int scale = rect.width / game.width;
    Color top_left = GetImageColor(screen, rect.x + 2 * scale, rect.y);
    Color bottom_right = GetImageColor(screen, rect.x + 30 * scale, rect.y + 16 * scale);
    Color outside = GetImageColor(screen, screen.width / 2, 0);
    assert(top_left.r > 240 && top_left.g < 10);
    assert(bottom_right.g > 240 && bottom_right.r < 10);
    assert(outside.r < 10 && outside.g < 10 && outside.b < 10);
    Color pattern_even = GetImageColor(screen, rect.x + 12 * scale, rect.y + 4 * scale);
    Color pattern_odd = GetImageColor(screen, rect.x + 13 * scale, rect.y + 4 * scale);
    assert(pattern_even.r == 255 && pattern_even.g == 255 && pattern_even.b == 0);
    assert(pattern_odd.r == 0 && pattern_odd.g == 255 && pattern_odd.b == 0);
    assert(matches(canvas_pixel(screen, game, rect, 24, 5), 40, 100, 160, 0));
    assert(matches(canvas_pixel(screen, game, rect, 25, 5), 0, 0, 0, 0));
    int white_text_pixel = 0;
    for (int y = 4; y < screen.height / 3 && !white_text_pixel; ++y) {
        for (int x = 4; x < screen.width / 3; ++x) {
            Color pixel = GetImageColor(screen, x, y);
            if (pixel.r > 240 && pixel.g > 240 && pixel.b > 240) {
                white_text_pixel = 1;
                break;
            }
        }
    }
    assert(white_text_pixel);
    UnloadImage(screen);
    mv_window_end();
    mv_image_destroy(indexed);
    assert(mv_palette_release(palette) == MV_OK);
    mv_window_begin((MvColor){80, 40, 20, 128});
    assert(mv_window_draw_box(12, 8, 8, 4, 1, (MvColor){0, 0, 255, 255}));
    assert(mv_window_draw_fade((MvColor){12, 34, 56, 255}));
    malvado_window_present();
    screen = read_drawable();
    Color second_frame = screen_pixel(screen, 64, 40, 128, 96);
    assert(second_frame.r == 12 && second_frame.g == 34 && second_frame.b == 56);
    UnloadImage(screen);
    mv_window_end();
    assert(mv_window_set_size(64, 48));
    wait_for_window_size(64, 48, "explicit resize");
    int resized_width = 0, resized_height = 0;
    assert(mv_window_size(&resized_width, &resized_height));
    assert(resized_width == 64 && resized_height == 48);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_box(0, 0, 32, 20, 1, (MvColor){13, 40, 90, 255}));
    malvado_window_present();
    screen = read_drawable();
    Color resized_center = screen_pixel(screen, 32, 24, 64, 48);
    Color resized_bar = screen_pixel(screen, 32, 2, 64, 48);
    assert(resized_center.r == 13 && resized_center.g == 40 && resized_center.b == 90);
    assert(resized_bar.r == 0 && resized_bar.g == 0 && resized_bar.b == 0);
    UnloadImage(screen);
    mv_window_end();
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx);
    check_hud(ctx);
    mv_context_destroy(ctx);
    mv_window_close();
    width = height = -1;
    assert(!mv_game_size(&width, &height) && width == 0 && height == 0);
    window.width = 64;
    window.height = 48;
    assert(mv_window_open_options(&window));
    assert(!IsWindowState(FLAG_WINDOW_HIGHDPI));
    wait_for_window_size(window.width, window.height, "unconfigured window");
    assert(mv_game_size(&width, &height) && width == 64 && height == 48);
    double game_x = -1, game_y = -1;
    assert(mv_window_to_game(12.5, 9.25, &game_x, &game_y));
    assert(game_x == 12.5 && game_y == 9.25);
    mv_window_begin((MvColor){19, 28, 37, 255});
    malvado_window_present();
    Image unconfigured = read_drawable();
    Color unconfigured_center = screen_pixel(unconfigured, 32, 24, 64, 48);
    assert(unconfigured_center.r == 19 && unconfigured_center.g == 28 &&
           unconfigured_center.b == 37);
    UnloadImage(unconfigured);
    mv_window_end();
    mv_window_close();
    check_canvas_overlay_clip_scroll();
    assert(mv_window_open_game(&window, &game));
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_window_close();
    width = height = -1;
    assert(!mv_game_size(&width, &height) && width == 0 && height == 0);
    check_fit(window);

    /* Test host-owned flags last. Raylib does not clear HiDPI on close. */
    SetConfigFlags(FLAG_WINDOW_HIGHDPI);
    assert(mv_window_open_game(&window, &game));
    assert(IsWindowState(FLAG_WINDOW_HIGHDPI));
    int fw, fh, ww, wh;
    glfwGetWindowSize(glfwGetCurrentContext(), &ww, &wh);
    glfwGetFramebufferSize(glfwGetCurrentContext(), &fw, &fh);
    printf("Host HiDPI flag: %dx%d window, %dx%d drawable\n", ww, wh, fw, fh);
    ctx = mv_context_create(60, 4);
    assert(ctx);
    check_hud(ctx);
    mv_context_destroy(ctx);
    mv_window_close();
    assert(mv_window_open_options(&window));
    assert(IsWindowState(FLAG_WINDOW_HIGHDPI));
    mv_window_close();
    return 0;
}
