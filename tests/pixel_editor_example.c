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

/* Run the real pixel editor with scripted input. pixel_editor_example.lua uses
 * the same script and checks. */
#include "test_check.h"
#include "malvado/platform.h"

typedef struct { int x, y, paint; MvKey key; } Input;
static const Input script[] = {
    {105, 205, 1, MV_KEY_0},     /* Paint one pixel. */
    {105, 205, 0, MV_KEY_X},     /* Copy the tile with this pixel. */
    {105, 205, 0, MV_KEY_C},
    {305, 5, 0, MV_KEY_SPACE},   /* Clip the stamp at the right edge. */
    {-1, -1, 0, MV_KEY_S},
    {-1, -1, 0, MV_KEY_U},
    {305, 5, 0, MV_KEY_S},
    {305, 5, 0, MV_KEY_ESCAPE},
};
static int tick = -1;
static int saves;
static int checked_ticks;

static MvResult
checked_process_tick(MvContext *ctx)
{
    MvResult result = mv_process_tick(ctx);
    if (result == MV_OK) {
        MvProcessRef ref;
        size_t count;
        TEST_CHECK(mv_process_ref_create(ctx, 1, &ref) == MV_OK);
        TEST_CHECK(mv_process_draw_count(ctx, ref, &count) == MV_OK && count == 2);
        ++checked_ticks;
    }
    return result;
}

static int
script_position(int *x, int *y)
{
    *x = script[tick].x;
    *y = script[tick].y;
    return 1;
}

static MvResult
script_save(const MvImage *image, const char *path, const char **diagnostic)
{
    TEST_CHECK(mv_image_save(image, path, diagnostic) == MV_OK);
    ++saves;
    return MV_OK;
}

#define mv_mouse_position script_position
#define mv_mouse_down(button) ((button) == MV_MOUSE_LEFT && script[tick].paint)
#define mv_key_pressed(name) (script[tick].key == (name))
#define mv_window_escape_down() 0
#define mv_input_tick() (check_saved(), ++tick)
#define mv_image_save script_save
#define mv_process_tick(ctx) checked_process_tick(ctx)
#define main example_main
static void check_saved(void);
#include "../examples/pixel-editor/c/main.c"
#undef main

static void
expect(const MvImage *image, int x, int y, MvColor expected)
{
    MvColor color;
    TEST_CHECK(mv_image_get_pixel(image, x, y, &color) == MV_OK);
    TEST_CHECK(color.r == expected.r && color.g == expected.g && color.b == expected.b && color.a == expected.a);
}

/* Read each saved file back before the next tick. */
static void
check_saved(void)
{
    if (tick < 0 || script[tick].key != MV_KEY_S) return;
    FILE *file = fopen(FILE_NAME, "rb");
    TEST_CHECK(file);
    uint8_t bytes[65536];
    size_t length = fread(bytes, 1, sizeof bytes, file);
    fclose(file);
    TEST_CHECK(remove(FILE_NAME) == 0);
    MvImage *image = NULL;
    TEST_CHECK(mv_image_mutable_from_png(bytes, length, &image) == MV_OK);
    TEST_CHECK(mv_image_width(image) == SIZE && mv_image_height(image) == SIZE);
    int restored = saves == 2;
    expect(image, 30, 0, restored ? BLACK : ORANGE);
    expect(image, 0, 0, restored ? (MvColor){0, 255, 255, 255} : BLACK);
    expect(image, 1, 0, restored ? WHITE : BLACK);
    expect(image, 10, 20, restored ? ORANGE : BLACK);
    mv_image_destroy(image);
}

int
main(void)
{
    TEST_CHECK(example_main() == 0);
    TEST_CHECK(saves == 2 && tick == (int)(sizeof script / sizeof script[0]) - 1);
    TEST_CHECK(checked_ticks >= 2);
    return 0;
}
