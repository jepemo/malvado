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
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef __APPLE__
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#include <CoreGraphics/CoreGraphics.h>
#endif
#include "malvado/platform.h"
#include "raylib.h"
#include "runner/runtime.h"

static void
expect_size(int width, int height)
{
    int w, h;
    assert(mv_window_size(&w, &h) && w == width && h == height);
}

static void *
resize_from_wrong_thread(void *unused)
{
    (void)unused;
    assert(!mv_window_set_size(240, 180));
    return NULL;
}

static void
check_fullscreen_dimensions(GLFWwindow *window, GLFWmonitor *monitor,
                            float xscale, float yscale, int retina)
{
#ifndef __APPLE__
    const GLFWvidmode *video = glfwGetVideoMode(monitor);
    assert(video);
#endif
    int logical_width, logical_height, framebuffer_width, framebuffer_height;
    glfwGetWindowSize(window, &logical_width, &logical_height);
    glfwGetFramebufferSize(window, &framebuffer_width, &framebuffer_height);
#ifdef __APPLE__
    CGDirectDisplayID display = glfwGetCocoaMonitor(monitor);
    CGRect bounds = CGDisplayBounds(display);
    assert(logical_width == (int)lround(bounds.size.width));
    assert(logical_height == (int)lround(bounds.size.height));
    CGDisplayModeRef native_mode = CGDisplayCopyDisplayMode(display);
    assert(native_mode);
    assert(framebuffer_width == (int)CGDisplayModeGetPixelWidth(native_mode));
    assert(framebuffer_height == (int)CGDisplayModeGetPixelHeight(native_mode));
    CGDisplayModeRelease(native_mode);
    assert(xscale > 0.0f && yscale > 0.0f);
    if (retina) assert(xscale > 1.0f || yscale > 1.0f);
#else
    (void)retina;
    assert(framebuffer_width == video->width && framebuffer_height == video->height);
#endif
}

static void
check_monitor_placement(GLFWwindow *window)
{
    int count = 0;
    GLFWmonitor **monitors = glfwGetMonitors(&count);
    if (!monitors || count < 1) return;
    GLFWmonitor *target = NULL;
    int retina = 0;
    float target_xscale = 1.0f, target_yscale = 1.0f;
#ifdef __APPLE__
    for (int i = 0; i < count; ++i) {
        float xscale, yscale;
        glfwGetMonitorContentScale(monitors[i], &xscale, &yscale);
        if (xscale > 1.0f || yscale > 1.0f) {
            target = monitors[i];
            retina = 1;
            target_xscale = xscale;
            target_yscale = yscale;
            break;
        }
    }
#endif
    if (!target) {
        if (count < 2) return;
        target = monitors[1];
#ifdef __APPLE__
        glfwGetMonitorContentScale(target, &target_xscale, &target_yscale);
#endif
    }
    int mx, my, mw, mh;
#ifdef __APPLE__
    CGRect bounds = CGDisplayBounds(glfwGetCocoaMonitor(target));
    mx = (int)lround(bounds.origin.x);
    my = (int)lround(bounds.origin.y);
    mw = (int)lround(bounds.size.width);
    mh = (int)lround(bounds.size.height);
#else
    glfwGetMonitorPos(target, &mx, &my);
    const GLFWvidmode *video = glfwGetVideoMode(target);
    assert(video);
    mw = video->width;
    mh = video->height;
#endif
    assert(mw >= 200 && mh >= 140);
    int expected_x = mx + mw / 2 - 100;
    int expected_y = my + mh / 2 - 70;
    glfwSetWindowPos(window, expected_x, expected_y);
    glfwPollEvents();
    int x, y, width, height;
    assert(mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
    glfwPollEvents();
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    assert(x == mx && y == my && width == mw && height == mh);
    assert(mv_window_set_mode(MV_WINDOW_MODE_FULLSCREEN));
    assert(glfwGetWindowMonitor(window) == target);
    check_fullscreen_dimensions(window, target, target_xscale, target_yscale, retina);
    assert(mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
    glfwPollEvents();
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    assert(x == mx && y == my && width == mw && height == mh);
    assert(mv_window_set_mode(MV_WINDOW_MODE_WINDOWED));
    glfwGetWindowPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    assert(x == expected_x && y == expected_y && width == 200 && height == 140);
    fputs(retina ? "Verified Retina borderless/fullscreen and exact windowed restore.\n" :
                  "Verified monitor borderless/fullscreen and exact windowed restore.\n", stderr);
}

static void
check_native_resize(void)
{
    assert(!mv_window_set_size(160, 120));
    assert(mv_window_open(160, 120, "Native resize test"));
    assert(!IsWindowHidden());
    expect_size(160, 120);
    MvWindowMode mode;
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_WINDOWED);
    const unsigned char rgba[] = {255, 0, 0, 255};
    MvImage *image = mv_image_from_rgba(1, 1, rgba, sizeof(rgba));
    assert(image && mv_image_width(image) == 1 && mv_image_height(image) == 1);
    assert(mv_window_set_title("Renamed native window"));
    GLFWwindow *window = glfwGetCurrentContext();
    assert(window && glfwGetWindowAttrib(window, GLFW_RESIZABLE));
    pthread_t thread;
    assert(pthread_create(&thread, NULL, resize_from_wrong_thread, NULL) == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(!mv_window_set_size(0, 120) && !mv_window_set_size(160, -1));
    if (glfwGetPlatform() == GLFW_PLATFORM_X11 || glfwGetPlatform() == GLFW_PLATFORM_WAYLAND)
        assert(!mv_window_set_size(INT_MAX, 120));
    const MvColor black = {0, 0, 0, 255};
    mv_window_begin(black);
    assert(!mv_window_set_size(200, 140));
    assert(!mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
    mv_window_end();
    expect_size(160, 120);
    assert(mv_window_set_size(200, 140));
    expect_size(200, 140);
    assert(mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_BORDERLESS);
    assert(mv_window_set_mode(MV_WINDOW_MODE_FULLSCREEN));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_FULLSCREEN);
    assert(mv_window_set_mode(MV_WINDOW_MODE_WINDOWED));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_WINDOWED);
    expect_size(200, 140);
    check_monitor_placement(window);
    assert(mv_image_width(image) == 1);
    assert(mv_window_set_size(200, 140));
    assert(glfwGetCurrentContext() == window);
    mv_window_begin(black);
    assert(mv_window_draw_box(10, 10, 10, 10, 1, (MvColor){255, 0, 0, 255}));
    mv_window_end();
    mv_image_destroy(image);
    mv_window_close();
    assert(!mv_window_set_size(200, 140));
    MvWindowOptions options = {160, 120, "Initially fullscreen", MV_WINDOW_MODE_FULLSCREEN};
    assert(mv_window_open_options(&options));
    assert(!IsWindowHidden());
    GLFWwindow *startup_window = glfwGetCurrentContext();
    assert(glfwGetWindowAttrib(startup_window, GLFW_VISIBLE));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_FULLSCREEN);
    GLFWmonitor *startup_monitor = glfwGetWindowMonitor(startup_window);
    assert(startup_monitor);
    float startup_xscale = 1.0f, startup_yscale = 1.0f;
#ifdef __APPLE__
    glfwGetMonitorContentScale(startup_monitor, &startup_xscale, &startup_yscale);
#endif
    check_fullscreen_dimensions(startup_window, startup_monitor,
                                startup_xscale, startup_yscale,
                                startup_xscale > 1.0f || startup_yscale > 1.0f);
    assert(mv_window_set_mode(MV_WINDOW_MODE_WINDOWED));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_WINDOWED);
    expect_size(160, 120);
    mv_window_close();
}

typedef struct {
    GLFWwindow *window;
    int resized_in_init, resized_in_process, sent_external_resize, saw_external_resize;
    int64_t first_external_tick;
} ResizeRun;

static Color
pixel(Image image, int x, int y, int width, int height)
{
    return GetImageColor(image, x * image.width / width, y * image.height / height);
}

static void
check_frame(void *user)
{
    ResizeRun *run = user;
    int width, height, native_width, native_height;
    GLFWwindow *window = glfwGetCurrentContext();
    assert(window);
    if (run->window)
        assert(window == run->window);
    run->window = window;
    assert(mv_window_size(&width, &height));
    glfwGetWindowSize(window, &native_width, &native_height);
    assert(width == native_width && height == native_height);
    assert(!mv_window_set_size(260, 190));
    /* On X11 the logical size can change before raylib receives the
     * framebuffer notification at the end of the frame. */
    if (GetScreenWidth() != width || GetScreenHeight() != height)
        return;
    if (width == 240 && !run->saw_external_resize) {
        /* Let camera follow run a tick with the new dimensions. */
        size_t total;
        int64_t tick;
        assert(malvado_debug_snapshot(NULL, 0, &total, &tick));
        if (!run->first_external_tick)
            run->first_external_tick = tick;
        if (run->first_external_tick == tick)
            return;
    }
    Image image = LoadImageFromScreen();
    assert(image.data);
    Color followed = pixel(image, width / 2, height / 2, width, height);
    Color hud = pixel(image, 19, 11, width, height);
    Color clipped = pixel(image, 23, 11, width, height);
    assert(followed.g > 240 && followed.r < 10);
    assert(hud.r > 240 && hud.g < 10);
    assert(clipped.r < 10 && clipped.g < 10 && clipped.b < 10);
    UnloadImage(image);
    if (width == 200) run->resized_in_init = 1;
    if (width == 220) run->resized_in_process = 1;
    if (width == 240) run->saw_external_resize = 1;
}

static void
resize_outside_runner(void *user)
{
    ResizeRun *run = user;
    if (run->resized_in_process && !run->sent_external_resize) {
        run->sent_external_resize = 1;
        glfwSetWindowSize(run->window, 240, 180);
    }
}

int
main(int argc, char **argv)
{
    assert(argc == 2);
    check_native_resize();
    ResizeRun run = {0};
    char *args[] = {"malvado-run", "--authoring-window-mode=fullscreen", argv[1]};
    malvado_debug_set_hook(resize_outside_runner, &run);
    malvado_debug_set_frame_hook(check_frame, &run);
    int result = malvado_run(3, args);
    malvado_debug_set_hook(NULL, NULL);
    malvado_debug_set_frame_hook(NULL, NULL);
    assert(result == 0 && run.resized_in_init && run.resized_in_process && run.saw_external_resize);
    return 0;
}
