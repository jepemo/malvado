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
#include "malvado/platform.h"
#include "render_internal.h"
#include "presentation_internal.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "raylib.h"

static Color
screen_pixel(Image image, int x, int y, int logical_width, int logical_height)
{
    int px = x * image.width / logical_width;
    int py = y * image.height / logical_height;
    return GetImageColor(image, px, py);
}

int
main(void)
{
    MvWindowOptions window = {128, 96, "Virtual resolution test", MV_WINDOW_MODE_WINDOWED};
    MvGameResolution game = {32, 20, MV_SCALE_INTEGER};
    assert(mv_window_open_game(&window, &game));
    int width = 0, height = 0;
    assert(mv_game_size(&width, &height) && width == 32 && height == 20);
    double game_x = -1, game_y = -1;
    assert(!mv_window_to_game(10, 2, &game_x, &game_y));
    assert(game_x == -1 && game_y == -1);
    assert(mv_window_to_game(0, 8, &game_x, &game_y));
    assert(game_x == 0 && game_y == 0);
    assert(!mv_window_to_game(128, 8, &game_x, &game_y));
    GLFWwindow *glfw_window = glfwGetCurrentContext();
    assert(glfw_window);
    int window_width = 0, window_height = 0, drawable_width = 0, drawable_height = 0;
    glfwGetWindowSize(glfw_window, &window_width, &window_height);
    glfwGetFramebufferSize(glfw_window, &drawable_width, &drawable_height);
    MvPresentationRect mouse_rect;
    assert(mv_presentation_rect(&game, drawable_width, drawable_height, &mouse_rect));
    double mouse_x1 = -1, mouse_y1 = -1, mouse_x2 = -1, mouse_y2 = -1;
    assert(mv_window_to_game_coordinates(0.25, 8.25, window_width, window_height,
                                         drawable_width, drawable_height, &mouse_rect,
                                         game.width, game.height, &mouse_x1, &mouse_y1));
    assert(mv_window_to_game_coordinates(0.75, 8.75, window_width, window_height,
                                         drawable_width, drawable_height, &mouse_rect,
                                         game.width, game.height, &mouse_x2, &mouse_y2));
    assert(mouse_x2 > mouse_x1 && mouse_y2 > mouse_y1);
    assert(mouse_x2 - mouse_x1 < 1 && mouse_y2 - mouse_y1 < 1);
    glfwSetCursorPos(glfw_window, 0.25, 8.25);
    glfwPollEvents();
    double cursor_x = 0, cursor_y = 0, expected_mouse_x = -1, expected_mouse_y = -1;
    glfwGetCursorPos(glfw_window, &cursor_x, &cursor_y);
    int expected_mouse = mv_window_to_game(cursor_x, cursor_y,
                                           &expected_mouse_x, &expected_mouse_y);
    double native_mouse_x = -1, native_mouse_y = -1;
    assert(mv_mouse_game_position(&native_mouse_x, &native_mouse_y) == expected_mouse);
    if (expected_mouse) {
        assert(native_mouse_x == expected_mouse_x && native_mouse_y == expected_mouse_y);
    } else {
        assert(native_mouse_x == -1 && native_mouse_y == -1);
    }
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
    malvado_window_present();
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    assert(screen.data);
    Color top_left = screen_pixel(screen, 8, 8, 128, 96);
    Color bottom_right = screen_pixel(screen, 120, 72, 128, 96);
    Color outside = screen_pixel(screen, 64, 2, 128, 96);
    assert(top_left.r > 240 && top_left.g < 10);
    assert(bottom_right.g > 240 && bottom_right.r < 10);
    assert(outside.r < 10 && outside.g < 10 && outside.b < 10);
    Color pattern_even = screen_pixel(screen, 48, 24, 128, 96);
    Color pattern_odd = screen_pixel(screen, 52, 24, 128, 96);
    assert(pattern_even.r == 255 && pattern_even.g == 255 && pattern_even.b == 0);
    assert(pattern_odd.r == 0 && pattern_odd.g == 255 && pattern_odd.b == 0);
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
    mv_window_begin((MvColor){80, 40, 20, 128});
    assert(mv_window_draw_box(12, 8, 8, 4, 1, (MvColor){0, 0, 255, 255}));
    assert(mv_window_draw_fade((MvColor){12, 34, 56, 255}));
    malvado_window_present();
    mv_window_flush();
    screen = LoadImageFromScreen();
    assert(screen.data);
    Color second_frame = screen_pixel(screen, 64, 40, 128, 96);
    assert(second_frame.r == 12 && second_frame.g == 34 && second_frame.b == 56);
    UnloadImage(screen);
    mv_window_end();
    assert(mv_window_set_size(64, 48));
    glfwPollEvents();
    int resized_width = 0, resized_height = 0;
    assert(mv_window_size(&resized_width, &resized_height));
    assert(resized_width == 64 && resized_height == 48);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_box(0, 0, 32, 20, 1, (MvColor){13, 40, 90, 255}));
    malvado_window_present();
    mv_window_flush();
    screen = LoadImageFromScreen();
    assert(screen.data);
    Color resized_center = screen_pixel(screen, 32, 24, 64, 48);
    Color resized_bar = screen_pixel(screen, 32, 2, 64, 48);
    assert(resized_center.r == 13 && resized_center.g == 40 && resized_center.b == 90);
    assert(resized_bar.r == 0 && resized_bar.g == 0 && resized_bar.b == 0);
    UnloadImage(screen);
    mv_window_end();
    MvContext *ctx = mv_context_create(60, 4);
    assert(ctx && mv_debug_set(ctx, MV_DEBUG_STATS, MV_DEBUG_STATS) == MV_OK);
    mv_window_begin((MvColor){0, 0, 0, 255});
    assert(mv_window_draw_debug_hud(ctx));
    malvado_window_present();
    mv_window_flush();
    screen = LoadImageFromScreen();
    assert(screen.data);
    int white_hud_pixel = 0;
    for (int y = 0; y < screen.height / 2 && !white_hud_pixel; ++y) {
        for (int x = 0; x < screen.width / 2; ++x) {
            Color pixel = GetImageColor(screen, x, y);
            if (pixel.r > 240 && pixel.g > 240 && pixel.b > 240) {
                white_hud_pixel = 1;
                break;
            }
        }
    }
    assert(white_hud_pixel);
    UnloadImage(screen);
    mv_window_end();
    mv_context_destroy(ctx);
    mv_window_close();
    width = height = -1;
    assert(!mv_game_size(&width, &height) && width == 0 && height == 0);
    window.width = 64;
    window.height = 48;
    assert(mv_window_open_options(&window));
    assert(mv_game_size(&width, &height) && width == 64 && height == 48);
    game_x = game_y = -1;
    assert(mv_window_to_game(12.5, 9.25, &game_x, &game_y));
    assert(game_x == 12.5 && game_y == 9.25);
    mv_window_begin((MvColor){19, 28, 37, 255});
    malvado_window_present();
    mv_window_flush();
    Image unconfigured = LoadImageFromScreen();
    assert(unconfigured.data);
    Color unconfigured_center = screen_pixel(unconfigured, 32, 24, 64, 48);
    assert(unconfigured_center.r == 19 && unconfigured_center.g == 28 &&
           unconfigured_center.b == 37);
    UnloadImage(unconfigured);
    mv_window_end();
    mv_window_close();
    assert(mv_window_open_game(&window, &game));
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_window_close();
    width = height = -1;
    assert(!mv_game_size(&width, &height) && width == 0 && height == 0);
    return 0;
}
