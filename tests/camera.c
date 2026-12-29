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
#include <limits.h>
#include <math.h>
#include <string.h>
#include "malvado/camera.h"

int main(void)
{
    MvCamera camera;
    double x = 7, y = 9;
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(camera.zoom == 1);
    double zoom = 0;
    assert(mv_camera_zoom(&camera, &zoom) && zoom == 1);
    assert(mv_camera_project(&camera, 100, 50, 0, 0, &x, &y) && x == 100 && y == 50);
    assert(mv_camera_set(&camera, 100, 50));
    assert(mv_camera_move(&camera, -10, 5) && camera.x == 90 && camera.y == 55);
    assert(mv_camera_project(&camera, 100, 70, 3, 4, &x, &y) && x == 7 && y == 11);
    MvCamera old;
    memcpy(&old, &camera, sizeof(old));
    assert(!mv_camera_set(&camera, NAN, 0));
    assert(!mv_camera_move(&camera, INFINITY, 0));
    assert(!mv_camera_init(&camera, DBL_MAX, 0, NULL));
    MvCameraViewport invalid = {0};
    assert(!mv_camera_init(&camera, 0, 0, &invalid));
    assert(!memcmp(&old, &camera, sizeof(old)));
    assert(!mv_camera_set(NULL, 0, 0));
    assert(!mv_camera_project(NULL, 0, 0, 0, 0, &x, &y));
    assert(!mv_camera_project(&camera, 0, 0, 0, 0, &x, &x));
    double saved_x = x, saved_y = y;
    assert(!mv_camera_project(&camera, NAN, 0, 0, 0, &x, &y));
    assert(x == saved_x && y == saved_y);
    MvCameraViewport viewport = {40, 60, 300, 240};
    assert(mv_camera_init(&camera, 100, 50, &viewport));
    assert(mv_camera_project(&camera, 100, 50, 0, 0, &x, &y) && x == 40 && y == 60);
    assert(mv_camera_project(&camera, 130, 80, 10, 5, &x, &y) && x == 60 && y == 85);
    assert(mv_camera_set(&camera, FLT_MAX / 64, 0));
    assert(!mv_camera_move(&camera, 1e32, 0));
    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_center(&camera, 100, 80, 100, 80));
    assert(camera.x == 50 && camera.y == 40);
    assert(mv_camera_init(&camera, 0, 0, &viewport));
    assert(mv_camera_center(&camera, 200, 150, 800, 600));
    assert(camera.x == 50 && camera.y == 30);
    assert(!mv_camera_center(&camera, NAN, 0, 800, 600));
    assert(!mv_camera_center(&camera, 200, 150, 0, 600));
    assert(camera.x == 50 && camera.y == 30);
    MvCameraViewport clip;
    assert(mv_camera_init(&camera, 100, 50, &viewport));
    MvCameraViewport region = {50, 70, 20, 30};
    assert(mv_camera_clip(&camera, &region, 640, 480, &clip) == 1);
    assert(clip.x == 50 && clip.y == 70 && clip.width == 20 && clip.height == 30);
    assert(mv_camera_project(&camera, 120, 65, 5, 5, &x, &y));
    assert(x == 55 && y == 70);
    region = (MvCameraViewport){0, 0, 10, 10};
    assert(mv_camera_clip(&camera, &region, 640, 480, &clip) == 0);
    assert(clip.x == 0 && clip.y == 0 && clip.width == 0 && clip.height == 0);
    viewport = (MvCameraViewport){-10, -20, 30, 40};
    assert(mv_camera_init(&camera, 0, 0, &viewport));
    assert(mv_camera_clip(&camera, NULL, 640, 480, &clip) == 1);
    assert(clip.x == 0 && clip.y == 0 && clip.width == 20 && clip.height == 20);
    viewport = (MvCameraViewport){INT_MAX - 10, INT_MAX - 10, INT_MAX, INT_MAX};
    assert(mv_camera_init(&camera, 0, 0, &viewport));
    assert(mv_camera_clip(&camera, NULL, INT_MAX, INT_MAX, &clip) == 1);
    assert(clip.x == INT_MAX - 10 && clip.width == 10 && clip.height == 10);
    MvCameraViewport old_clip = clip;
    region = (MvCameraViewport){0};
    assert(mv_camera_clip(&camera, &region, 640, 480, &clip) == -1);
    assert(!memcmp(&old_clip, &clip, sizeof(clip)));
    assert(mv_camera_clip(&camera, NULL, 0, 480, &clip) == -1);
    assert(mv_camera_clip(NULL, NULL, 640, 480, &clip) == -1);
    assert(mv_camera_clip(&camera, NULL, 640, 480, NULL) == -1);

    viewport = (MvCameraViewport){40, 60, 300, 240};
    assert(mv_camera_init(&camera, 100, 50, &viewport));
    assert(mv_camera_set_zoom(&camera, 2));
    assert(mv_camera_project(&camera, 130, 80, 10, 5, &x, &y) && x == 80 && y == 110);
    assert(mv_camera_to_screen(&camera, -20, -30, &x, &y) && x == -200 && y == -100);
    assert(mv_camera_to_world(&camera, x, y, &saved_x, &saved_y));
    assert(saved_x == -20 && saved_y == -30);
    assert(mv_camera_to_world(&camera, 10000, 10000, &x, &y));
    assert(mv_camera_to_screen(&camera, x, y, &saved_x, &saved_y));
    assert(fabs(saved_x - 10000) < 1e-9 && fabs(saved_y - 10000) < 1e-9);
    assert(mv_camera_set_zoom(&camera, 0.5));
    assert(mv_camera_to_screen(&camera, 300, 250, &x, &y) && x == 140 && y == 160);
    assert(mv_camera_to_world(&camera, 140, 160, &x, &y) && x == 300 && y == 250);
    assert(mv_camera_center(&camera, 200, 150, 800, 600));
    assert(camera.x == -100 && camera.y == -90);

    old = camera;
    saved_x = x; saved_y = y;
    const double invalid_zooms[] = {0, -1, NAN, INFINITY, -INFINITY,
                                    MV_CAMERA_MIN_ZOOM / 2, MV_CAMERA_MAX_ZOOM * 2};
    for (size_t i = 0; i < sizeof(invalid_zooms) / sizeof(invalid_zooms[0]); ++i) {
        assert(!mv_camera_set_zoom(&camera, invalid_zooms[i]));
        assert(!memcmp(&old, &camera, sizeof(old)));
    }
    assert(mv_camera_set_zoom(&camera, MV_CAMERA_MAX_ZOOM));
    assert(mv_camera_set_zoom(&camera, MV_CAMERA_MIN_ZOOM));
    assert(!mv_camera_to_world(&camera, FLT_MAX / 64, 0, &x, &y));
    assert(x == saved_x && y == saved_y);
    assert(!mv_camera_to_world(&camera, NAN, 0, &x, &y));
    assert(x == saved_x && y == saved_y);
    assert(mv_camera_set_zoom(&camera, MV_CAMERA_MAX_ZOOM));
    assert(!mv_camera_to_screen(&camera, FLT_MAX / 64, 0, &x, &y));
    assert(x == saved_x && y == saved_y);
    assert(!mv_camera_to_screen(&camera, 0, 0, &x, &x));
    assert(!mv_camera_zoom(&camera, NULL));
    assert(!mv_camera_zoom(NULL, &zoom));

    assert(mv_camera_init(&camera, 0, 0, NULL));
    assert(mv_camera_set_zoom(&camera, 4));
    double boundary_world = FLT_MAX / 128;
    double boundary_screen = 0, roundtrip = 0;
    assert(mv_camera_to_screen(&camera, boundary_world, 0, &boundary_screen, &saved_y));
    assert(boundary_screen == FLT_MAX / 32);
    assert(mv_camera_to_world(&camera, boundary_screen, 0, &roundtrip, &saved_y));
    assert(roundtrip == boundary_world);
    saved_x = x; saved_y = y;
    assert(!mv_camera_to_world(&camera, FLT_MAX, 0, &x, &y));
    assert(x == saved_x && y == saved_y);

    const double large = 0x1p52;
    assert(mv_camera_init(&camera, .25, large, NULL));
    assert(mv_camera_set_zoom(&camera, 16));
    assert(mv_camera_project(&camera, large + 2, large + 2, large, .25, &x, &y));
    assert(x == 28 && y == 28);

    MvCamera legacy = {0};
    assert(mv_camera_zoom(&legacy, &zoom) && zoom == 1);
    assert(mv_camera_to_screen(&legacy, 12, -8, &x, &y) && x == 12 && y == -8);
    return 0;
}
