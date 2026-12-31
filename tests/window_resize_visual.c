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
#include <stdlib.h>
#include <string.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef __APPLE__
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#include <CoreGraphics/CoreGraphics.h>
#endif
#include "malvado/platform.h"
#include "raylib.h"
#include "rlgl.h"
#include "runner/runtime.h"
#include "runner/watch_host.h"

static void
expect_size(int width, int height)
{
    int w = 0, h = 0;
    for (int attempt = 0; attempt < 500; ++attempt) {
        glfwPollEvents();
        assert(mv_window_size(&w, &h));
        if (w == width && h == height) return;
        glfwWaitEventsTimeout(0.01);
    }
    fprintf(stderr, "Expected size %dx%d but still observed %dx%d.\n",
            width, height, w, h);
    assert(w == width && h == height);
}

static void
wait_window_state(MvWindowState expected)
{
    MvWindowState state = MV_WINDOW_STATE_NORMAL;
    for (int attempt = 0; attempt < 500; ++attempt) {
        glfwPollEvents();
        assert(mv_window_state(&state));
        if (state == expected) return;
        glfwWaitEventsTimeout(0.01);
    }
    fprintf(stderr, "Timed out waiting for window state %d; observed %d.\n",
            (int)expected, (int)state);
    assert(state == expected);
}

static int
try_window_state(MvWindowState expected)
{
    MvWindowState state = MV_WINDOW_STATE_NORMAL;
    for (int attempt = 0; attempt < 500; ++attempt) {
        glfwPollEvents();
        assert(mv_window_state(&state));
        if (state == expected) return 1;
        glfwWaitEventsTimeout(0.01);
    }
    return 0;
}

static void
wait_window_position(int expected_x, int expected_y)
{
    int x = 0, y = 0;
    for (int attempt = 0; attempt < 500; ++attempt) {
        glfwPollEvents();
        assert(mv_window_position(&x, &y));
        if (x == expected_x && y == expected_y) return;
        glfwWaitEventsTimeout(0.01);
    }
    fprintf(stderr, "Expected position %d,%d but observed %d,%d.\n",
            expected_x, expected_y, x, y);
    assert(x == expected_x && y == expected_y);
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
    int fullscreen_x = 0, fullscreen_y = 0;
    assert(!mv_window_position(&fullscreen_x, &fullscreen_y));
    assert(!mv_window_set_position(expected_x, expected_y));
    assert(!mv_window_center());
    assert(!mv_window_minimize() && !mv_window_maximize() && !mv_window_restore());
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
    mv_input_tick();
    assert(!mv_window_resized());
    MvWindowMode mode;
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_WINDOWED);
    MvWindowState state;
    assert(mv_window_state(&state) && state == MV_WINDOW_STATE_NORMAL);
    int focused = mv_window_focused();
    assert(focused == 0 || focused == 1);
    assert(IsWindowState(FLAG_WINDOW_ALWAYS_RUN));
    int desktop_x, desktop_y;
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) {
        assert(mv_window_position(&desktop_x, &desktop_y));
        assert(mv_window_set_position(desktop_x + 12, desktop_y + 12));
        wait_window_position(desktop_x + 12, desktop_y + 12);
        assert(mv_window_center());
    } else {
        assert(!mv_window_position(&desktop_x, &desktop_y));
        assert(!mv_window_center());
    }
    const unsigned char rgba[] = {255, 0, 0, 255};
    MvImage *image = mv_image_from_rgba(1, 1, rgba, sizeof(rgba));
    assert(image && mv_image_width(image) == 1 && mv_image_height(image) == 1);
    assert(mv_window_set_title("Renamed native window"));
    GLFWwindow *window = glfwGetCurrentContext();
    assert(window && glfwGetWindowAttrib(window, GLFW_RESIZABLE));
    glfwSetWindowSize(window, 172, 124);
    expect_size(172, 124);
    glfwSetWindowSize(window, 160, 120);
    expect_size(160, 120);
    mv_input_tick();
    assert(mv_window_resized());
    mv_input_tick();
    assert(!mv_window_resized());
    expect_size(160, 120);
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
    mv_window_begin(black);
    mv_window_end();
    mv_input_tick();
    assert(mv_window_resized());
    mv_input_tick();
    assert(!mv_window_resized());
    assert(mv_window_set_mode(MV_WINDOW_MODE_BORDERLESS));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_BORDERLESS);
    assert(mv_window_set_mode(MV_WINDOW_MODE_FULLSCREEN));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_FULLSCREEN);
    assert(mv_window_set_mode(MV_WINDOW_MODE_WINDOWED));
    assert(mv_window_mode(&mode) && mode == MV_WINDOW_MODE_WINDOWED);
    expect_size(200, 140);
    check_monitor_placement(window);
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) {
        int require_window_manager = getenv("MALVADO_EXPECT_WINDOW_MANAGER") != NULL;
        assert(mv_window_maximize());
        int maximized = try_window_state(MV_WINDOW_STATE_MAXIMIZED);
        assert(!require_window_manager || maximized);
        if (maximized) {
            assert(mv_window_restore());
            wait_window_state(MV_WINDOW_STATE_NORMAL);
        }
        assert(mv_window_minimize());
        int minimized = try_window_state(MV_WINDOW_STATE_MINIMIZED);
        assert(!require_window_manager || minimized);
        if (minimized) {
            /* Event pumping continues while minimized because always-run is set. */
            for (int i = 0; i < 3; ++i) {
                glfwPollEvents();
                mv_input_tick();
                assert(mv_window_state(&state) && state == MV_WINDOW_STATE_MINIMIZED);
            }
            assert(mv_window_restore());
            wait_window_state(MV_WINDOW_STATE_NORMAL);
        }
    }
    assert(mv_image_width(image) == 1);
    assert(mv_window_set_size(200, 140));
    assert(glfwGetCurrentContext() == window);
    mv_window_begin(black);
    assert(mv_window_draw_box(10, 10, 10, 10, 1, (MvColor){255, 0, 0, 255}));
    mv_window_end();
    mv_image_destroy(image);
    mv_window_close();
    assert(mv_window_focused() == -1);
    assert(!mv_window_set_size(200, 140));
}

static void
check_fullscreen_startup(void)
{
    MvWindowMode mode;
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

static void
check_fixed_startup(void)
{
    MvWindowOptions options = {160, 120, "Fixed-size startup", MV_WINDOW_MODE_WINDOWED};
    assert(mv_window_open_options_resizable(&options, 0));
    assert(!glfwGetWindowAttrib(glfwGetCurrentContext(), GLFW_RESIZABLE));
    assert(mv_window_set_size(180, 130));
    mv_window_close();
    assert(mv_window_open(160, 120, "Resizable reopen"));
    assert(glfwGetWindowAttrib(glfwGetCurrentContext(), GLFW_RESIZABLE));
    mv_window_close();
    assert(mv_window_open_options_resizable(&options, 0));
    assert(!glfwGetWindowAttrib(glfwGetCurrentContext(), GLFW_RESIZABLE));
    mv_window_close();
}

typedef struct {
    GLFWwindow *window;
    int64_t first_resize_tick, first_external_tick;
    int resized_in_init, sent_external_resize, saw_external_resize;
} ResizeRun;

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
    if (width == 200 && !run->resized_in_init) {
        size_t total;
        assert(malvado_debug_snapshot(NULL, 0, &total, &run->first_resize_tick));
        run->resized_in_init = 1;
    }
    if (width == 240 && height == 180 && !run->saw_external_resize &&
        GetScreenWidth() == width && GetScreenHeight() == height) {
        size_t total;
        int64_t tick;
        assert(malvado_debug_snapshot(NULL, 0, &total, &tick));
        if (!run->first_external_tick) run->first_external_tick = tick;
        if (tick < run->first_external_tick + 2) return;
        int framebuffer_width, framebuffer_height;
        glfwGetFramebufferSize(window, &framebuffer_width, &framebuffer_height);
        assert(framebuffer_width > 0 && framebuffer_height > 0);
        Image image = {rlReadScreenPixels(framebuffer_width, framebuffer_height),
                       framebuffer_width, framebuffer_height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        assert(image.data);
        Color target = GetImageColor(image, image.width / 2, image.height / 2);
        Color hud = GetImageColor(image, 19 * image.width / width, 11 * image.height / height);
        Color clipped = GetImageColor(image, 23 * image.width / width, 11 * image.height / height);
        UnloadImage(image);
        if (target.g <= 240 || target.r >= 10 || hud.r <= 240 || hud.g >= 10)
            fprintf(stderr, "Resize pixels at tick %lld (%dx%d): center %u,%u,%u; HUD %u,%u,%u.\n",
                    (long long)tick, framebuffer_width, framebuffer_height,
                    (unsigned)target.r, (unsigned)target.g, (unsigned)target.b,
                    (unsigned)hud.r, (unsigned)hud.g, (unsigned)hud.b);
        assert(target.g > 240 && target.r < 10);
        assert(hud.r > 240 && hud.g < 10);
        assert(clipped.r < 10 && clipped.g < 10 && clipped.b < 10);
        run->saw_external_resize = 1;
    }
}

static void
resize_outside_runner(void *user)
{
    ResizeRun *run = user;
    if (run->resized_in_init && !run->sent_external_resize) {
        size_t total;
        int64_t tick;
        assert(malvado_debug_snapshot(NULL, 0, &total, &tick));
        if (tick < run->first_resize_tick + 3) return;
        run->sent_external_resize = 1;
        glfwSetWindowSize(run->window, 240, 180);
        glfwPollEvents();
    }
}

static void
sentinel_joystick_callback(int joystick, int event)
{
    (void)joystick;
    (void)event;
}

static void
check_retained_joystick_callback(void)
{
    assert(mv_window_open(320, 240, "Retained callback"));
    GLFWwindow *window = glfwGetCurrentContext();
    assert(window);
    malvado_watch_window_finish(1);
    glfwSetJoystickCallback(sentinel_joystick_callback);
    for (int generation = 0; generation < 2; ++generation) {
        assert(mv_window_open(320, 240, "Retained callback"));
        assert(glfwGetCurrentContext() == window);
        malvado_watch_window_retain();
        mv_window_close();
        malvado_watch_window_finish(1);
        assert(glfwSetJoystickCallback(sentinel_joystick_callback) == sentinel_joystick_callback);
    }
    malvado_watch_window_finish(0);
}

int
main(int argc, char **argv)
{
    assert(argc >= 2);
    if (strcmp(argv[1], "native") == 0) {
        assert(argc == 2);
        check_native_resize();
        check_retained_joystick_callback();
        return 0;
    }
    if (strcmp(argv[1], "fullscreen") == 0) {
        assert(argc == 2);
        check_fullscreen_startup();
        return 0;
    }
    if (strcmp(argv[1], "fixed") == 0) {
        assert(argc == 2);
        check_fixed_startup();
        return 0;
    }
    assert(strcmp(argv[1], "runner") == 0 && argc == 3);
    ResizeRun run = {0};
    char *args[] = {"malvado-run", argv[2]};
    malvado_debug_set_hook(resize_outside_runner, &run);
    malvado_debug_set_frame_hook(check_frame, &run);
    int result = malvado_run(2, args);
    malvado_debug_set_hook(NULL, NULL);
    malvado_debug_set_frame_hook(NULL, NULL);
    if (result != 0 || !run.resized_in_init || !run.saw_external_resize)
        fprintf(stderr, "Lua resize result=%d first=%d external=%d sent=%d.\n",
                result, run.resized_in_init, run.saw_external_resize,
                run.sent_external_resize);
    assert(result == 0 && run.resized_in_init && run.sent_external_resize &&
           run.saw_external_resize);
    return 0;
}
