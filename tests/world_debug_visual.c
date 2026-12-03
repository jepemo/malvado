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
#include "raylib.h"
#include "runner/runtime.h"
#include "malvado/malvado.h"

static Color pixel(Image image, int x, int y)
{
    return GetImageColor(image, x * image.width / GetScreenWidth(),
                        y * image.height / GetScreenHeight());
}

static int is_orange(Color color)
{
    return color.r == ORANGE.r && color.g == ORANGE.g && color.b == ORANGE.b;
}

static void frame(void *user)
{
    int *stage = user;
    if (*stage == 3)
        return;
    MvContext *ctx = malvado_debug_context();
    Image image = LoadImageFromScreen();
    assert(image.data);
    Color outline = pixel(image, 12, 20);
    Color interior = pixel(image, 15, 22);
    Color actor = pixel(image, 30, 36);
    int hud_pixels = 0;
    for (int y = 4; y < 15; ++y) {
        for (int x = 4; x < 64; ++x) {
            Color color = pixel(image, x, y);
            if (color.r > 200 && color.g > 200 && color.b > 200)
                ++hud_pixels;
        }
    }
    UnloadImage(image);
    /* Stats are screen-space and appear after the scene overlays. */
    assert(hud_pixels > 0);
    if (*stage == 0) {
        /* The managed runner collected each process's raw self.world at the
         * owner-thread prepare safe point and drew the shared world once
         * right after the scene pass, while the borrowed pointer was live. */
        assert(is_orange(outline));
        assert(interior.r == 0 && interior.g == 0 && interior.b == 0);
        assert(actor.r == 255 && actor.g == 0 && actor.b == 0);
        assert(mv_debug_set(ctx, MV_DEBUG_WORLD, 0) == MV_OK);
    } else if (*stage == 1) {
        /* A disabled layer draws nothing, including the shared world. */
        assert(!is_orange(outline) && outline.r == 0 && outline.g == 0);
        assert(interior.r == 0 && interior.g == 0 && interior.b == 0);
        assert(actor.r == 255 && actor.g == 0 && actor.b == 0);
        for (uint64_t id = 1; id <= 3; ++id) {
            MvProcessRef ref;
            int killed = 0;
            assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
            assert(mv_process_kill(ctx, ref, &killed) == MV_OK && killed);
        }
    }
    ++*stage;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    int stage = 0;
    char *args[] = {"malvado-run", argv[1]};
    malvado_debug_set_frame_hook(frame, &stage);
    assert(malvado_run(2, args) == 0);
    malvado_debug_set_frame_hook(NULL, NULL);
    /* The runner may or may not render one more frame before it notices the
     * killed processes; both exits are valid. */
    assert(stage == 2 || stage == 3);
    return 0;
}
