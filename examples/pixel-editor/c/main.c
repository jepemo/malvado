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

#include <stdint.h>
#include <stdio.h>
#include "malvado/platform.h"
#include "malvado/graphic.h"

#define SIZE 32  /* Canvas width and height in pixels. */
#define SCALE 10 /* Screen pixels for each canvas pixel. */
#define TILE 8   /* Width and height of the stamp. */
#define FILE_NAME "pixel-editor.png"
#define HELP "C clear  U undo  X copy  Space stamp  S save"

static const MvColor BLACK = {0, 0, 0, 255};
static const MvColor WHITE = {255, 255, 255, 255};
static const MvColor ORANGE = {255, 165, 0, 255};

/* The caller of the process owns these images. */
typedef struct {
    MvProcessRef self;
    MvImage *canvas, *stamp, *backup;
    const char *status;
} Editor;

/* Build all pixels in one buffer. This is faster than many set_pixel calls. */
static MvResult
checkerboard(MvImage *image)
{
    uint8_t pixels[TILE * TILE * 4];
    for (int y = 0; y < TILE; ++y) {
        for (int x = 0; x < TILE; ++x) {
            uint8_t *pixel = pixels + (y * TILE + x) * 4;
            pixel[0] = (x + y) % 2 * 255;
            pixel[1] = pixel[2] = pixel[3] = 255;
        }
    }
    return mv_image_set_pixels(image, (MvImageRegion){0, 0, TILE, TILE}, pixels, sizeof pixels);
}

/* Replace an owned image only after its new copy exists. */
static MvResult
replace_image(MvImage **target, const MvImage *source, MvImageRegion region)
{
    MvImage *copy = NULL;
    MvResult result = mv_image_crop(source, region, &copy);
    if (result == MV_OK) {
        mv_image_destroy(*target);
        *target = copy;
    }
    return result;
}

static void
save(Editor *editor)
{
    const char *reason = NULL;
    if (mv_image_save(editor->canvas, FILE_NAME, &reason) == MV_OK) {
        editor->status = "Saved " FILE_NAME;
        puts(editor->status);
    } else {
        editor->status = "Could not save the image";
        puts(reason);
    }
    fflush(stdout);
}

static MvStepResult
editor_step(MvContext *ctx, MvProcessId id, void *user)
{
    (void)id;
    Editor *editor = user;
    int mouse_x = 0, mouse_y = 0;
    mv_mouse_position(&mouse_x, &mouse_y);
    int x = mouse_x < 0 ? -1 : mouse_x / SCALE;
    int y = mouse_y < 0 ? -1 : mouse_y / SCALE;
    int inside = x >= 0 && x < SIZE && y >= 0 && y < SIZE;
    MvImageRegion whole = {0, 0, SIZE, SIZE};
    MvResult result = MV_OK;

    if (inside && mv_mouse_down(MV_MOUSE_LEFT))
        result = mv_image_set_pixel(editor->canvas, x, y, ORANGE);
    if (result == MV_OK && mv_key_pressed(MV_KEY_C)) {
        result = replace_image(&editor->backup, editor->canvas, whole);
        if (result == MV_OK) result = mv_image_clear(editor->canvas, BLACK);
    }
    if (result == MV_OK && mv_key_pressed(MV_KEY_U))
        result = mv_image_blit(editor->canvas, editor->backup, &(MvImageBlit){.mode = MV_IMAGE_BLIT_REPLACE});
    /* A crop region must fit in the image. A blit clips at the edges. */
    if (result == MV_OK && inside && x + TILE <= SIZE && y + TILE <= SIZE && mv_key_pressed(MV_KEY_X))
        result = replace_image(&editor->stamp, editor->canvas, (MvImageRegion){x, y, TILE, TILE});
    if (result == MV_OK && inside && mv_key_pressed(MV_KEY_SPACE))
        result = mv_image_blit(editor->canvas, editor->stamp, &(MvImageBlit){.x = x, .y = y});
    if (result != MV_OK) return MV_STEP_ERROR;
    /* Save once for each key press. Never write a file in every frame. */
    if (mv_key_pressed(MV_KEY_S)) save(editor);

    /* A C process clears its old commands itself. */
    if (mv_process_draw_clear(ctx, editor->self) != MV_OK ||
        mv_process_draw_image_region(ctx, editor->self, editor->canvas, whole,
                                     (MvImageTransform){.scale = SCALE}) != MV_OK ||
        mv_process_draw_text(ctx, editor->self, editor->status, 6, SIZE * SCALE + 8, 10, WHITE) != MV_OK)
        return MV_STEP_ERROR;
    return MV_STEP_YIELD;
}

int
main(void)
{
    MvContext *ctx = mv_context_create(60, 5);
    if (!ctx) return 1;
    if (!mv_window_open(SIZE * SCALE, SIZE * SCALE + 28, "Pixel editor")) {
        mv_context_destroy(ctx);
        return 1;
    }

    Editor editor = {.status = HELP};
    MvProcessId id;
    int ok = mv_image_create(SIZE, SIZE, BLACK, &editor.canvas) == MV_OK &&
             mv_image_clone(editor.canvas, &editor.backup) == MV_OK &&
             mv_image_create(TILE, TILE, BLACK, &editor.stamp) == MV_OK &&
             checkerboard(editor.stamp) == MV_OK &&
             mv_image_blit(editor.canvas, editor.stamp, NULL) == MV_OK &&
             mv_process_spawn(ctx, 0, 0, editor_step, NULL, &editor, &id) == MV_OK &&
             mv_process_ref_create(ctx, id, &editor.self) == MV_OK;

    double previous = mv_platform_time();
    int quit = 0;
    while (ok && !quit && mv_process_count(ctx) && !mv_window_should_close()) {
        double now = mv_platform_time();
        unsigned steps;
        ok = mv_context_advance(ctx, now - previous, &steps) == MV_OK;
        previous = now;
        for (unsigned i = 0; ok && !quit && i < steps; ++i) {
            mv_input_tick();
            quit = mv_window_escape_down() || mv_key_pressed(MV_KEY_ESCAPE);
            if (!quit) ok = mv_process_tick(ctx) == MV_OK;
        }
        mv_window_begin(BLACK);
        ok = mv_window_draw_process_graphics(ctx) && ok;
        mv_window_end();
    }

    /* Release every image before the window closes. */
    mv_context_destroy(ctx);
    mv_image_destroy(editor.stamp);
    mv_image_destroy(editor.backup);
    mv_image_destroy(editor.canvas);
    mv_window_close();
    return ok ? 0 : 1;
}
