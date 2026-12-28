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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "malvado/platform.h"
#include "raylib.h"

unsigned malvado_test_image_uploads(void);
int malvado_test_texture_limit(int limit);

static const MvColor BLACK_COLOR = {0, 0, 0, 255}, RED_COLOR = {255, 0, 0, 255};
static const MvColor GREEN_COLOR = {0, 255, 0, 255}, BLUE_COLOR = {0, 0, 255, 255};
static const char *directory;

static MvStepResult
idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx; (void)id; (void)user;
    return MV_STEP_YIELD;
}

static int
same_color(MvColor a, MvColor b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static void
expect_screen(Image screen, int x, int y, MvColor expected)
{
    Color actual = GetImageColor(screen, x * screen.width / 64, y * screen.height / 64);
    if (actual.r != expected.r || actual.g != expected.g || actual.b != expected.b) {
        fprintf(stderr, "screen (%d, %d): got %u,%u,%u, expected %u,%u,%u\n", x, y,
                actual.r, actual.g, actual.b, expected.r, expected.g, expected.b);
        assert(!"wrong screen color");
    }
}

static void
expect_pixel(const MvImage *image, int x, int y, MvColor expected)
{
    MvColor actual;
    assert(mv_image_get_pixel(image, x, y, &actual) == MV_OK);
    if (!same_color(actual, expected)) {
        fprintf(stderr, "pixel (%d, %d): got %u,%u,%u,%u\n", x, y, actual.r, actual.g, actual.b, actual.a);
        assert(!"wrong image pixel");
    }
}

static uint64_t
live_textures(void)
{
    MvPlatformDiagnosticSnapshot snapshot = {.size = sizeof(snapshot), .version = 1};
    assert(mv_platform_diagnostic_snapshot(&snapshot) == MV_OK);
    return snapshot.textures;
}

static void
invalid_input(void)
{
    MvImage *marker = (MvImage *)&marker, *out = marker;
    assert(mv_image_create(0, 1, RED_COLOR, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_create(1, 8193, RED_COLOR, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_create(INT_MAX, INT_MAX, RED_COLOR, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_create(1, 1, RED_COLOR, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_image_clone(NULL, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_mutable_from_png(NULL, 4, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_mutable_from_png((const uint8_t *)"not a PNG", 9, &out) == MV_INVALID_ARGUMENT);
    assert(!mv_image_is_mutable(NULL));

    MvImage *image;
    assert(mv_image_create(4, 3, BLUE_COLOR, &image) == MV_OK && mv_image_is_mutable(image));
    assert(mv_image_crop(image, (MvImageRegion){0, 0, 5, 1}, &out) == MV_INVALID_ARGUMENT);
    assert(mv_image_crop(image, (MvImageRegion){0, 0, 0, 0}, &out) == MV_INVALID_ARGUMENT);
    assert(out == marker);
    MvColor color = {1, 2, 3, 4};
    assert(mv_image_get_pixel(image, 4, 0, &color) == MV_INVALID_ARGUMENT);
    assert(mv_image_get_pixel(image, 0, -1, &color) == MV_INVALID_ARGUMENT);
    assert(mv_image_get_pixel(NULL, 0, 0, &color) == MV_INVALID_ARGUMENT);
    assert(mv_image_get_pixel(image, 0, 0, NULL) == MV_INVALID_ARGUMENT);
    assert(same_color(color, (MvColor){1, 2, 3, 4}));
    assert(mv_image_set_pixel(image, 0, 3, RED_COLOR) == MV_INVALID_ARGUMENT);
    assert(mv_image_clear(NULL, RED_COLOR) == MV_INVALID_ARGUMENT);
    assert(mv_image_fill(image, (MvImageRegion){1, 1, 4, 1}, RED_COLOR) == MV_INVALID_ARGUMENT);
    uint8_t bytes[49] = {0};
    MvImageRegion all = {0, 0, 4, 3};
    assert(mv_image_get_pixels(image, all, bytes, 47) == MV_BUFFER_TOO_SMALL && !bytes[2]);
    assert(mv_image_get_pixels(image, all, NULL, 48) == MV_INVALID_ARGUMENT);
    assert(mv_image_set_pixels(image, all, bytes, 47) == MV_INVALID_ARGUMENT);
    assert(mv_image_set_pixels(image, all, bytes, 49) == MV_INVALID_ARGUMENT);
    assert(mv_image_set_pixels(image, all, NULL, 48) == MV_INVALID_ARGUMENT);
    MvImageBlit options = {.source = {0, 0, 5, 3}};
    assert(mv_image_blit(image, image, &options) == MV_INVALID_ARGUMENT);
    options = (MvImageBlit){.mode = (MvImageBlitMode)2};
    assert(mv_image_blit(image, image, &options) == MV_INVALID_ARGUMENT);
    assert(mv_image_blit(NULL, image, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_image_blit(image, NULL, NULL) == MV_INVALID_ARGUMENT);
    uint8_t *encoded = bytes;
    size_t length = 7;
    assert(mv_image_encode(image, (MvImageFormat)1, &encoded, &length) == MV_INVALID_ARGUMENT);
    assert(mv_image_encode(NULL, MV_IMAGE_FORMAT_PNG, &encoded, &length) == MV_INVALID_ARGUMENT);
    assert(encoded == bytes && length == 7);
    for (int y = 0; y < 3; ++y) for (int x = 0; x < 4; ++x) expect_pixel(image, x, y, BLUE_COLOR);
    mv_image_destroy(image);
}

static void
edits(void)
{
    MvImage *image, *copy, *crop;
    assert(mv_image_create(4, 3, (MvColor){0, 0, 0, 0}, &image) == MV_OK);
    const uint8_t two[] = {1, 0, 2, 3, 4, 5, 6, 0};
    assert(mv_image_set_pixels(image, (MvImageRegion){1, 2, 2, 1}, two, sizeof(two)) == MV_OK);
    expect_pixel(image, 1, 2, (MvColor){1, 0, 2, 3});
    expect_pixel(image, 2, 2, (MvColor){4, 5, 6, 0});
    assert(mv_image_clone(image, &copy) == MV_OK && mv_image_is_mutable(copy));
    assert(mv_image_crop(image, (MvImageRegion){1, 1, 3, 2}, &crop) == MV_OK);
    assert(mv_image_width(crop) == 3 && mv_image_height(crop) == 2);
    assert(mv_image_clear(image, RED_COLOR) == MV_OK);
    expect_pixel(copy, 1, 2, (MvColor){1, 0, 2, 3});
    expect_pixel(crop, 0, 1, (MvColor){1, 0, 2, 3});
    uint8_t read[sizeof(two)];
    assert(mv_image_get_pixels(crop, (MvImageRegion){0, 1, 2, 1}, read, sizeof(read)) == MV_OK);
    assert(!memcmp(read, two, sizeof(two)));

    /* The defaults draw the whole source at (0, 0) with alpha blending. */
    assert(mv_image_set_pixel(copy, 0, 0, (MvColor){0, 0, 255, 128}) == MV_OK);
    assert(mv_image_blit(image, copy, NULL) == MV_OK);
    expect_pixel(image, 0, 0, (MvColor){127, 0, 128, 255});
    expect_pixel(image, 2, 2, RED_COLOR);
    MvImageBlit replace = {-1, 0, {0, 0, 2, 1}, MV_IMAGE_BLIT_REPLACE};
    assert(mv_image_blit(image, copy, &replace) == MV_OK);
    expect_pixel(image, 0, 0, (MvColor){0, 0, 0, 0});
    expect_pixel(image, 1, 0, RED_COLOR);
    mv_image_destroy(image);
    mv_image_destroy(copy);
    mv_image_destroy(crop);
}

static Image
render(MvContext *ctx, const MvImage *image)
{
    mv_window_begin(BLACK_COLOR);
    mv_image_draw(image, 0, 0);
    assert(mv_image_draw_region(image, (MvImageRegion){0, 0, 4, 4}, (MvImageTransform){16, 0, 0, 0, 2, 0}));
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    assert(screen.data);
    mv_window_end();
    return screen;
}

/* Direct, region, process graph, animation frame, and stored command. */
static const int draw_positions[][2] = {{0, 0}, {16, 0}, {32, 0}, {48, 0}, {0, 32}};

static void
expect_all_paths(MvContext *ctx, const MvImage *image, MvColor expected)
{
    Image screen = render(ctx, image);
    for (size_t i = 0; i < sizeof(draw_positions) / sizeof(*draw_positions); ++i)
        expect_screen(screen, draw_positions[i][0] + 1, draw_positions[i][1] + 1, expected);
    UnloadImage(screen);
}

static void
draw_paths_and_uploads(void)
{
    MvImage *image;
    assert(mv_image_create(8, 8, BLUE_COLOR, &image) == MV_OK);
    MvContext *ctx = mv_context_create(60, 4);
    MvProcessRef graph, animated, command;
    MvProcessRef *refs[] = {&graph, &animated, &command};
    for (int i = 0; i < 3; ++i) {
        MvProcessId id;
        assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
        assert(mv_process_ref_create(ctx, id, refs[i]) == MV_OK);
    }
    MvImageGraphic graphic = {image, {0, 0, 8, 8}, 0, 0};
    assert(mv_process_image_set(ctx, graph, graphic) == MV_OK);
    assert(mv_process_set_position(ctx, graph, 32, 0) == MV_OK);
    MvImageAnimationFrame frame = {graphic, 1000000};
    assert(mv_process_image_animation_set(ctx, animated, &frame, 1, 1, 60) == MV_OK);
    assert(mv_process_set_position(ctx, animated, 48, 0) == MV_OK);
    assert(mv_process_draw_image_region(ctx, command, image, (MvImageRegion){0, 0, 8, 8},
        (MvImageTransform){0, 32, 0, 0, 1, 0}) == MV_OK);

    unsigned uploads = malvado_test_image_uploads();
    expect_all_paths(ctx, image, BLUE_COLOR);
    assert(malvado_test_image_uploads() == uploads);
    /* Many edits need one upload. The next frames need none. */
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
        assert(mv_image_set_pixel(image, x, y, RED_COLOR) == MV_OK);
    assert(mv_image_fill(image, (MvImageRegion){0, 0, 8, 8}, GREEN_COLOR) == MV_OK);
    assert(malvado_test_image_uploads() == uploads);
    expect_all_paths(ctx, image, GREEN_COLOR);
    assert(malvado_test_image_uploads() == uploads + 1);
    expect_all_paths(ctx, image, GREEN_COLOR);
    assert(malvado_test_image_uploads() == uploads + 1);
    /* A frozen process keeps its graph and shows later edits. */
    assert(mv_process_signal(ctx, graph.id, MV_SIGNAL_FREEZE, 0) == MV_OK);
    assert(mv_image_clear(image, RED_COLOR) == MV_OK);
    expect_all_paths(ctx, image, RED_COLOR);
    assert(malvado_test_image_uploads() == uploads + 2);

    /* The graphs and the command keep the image after the caller releases it. */
    uint64_t textures = live_textures();
    mv_image_destroy(image);
    assert(live_textures() == textures);
    expect_all_paths(ctx, image, RED_COLOR);
    mv_context_destroy(ctx);
    assert(live_textures() == textures - 1);
}

static void
frame_boundary(void)
{
    MvImage *image, *copy, *fixed, *out = NULL;
    const uint8_t pixel[] = {9, 8, 7, 6};
    assert(mv_image_create(2, 2, BLUE_COLOR, &image) == MV_OK);
    fixed = mv_image_from_rgba(1, 1, pixel, sizeof(pixel));
    assert(fixed && !mv_image_is_mutable(fixed));
    assert(mv_image_clear(image, GREEN_COLOR) == MV_OK);
    uint8_t *bytes = NULL;
    size_t length = 0;
    mv_window_begin(BLACK_COLOR);
    MvImageRegion one = {0, 0, 1, 1};
    assert(mv_image_set_pixel(image, 0, 0, RED_COLOR) == MV_BUSY);
    assert(mv_image_clear(image, RED_COLOR) == MV_BUSY);
    assert(mv_image_fill(image, one, RED_COLOR) == MV_BUSY);
    assert(mv_image_set_pixels(image, one, pixel, 4) == MV_BUSY);
    assert(mv_image_blit(image, image, NULL) == MV_BUSY);
    assert(mv_image_clone(fixed, &out) == MV_BUSY && !out);
    assert(mv_image_crop(fixed, one, &out) == MV_BUSY && !out);
    assert(mv_image_encode(fixed, MV_IMAGE_FORMAT_PNG, &bytes, &length) == MV_BUSY && !bytes);
    const char *reason = NULL;
    assert(mv_image_save(fixed, "busy.png", &reason) == MV_BUSY && strstr(reason, "frame"));
    /* Reads and copies of a mutable image do not touch the GPU state. */
    expect_pixel(image, 0, 0, GREEN_COLOR);
    assert(mv_image_clone(image, &copy) == MV_OK);
    assert(mv_image_encode(image, MV_IMAGE_FORMAT_PNG, &bytes, &length) == MV_OK);
    unsigned uploads = malvado_test_image_uploads();
    mv_image_draw(image, 0, 0);
    assert(malvado_test_image_uploads() == uploads + 1);
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    expect_screen(screen, 1, 1, GREEN_COLOR);
    UnloadImage(screen);
    mv_window_end();
    mv_image_bytes_free(bytes);
    assert(mv_image_set_pixel(image, 0, 0, RED_COLOR) == MV_OK);
    /* Pixels that are not mutable are not readable or writable directly. */
    MvColor color;
    assert(mv_image_get_pixel(fixed, 0, 0, &color) == MV_INVALID_ARGUMENT);
    assert(mv_image_set_pixel(fixed, 0, 0, RED_COLOR) == MV_INVALID_ARGUMENT);
    assert(mv_image_blit(fixed, image, NULL) == MV_INVALID_ARGUMENT);
    mv_image_destroy(image);
    mv_image_destroy(copy);
    mv_image_destroy(fixed);
}

static uint8_t *
png_of(const void *pixels, int format, int *length)
{
    Image image = {.data = (void *)pixels, .width = 2, .height = 1, .mipmaps = 1, .format = format};
    uint8_t *png = ExportImageToMemory(image, ".png", length);
    assert(png);
    return png;
}

static void
source_formats(void)
{
    static const uint8_t gray[] = {10, 201}, gray_alpha[] = {10, 0, 201, 77};
    static const uint8_t rgb[] = {10, 20, 30, 201, 202, 203};
    static const uint8_t rgba[] = {10, 20, 30, 0, 201, 202, 203, 77};
    const struct { const uint8_t *pixels; int format; MvColor expected[2]; } cases[] = {
        {gray, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE, {{10, 10, 10, 255}, {201, 201, 201, 255}}},
        {gray_alpha, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA, {{10, 10, 10, 0}, {201, 201, 201, 77}}},
        {rgb, PIXELFORMAT_UNCOMPRESSED_R8G8B8, {{10, 20, 30, 255}, {201, 202, 203, 255}}},
        {rgba, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, {{10, 20, 30, 0}, {201, 202, 203, 77}}}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        int length;
        uint8_t *png = png_of(cases[i].pixels, cases[i].format, &length);
        MvImage *fixed = mv_image_from_png(png, (size_t)length), *images[2];
        assert(fixed && !mv_image_is_mutable(fixed));
        assert(mv_image_clone(fixed, &images[0]) == MV_OK);
        assert(mv_image_mutable_from_png(png, (size_t)length, &images[1]) == MV_OK);
        for (int j = 0; j < 2; ++j) {
            assert(mv_image_is_mutable(images[j]));
            for (int x = 0; x < 2; ++x) expect_pixel(images[j], x, 0, cases[i].expected[x]);
            mv_image_destroy(images[j]);
        }
        mv_image_destroy(fixed);
        MemFree(png);
    }
    /* Every 8-bit value must survive the GPU round trip. */
    uint8_t values[256 * 4], read[256 * 4];
    for (int i = 0; i < 1024; ++i) values[i] = (uint8_t)(i / 4 + i % 4 * 50);
    MvImage *fixed = mv_image_from_rgba(256, 1, values, sizeof(values)), *copy;
    assert(fixed && mv_image_clone(fixed, &copy) == MV_OK);
    assert(mv_image_get_pixels(copy, (MvImageRegion){0, 0, 256, 1}, read, sizeof(read)) == MV_OK);
    assert(!memcmp(values, read, sizeof(read)));
    mv_image_destroy(fixed);
    mv_image_destroy(copy);
}

static void
indexed_source(void)
{
    const uint8_t pixels[] = {255, 0, 0, 255, 0, 0, 0, 0};
    int length;
    uint8_t *png = png_of(pixels, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, &length);
    MvPalette *palette;
    MvImage *indexed, *copy;
    assert(mv_palette_create(&RED_COLOR, 1, &palette) == MV_OK);
    assert(mv_image_from_indexed_png(png, (size_t)length, palette, &indexed, NULL, 0) == MV_OK);
    MemFree(png);
    assert(!mv_image_is_mutable(indexed));
    assert(mv_image_set_pixel(indexed, 0, 0, BLUE_COLOR) == MV_INVALID_ARGUMENT);
    /* A copy uses the current palette without a draw, also inside a frame. */
    assert(mv_palette_set(palette, 0, GREEN_COLOR) == MV_OK);
    mv_window_begin(BLACK_COLOR);
    assert(mv_image_clone(indexed, &copy) == MV_OK);
    mv_window_end();
    expect_pixel(copy, 0, 0, GREEN_COLOR);
    expect_pixel(copy, 1, 0, (MvColor){0, 255, 0, 0});
    assert(mv_palette_set(palette, 0, BLUE_COLOR) == MV_OK);
    expect_pixel(copy, 0, 0, GREEN_COLOR);
    MvImageBlit options = {1, 0, {0, 0, 1, 1}, MV_IMAGE_BLIT_ALPHA};
    assert(mv_image_blit(copy, indexed, &options) == MV_OK);
    expect_pixel(copy, 1, 0, BLUE_COLOR);
    mv_image_destroy(copy);
    mv_image_destroy(indexed);
    assert(mv_palette_release(palette) == MV_OK);
}

static void
output_path(char *path, size_t size, const char *name)
{
    int length = snprintf(path, size, "%s/%s", directory, name);
    assert(length > 0 && (size_t)length < size);
}

/* A loaded file can be larger than a mutable image. Only its parts can be copied. */
static void
oversized_source(void)
{
    char path[1024];
    output_path(path, sizeof(path), "image-oversized-test.png");
    const int formats[] = {PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, PIXELFORMAT_UNCOMPRESSED_R8G8B8};
    if (malvado_test_texture_limit(0) < 8200) {
        puts("SKIP: oversized source, the device cannot hold the texture");
        return;
    }
    for (int i = 0; i < 2; ++i) {
        Image wide = GenImageColor(8200, 2, (Color){255, 0, 0, 255});
        ImageFormat(&wide, formats[i]);
        assert(ExportImage(wide, path));
        UnloadImage(wide);
        MvImage *source = mv_image_load(path), *out = NULL;
        assert(source && mv_image_width(source) == 8200);
        assert(mv_image_clone(source, &out) == MV_INVALID_ARGUMENT && !out);
        assert(mv_image_crop(source, (MvImageRegion){0, 0, 8193, 1}, &out) == MV_INVALID_ARGUMENT && !out);
        assert(mv_image_crop(source, (MvImageRegion){8190, 0, 10, 2}, &out) == MV_OK);
        expect_pixel(out, 9, 1, RED_COLOR);
        uint8_t *bytes;
        size_t length;
        assert(mv_image_encode(source, MV_IMAGE_FORMAT_PNG, &bytes, &length) == MV_OK);
        mv_image_bytes_free(bytes);
        mv_image_destroy(out);
        mv_image_destroy(source);
    }
    remove(path);
}

/* A blit fully outside the destination reads no source and uploads nothing. */
static void
clipped_blit(void)
{
    const uint8_t pixel[] = {255, 0, 0, 255};
    MvImage *image, *fixed = mv_image_from_rgba(1, 1, pixel, sizeof(pixel));
    assert(fixed && mv_image_create(4, 4, BLUE_COLOR, &image) == MV_OK);
    const int outside[][2] = {{4, 0}, {0, 4}, {-1, 0}, {0, -1}, {INT_MAX, 0}, {0, INT_MIN}};
    unsigned uploads = malvado_test_image_uploads();
    for (size_t i = 0; i < sizeof(outside) / sizeof(*outside); ++i) {
        MvImageBlit options = {outside[i][0], outside[i][1], {0}, MV_IMAGE_BLIT_REPLACE};
        assert(mv_image_blit(image, fixed, &options) == MV_OK);
    }
    mv_window_begin(BLACK_COLOR);
    mv_image_draw(image, 0, 0);
    mv_window_end();
    assert(malvado_test_image_uploads() == uploads);
    /* The other checks still apply. */
    MvImageBlit options = {4, 0, {0, 0, 2, 1}, MV_IMAGE_BLIT_REPLACE};
    assert(mv_image_blit(image, fixed, &options) == MV_INVALID_ARGUMENT);
    options.source.width = 1;
    assert(mv_image_blit(fixed, image, &options) == MV_INVALID_ARGUMENT);
    mv_window_begin(BLACK_COLOR);
    assert(mv_image_blit(image, fixed, &options) == MV_BUSY);
    mv_window_end();
    mv_image_destroy(image);
    mv_image_destroy(fixed);
}

/* A device can support smaller textures than the engine limit. */
static void
device_limit(void)
{
    MvImage *image, *out = NULL;
    assert(malvado_test_texture_limit(0) >= 64);
    assert(mv_image_create(8, 2, BLUE_COLOR, &image) == MV_OK);
    uint8_t *bytes;
    size_t length;
    assert(mv_image_encode(image, MV_IMAGE_FORMAT_PNG, &bytes, &length) == MV_OK);
    malvado_test_texture_limit(4);
    assert(mv_image_create(5, 1, BLUE_COLOR, &out) == MV_IO_ERROR);
    assert(mv_image_create(1, 5, BLUE_COLOR, &out) == MV_IO_ERROR);
    assert(mv_image_clone(image, &out) == MV_IO_ERROR);
    assert(mv_image_mutable_from_png(bytes, length, &out) == MV_IO_ERROR && !out);
    assert(mv_image_crop(image, (MvImageRegion){4, 0, 4, 2}, &out) == MV_OK);
    malvado_test_texture_limit(0);
    mv_image_bytes_free(bytes);
    mv_image_destroy(out);
    mv_image_destroy(image);
}

static void
save_and_cache(void)
{
    char path[1024];
    output_path(path, sizeof(path), "image-mutable-test.PNG");
    remove(path);
    const uint8_t pixels[] = {1, 2, 3, 0, 4, 5, 6, 7, 8, 9, 10, 255, 11, 12, 13, 128};
    MvImageRegion all = {0, 0, 2, 2};
    MvImage *image, *decoded;
    assert(mv_image_create(2, 2, RED_COLOR, &image) == MV_OK);
    assert(mv_image_set_pixels(image, all, pixels, sizeof(pixels)) == MV_OK);
    const char *reason = "unchanged";
    /* Export before any draw. The edits are not in the texture yet. */
    assert(mv_image_save(image, path, &reason) == MV_OK && !strcmp(reason, "unchanged"));
    int file_length;
    uint8_t *file = LoadFileData(path, &file_length), *bytes;
    size_t length;
    assert(mv_image_encode(image, MV_IMAGE_FORMAT_PNG, &bytes, &length) == MV_OK);
    assert(file && length == (size_t)file_length && !memcmp(file, bytes, length));
    assert(mv_image_mutable_from_png(bytes, length, &decoded) == MV_OK);
    uint8_t read[sizeof(pixels)];
    assert(mv_image_get_pixels(decoded, all, read, sizeof(read)) == MV_OK);
    assert(!memcmp(read, pixels, sizeof(read)));

    /* Mutable copies of one file are independent of the cached image. */
    MvImage *cached = mv_image_load(path), *same = mv_image_load(path), *first, *second;
    assert(cached && cached == same && !mv_image_is_mutable(cached));
    assert(mv_image_mutable_from_png(file, (size_t)file_length, &first) == MV_OK);
    assert(mv_image_mutable_from_png(file, (size_t)file_length, &second) == MV_OK);
    assert(first != second && first != cached);
    assert(mv_image_clear(first, GREEN_COLOR) == MV_OK);
    expect_pixel(second, 0, 1, (MvColor){8, 9, 10, 255});
    MvImage *copy;
    assert(mv_image_clone(cached, &copy) == MV_OK);
    expect_pixel(copy, 0, 1, (MvColor){8, 9, 10, 255});
    assert(mv_image_save(cached, path, NULL) == MV_OK);
    UnloadFileData(file);
    mv_image_bytes_free(bytes);
    mv_image_destroy(cached);
    mv_image_destroy(same);
    mv_image_destroy(first);
    mv_image_destroy(second);
    mv_image_destroy(copy);
    mv_image_destroy(decoded);

    assert(mv_image_save(image, NULL, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_image_save(NULL, path, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_image_save(image, "", &reason) == MV_INVALID_ARGUMENT && strstr(reason, "empty"));
    assert(mv_image_save(image, "image.jpg", &reason) == MV_INVALID_ARGUMENT && strstr(reason, ".png"));
    char missing[1024];
    output_path(missing, sizeof(missing), "missing-folder/image.png");
    assert(mv_image_save(image, missing, &reason) == MV_NOT_FOUND && strstr(reason, "folder"));
    assert(remove(path) == 0);
    mv_image_destroy(image);
}

int
main(int argc, char **argv)
{
    assert(argc == 2);
    directory = argv[1];
    MvImage *image = NULL;
    assert(mv_image_create(1, 1, RED_COLOR, &image) == MV_INVALID_ARGUMENT && !image);
    for (int run = 0; run < 2; ++run) {
        assert(mv_window_open(64, 64, "Mutable images"));
        invalid_input();
        edits();
        draw_paths_and_uploads();
        frame_boundary();
        source_formats();
        indexed_source();
        save_and_cache();
        oversized_source();
        clipped_blit();
        device_limit();
        assert(live_textures() == 0);
        mv_window_close();
    }
    return 0;
}
