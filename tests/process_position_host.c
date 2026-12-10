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
#include "runner/runtime.h"

static void between_ticks(void *user)
{
    int *stage = user;
    MvContext *ctx = malvado_debug_context();
    MvProcessRef ref;
    if (mv_process_ref_create(ctx, 1, &ref) != MV_OK) return;
    double x, y;
    if (mv_process_position(ctx, ref, &x, &y) != MV_OK) return;
    if (*stage == 0 && x == 4 && y == 6) {
        assert(mv_process_set_position(ctx, ref, 12, 8) == MV_OK);
        assert(mv_process_set_angle(ctx, ref, 90) == MV_OK);
        assert(mv_process_set_scale(ctx, ref, 2) == MV_OK);
        assert(mv_process_set_alpha(ctx, ref, 0.4) == MV_OK);
        assert(mv_process_set_tint(ctx, ref, (MvColor){10, 20, 30, 40}) == MV_OK);
        assert(mv_process_set_blend(ctx, ref, MV_BLEND_ADD) == MV_OK);
        ++*stage;
    } else if (*stage == 1 && x == 19.5 && y == 8) {
        double angle, scale;
        assert(mv_process_angle(ctx, ref, &angle) == MV_OK && angle == 180);
        assert(mv_process_scale(ctx, ref, &scale) == MV_OK && scale == .5);
        double alpha;
        MvColor tint;
        MvBlend blend;
        assert(mv_process_alpha(ctx, ref, &alpha) == MV_OK && alpha == .6);
        assert(mv_process_tint(ctx, ref, &tint) == MV_OK && tint.r == 1 && tint.g == 2 && tint.b == 3 && tint.a == 4);
        assert(mv_process_blend(ctx, ref, &blend) == MV_OK && blend == MV_BLEND_MULTIPLY);
        assert(mv_process_set_position(ctx, ref, -2, 5) == MV_OK);
        assert(mv_process_set_angle(ctx, ref, 270) == MV_OK);
        assert(mv_process_set_scale(ctx, ref, 3) == MV_OK);
        assert(mv_process_set_alpha(ctx, ref, 0.8) == MV_OK);
        assert(mv_process_set_tint(ctx, ref, (MvColor){90, 80, 70, 60}) == MV_OK);
        assert(mv_process_set_blend(ctx, ref, MV_BLEND_ALPHA) == MV_OK);
        ++*stage;
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    int stage = 0;
    char *args[] = {"malvado-run", "--headless", argv[1]};
    malvado_debug_set_hook(between_ticks, &stage);
    assert(malvado_run(3, args) == 0);
    malvado_debug_set_hook(NULL, NULL);
    assert(stage == 2);
    return 0;
}
