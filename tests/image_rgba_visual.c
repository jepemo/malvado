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
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "malvado/platform.h"
#include "malvado/camera.h"
#include "raylib.h"

void malvado_test_indexed_texture_refresh_failures(unsigned count);
unsigned malvado_test_indexed_texture_refresh_attempts(void);
unsigned malvado_test_indexed_texture_refresh_warnings(void);

static int
screen_has_color(Color target)
{
    Image screen = LoadImageFromScreen();
    assert(screen.data);
    int found = 0;
    for (int y = 0; y < screen.height && !found; ++y) {
        for (int x = 0; x < screen.width; ++x) {
            Color pixel = GetImageColor(screen, x, y);
            if (pixel.r == target.r && pixel.g == target.g && pixel.b == target.b) {
                found = 1;
                break;
            }
        }
    }
    UnloadImage(screen);
    return found;
}

static MvStepResult idle(MvContext *ctx, MvProcessId id, void *user)
{
    (void)ctx;
    (void)id;
    (void)user;
    return MV_STEP_YIELD;
}

static void owner_released(void *data)
{
    ++*(int *)data;
}

int
main(void)
{
    const uint8_t pixels[] = {255, 0, 0, 255, 0, 0, 0, 0,
                              0, 255, 0, 255, 0, 0, 255, 255};
    assert(!mv_image_from_rgba(2, 2, pixels, sizeof(pixels)));
    assert(mv_window_open(64, 64, "RGBA image"));
    assert(!mv_image_from_rgba(0, 2, pixels, sizeof(pixels)));
    assert(!mv_image_from_rgba(INT_MAX, 2, pixels, sizeof(pixels)));
    assert(!mv_image_from_rgba(2, 2, NULL, sizeof(pixels)));
    assert(!mv_image_from_rgba(2, 2, pixels, sizeof(pixels) - 1));
    Image source = {.data = (void *)pixels, .width = 2, .height = 2,
                    .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    int png_size = 0;
    unsigned char *png = ExportImageToMemory(source, ".png", &png_size);
    assert(png && png_size > 24);
    MvColor source_colors[] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}};
    MvPalette *source_palette = NULL;
    assert(mv_palette_create(source_colors, 3, &source_palette) == MV_OK);
    MvImage *indexed = NULL;
    char diagnostic[128];
    assert(mv_image_from_indexed_png(png, (size_t)png_size, source_palette, &indexed,
                                     diagnostic, sizeof(diagnostic)) == MV_OK);
    assert(indexed && mv_image_width(indexed) == 2 && mv_image_height(indexed) == 2);
    const uint8_t partial_pixel[]={255,0,0,128};
    Image partial_image={.data=(void *)partial_pixel,.width=1,.height=1,.mipmaps=1,
                         .format=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    int partial_size=0;
    unsigned char *partial_png=ExportImageToMemory(partial_image,".png",&partial_size);
    assert(partial_png && partial_size > 24);
    MvImage *rejected=NULL;
    assert(mv_image_from_indexed_png(partial_png,(size_t)partial_size,source_palette,
        &rejected,diagnostic,sizeof(diagnostic))==MV_INVALID_ARGUMENT);
    assert(!rejected && strstr(diagnostic,"partial alpha") && strstr(diagnostic,"(0,0)"));
    MemFree(partial_png);
    MvColor duplicate_colors[]={{255,0,0,255},{255,0,0,0}};
    MvPalette *duplicate_palette=NULL;
    assert(mv_palette_create(duplicate_colors,2,&duplicate_palette)==MV_OK);
    assert(mv_image_from_indexed_png(png,(size_t)png_size,duplicate_palette,&rejected,
        diagnostic,sizeof(diagnostic))==MV_INVALID_ARGUMENT);
    assert(strstr(diagnostic,"duplicate RGB"));
    assert(mv_palette_release(duplicate_palette)==MV_OK);
    assert(!mv_image_from_png(NULL, (size_t)png_size));
    assert(!mv_image_from_png(png, SIZE_MAX));
    for (int size = 0; size < 24; ++size)
        assert(!mv_image_from_png(png, (size_t)size));
    unsigned char saved = png[0];
    png[0] = 0;
    assert(!mv_image_from_png(png, (size_t)png_size));
    png[0] = saved;
    saved = png[16];
    png[16] = 1;
    assert(!mv_image_from_png(png, (size_t)png_size));
    png[16] = saved;
    MvImage *decoded = mv_image_from_png(png, (size_t)png_size);
    assert(decoded && mv_image_width(decoded) == 2 && mv_image_height(decoded) == 2);
    MemFree(png);
    assert(!mv_image_retain(NULL));
    assert(mv_image_retain(decoded));
    mv_image_destroy(decoded);
    assert(mv_image_width(decoded) == 2);

    MvImage *image = mv_image_from_rgba(2, 2, pixels, sizeof(pixels));
    assert(image && mv_image_width(image) == 2 && mv_image_height(image) == 2);
    MvContext *ctx = mv_context_create(60, 4), *other = mv_context_create(60, 4);
    MvProcessId id;
    MvProcessRef ref;
    assert(ctx && other);
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &ref) == MV_OK);
    assert(mv_process_image_palette_set(ctx, ref, source_palette) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_palette_set(ctx, ref, NULL) == MV_OK);
    MvColor remap_colors[] = {{255, 255, 0, 255}, {0, 255, 255, 120}, {255, 0, 255, 255}};
    MvPalette *remap = NULL;
    assert(mv_palette_create(remap_colors, 3, &remap) == MV_OK);
    MvImageGraphic indexed_graph = {indexed, {0, 0, 2, 2}, 0, 0};
    assert(mv_process_image_set(ctx, ref, indexed_graph) == MV_OK);
    MvProcessId shared_default_id;
    MvProcessRef shared_default_ref;
    assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&shared_default_id)==MV_OK);
    assert(mv_process_ref_create(ctx,shared_default_id,&shared_default_ref)==MV_OK);
    assert(mv_process_image_set(ctx,shared_default_ref,indexed_graph)==MV_OK);
    assert(mv_process_set_position(ctx,shared_default_ref,10,0)==MV_OK);
    assert(mv_palette_set(source_palette,0,(MvColor){255,255,0,255})==MV_OK);
    mv_window_begin((MvColor){0,0,0,255});
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_flush();
    Image default_screen=LoadImageFromScreen();
    int default_yellow_pixels=0;
    for (int y=0;y<default_screen.height;++y) for (int x=0;x<default_screen.width;++x) {
        Color pixel=GetImageColor(default_screen,x,y);
        if (pixel.r>240 && pixel.g>240 && pixel.b<10) ++default_yellow_pixels;
    }
    assert(default_yellow_pixels>0);
    UnloadImage(default_screen);
    mv_window_end();
    assert(mv_palette_set(source_palette,0,source_colors[0])==MV_OK);
    assert(mv_process_image_palette_set(ctx, ref, remap) == MV_OK);
    MvPalette *borrowed = NULL;
    assert(mv_process_image_palette_get(ctx, ref, &borrowed) == MV_OK && borrowed == remap);
    assert(mv_process_set_position(ctx, ref, 8, 8) == MV_OK);
    assert(mv_process_set_scale(ctx, ref, 8) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 128, 255, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, .5) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_ADD) == MV_OK);
    assert(mv_process_draw_image_region(ctx, ref, indexed, (MvImageRegion){0, 0, 1, 1},
        (MvImageTransform){36, 8, 0, 0, 8, 0}) == MV_OK);
    mv_window_begin((MvColor){10, 20, 30, 255});
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_flush();
    Image mixed = LoadImageFromScreen();
    int sx = mixed.width / 64, sy = mixed.height / 64;
    Color pixel = GetImageColor(mixed, 15 * sx, 12 * sy);
    assert(abs(pixel.r - 138) <= 1 && abs(pixel.g - 84) <= 1 && pixel.b == 30);
    pixel = GetImageColor(mixed, 16 * sx, 12 * sy);
    assert(pixel.r == 10 && pixel.g == 20 && pixel.b == 30);
    pixel = GetImageColor(mixed, 12 * sx, 20 * sy);
    assert(pixel.r == 10 && abs(pixel.g - 50) <= 1 && abs(pixel.b - 90) <= 1);
    pixel = GetImageColor(mixed, 40 * sx, 12 * sy);
    assert(abs(pixel.r - 138) <= 1 && pixel.g == 20 && pixel.b == 30);
    UnloadImage(mixed);
    mv_window_end();
    assert(mv_process_draw_clear(ctx, ref) == MV_OK);
    assert(mv_process_set_tint(ctx, ref, (MvColor){255, 255, 255, 255}) == MV_OK);
    assert(mv_process_set_alpha(ctx, ref, 1) == MV_OK);
    assert(mv_process_set_blend(ctx, ref, MV_BLEND_ALPHA) == MV_OK);
    mv_window_begin((MvColor){0,0,0,255});
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_flush();
    Image indexed_screen=LoadImageFromScreen();
    int yellow_seen=0;
    for (int y=0;y<indexed_screen.height;++y) for (int x=0;x<indexed_screen.width;++x) {
        Color pixel=GetImageColor(indexed_screen,x,y);
        if (pixel.r>240 && pixel.g>240 && pixel.b<10) yellow_seen=1;
    }
    assert(yellow_seen);
    UnloadImage(indexed_screen);
    mv_window_end();
    assert(mv_palette_set(remap,0,(MvColor){123,45,67,255})==MV_OK);
    malvado_test_indexed_texture_refresh_failures(1);
    mv_window_begin((MvColor){0,0,0,255});
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_window_draw_process_graphics(ctx));
    assert(malvado_test_indexed_texture_refresh_attempts()==1);
    assert(malvado_test_indexed_texture_refresh_warnings()==1);
    mv_window_flush();
    assert(screen_has_color((Color){255,255,0,255})); /* Previous snapshot stays drawable. */
    mv_window_end();
    mv_window_begin((MvColor){0,0,0,255});
    assert(mv_window_draw_process_graphics(ctx));
    assert(malvado_test_indexed_texture_refresh_attempts()==2);
    assert(malvado_test_indexed_texture_refresh_warnings()==1);
    mv_window_flush();
    assert(screen_has_color((Color){123,45,67,255})); /* Next frame recovers. */
    mv_window_end();
    mv_window_begin((MvColor){0,0,0,255});
    assert(mv_window_draw_process_graphics(ctx));
    mv_window_flush();
    indexed_screen=LoadImageFromScreen();
    int magenta_seen=0;
    for (int y=0;y<indexed_screen.height;++y) for (int x=0;x<indexed_screen.width;++x) {
        Color pixel=GetImageColor(indexed_screen,x,y);
        if (pixel.r>240 && pixel.g<10 && pixel.b>240) magenta_seen=1;
    }
    assert(magenta_seen);
    UnloadImage(indexed_screen);
    mv_window_end();
    MvPalette *alternates[5]={remap};
    for (size_t i=1;i<5;++i) {
        MvColor colors[]={{(uint8_t)(20+i*20),10,30,255},{40,50,60,255},{70,80,90,255}};
        assert(mv_palette_create(colors,3,&alternates[i])==MV_OK);
    }
    MvProcessRef alternate_refs[5]={ref,shared_default_ref};
    MvProcessId alternate_ids[5]={id,shared_default_id};
    assert(mv_process_image_palette_set(ctx,alternate_refs[1],alternates[1])==MV_OK);
    for (size_t i=2;i<5;++i) {
        assert(mv_process_spawn(ctx,0,0,idle,NULL,NULL,&alternate_ids[i])==MV_OK);
        assert(mv_process_ref_create(ctx,alternate_ids[i],&alternate_refs[i])==MV_OK);
        assert(mv_process_image_set(ctx,alternate_refs[i],indexed_graph)==MV_OK);
    }
    for (size_t i=0;i<4;++i)
        assert(mv_process_image_palette_set(ctx,alternate_refs[i],alternates[i])==MV_OK);
    assert(mv_process_image_palette_set(ctx,alternate_refs[4],alternates[4])==MV_OUT_OF_MEMORY);
    assert(mv_process_image_palette_get(ctx,alternate_refs[4],&borrowed)==MV_OK && borrowed==NULL);
    assert(mv_process_image_palette_set(ctx,alternate_refs[0],NULL)==MV_OK);
    assert(mv_process_image_palette_set(ctx,alternate_refs[4],alternates[4])==MV_OK);
    assert(mv_process_image_palette_set(ctx,alternate_refs[0],alternates[0])==MV_OUT_OF_MEMORY);
    int cache_process_killed=0;
    assert(mv_process_kill(ctx,alternate_refs[1],&cache_process_killed)==MV_OK && cache_process_killed);
    assert(mv_process_tick(ctx)==MV_OK);
    assert(mv_process_image_palette_set(ctx,alternate_refs[0],alternates[0])==MV_OK);
    /* The second image is full. A failed animated swap must free the first
     * image's tentative lease and preserve both old leases. */
    unsigned char *again = ExportImageToMemory(source, ".png", &png_size);
    assert(again);
    MvImage *first;
    assert(mv_image_from_indexed_png(again, (size_t)png_size, source_palette, &first,
        diagnostic, sizeof(diagnostic)) == MV_OK);
    MemFree(again);
    MvProcessRef animation;
    MvProcessId animation_id;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &animation_id) == MV_OK);
    assert(mv_process_ref_create(ctx, animation_id, &animation) == MV_OK);
    MvImageAnimationFrame frames[] = {
        {{first, {0, 0, 2, 2}, 0, 0}, 50000}, {indexed_graph, 50000}
    };
    assert(mv_process_image_animation_set(ctx, animation, frames, 2, 1, 60) == MV_OK);
    assert(mv_process_image_palette_set(ctx, animation, alternates[0]) == MV_OK);
    assert(mv_process_image_palette_set(ctx, animation, alternates[1]) == MV_OUT_OF_MEMORY);
    assert(mv_process_image_palette_get(ctx, animation, &borrowed) == MV_OK && borrowed == alternates[0]);
    MvProcessRef probes[3];
    for (size_t i = 0; i < 3; ++i) {
        MvProcessId probe;
        assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &probe) == MV_OK);
        assert(mv_process_ref_create(ctx, probe, &probes[i]) == MV_OK);
        assert(mv_process_image_set(ctx, probes[i], frames[0].graphic) == MV_OK);
        assert(mv_process_image_palette_set(ctx, probes[i], alternates[i + 2]) == MV_OK);
    }
    for (size_t i = 0; i < 3; ++i) assert(mv_process_tick(ctx) == MV_OK);
    MvImageGraphic selected;
    int selected_present;
    assert(mv_process_image_get(ctx, animation, &selected, &selected_present) == MV_OK &&
        selected_present && selected.image == indexed);
    assert(mv_process_set_position(ctx, animation, 36, 36) == MV_OK);
    assert(mv_process_set_scale(ctx, animation, 6) == MV_OK);
    const MvSignal signals[] = {MV_SIGNAL_SLEEP, MV_SIGNAL_FREEZE};
    for (size_t i = 0; i < 2; ++i) {
        assert(mv_process_signal(ctx, animation_id, signals[i], 0) == MV_OK);
        assert(mv_process_tick(ctx) == MV_OK);
        assert(mv_process_image_palette_get(ctx, animation, &borrowed) == MV_OK && borrowed == alternates[0]);
        mv_window_begin((MvColor){0, 0, 0, 255});
        assert(mv_window_draw_process_graphics(ctx));
        mv_window_flush();
        Image capture = LoadImageFromScreen();
        Color sample = GetImageColor(capture, 38 * capture.width / 64, 38 * capture.height / 64);
        assert(sample.r == (i ? 123 : 0) && sample.g == (i ? 45 : 0) && sample.b == (i ? 67 : 0));
        UnloadImage(capture);
        mv_window_end();
    }
    assert(mv_process_graphic_clear(ctx, animation) == MV_OK);
    for (size_t i = 0; i < 3; ++i) assert(mv_process_graphic_clear(ctx, probes[i]) == MV_OK);
    mv_image_destroy(first);
    for (size_t i=0;i<5;++i) {
        if (i!=1) assert(mv_process_graphic_clear(ctx,alternate_refs[i])==MV_OK);
        assert(mv_palette_release(alternates[i])==MV_OK);
    }
    assert(mv_process_image_palette_get(ctx,ref,&borrowed)==MV_OK && borrowed==NULL);
    mv_image_destroy(indexed);
    assert(mv_palette_release(source_palette) == MV_OK);
    MvImageGraphic graph = {decoded, {0, 0, 2, 2}, 0.5, 0}, out = {0};
    int present = 42;
    assert(mv_process_image_get(ctx, ref, &out, &present) == MV_OK && !present);
    assert(mv_process_image_set(other, ref, graph) == MV_INVALID_ARGUMENT);
    int released = 0;
    assert(mv_process_image_set_owned(other, ref, graph, &released, owner_released) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_set_owned(ctx, ref, graph, &released, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_set_owned(ctx, ref, graph, NULL, owner_released) == MV_INVALID_ARGUMENT);
    assert(released == 0);
    assert(mv_process_image_set_owned(ctx, ref, graph, &released, owner_released) == MV_OK);
    MvPalette *ordinary_palette=NULL;
    assert(mv_palette_create(source_colors,3,&ordinary_palette)==MV_OK);
    assert(mv_process_image_palette_set(ctx,ref,ordinary_palette)==MV_INVALID_ARGUMENT);
    assert(mv_process_image_palette_get(ctx,ref,&borrowed)==MV_OK && borrowed==NULL);
    assert(mv_palette_release(ordinary_palette)==MV_OK);
    mv_image_destroy(decoded); /* Only the process now retains this texture. */
    assert(mv_process_image_get(ctx, ref, &out, &present) == MV_OK && present);
    assert(out.image == graph.image && out.pivot_x == 0.5 && out.region.width == 2);
    MvImageGraphic invalid = graph;
    invalid.pivot_x = NAN;
    assert(mv_process_image_set(ctx, ref, invalid) == MV_INVALID_ARGUMENT);
    invalid = graph;
    invalid.region.width = 3;
    assert(mv_process_image_set(ctx, ref, invalid) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_get(ctx, ref, NULL, &present) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_get(ctx, ref, &out, &present) == MV_OK && present && out.region.width == 2);
    MvGraphic primitive;
    assert(mv_process_graphic_get(ctx, ref, &primitive, &present) == MV_OK && !present);
    assert(mv_process_image_palette_set(ctx, ref, remap) == MV_INVALID_ARGUMENT);
    assert(mv_process_image_palette_set(ctx, ref, NULL) == MV_OK);
    assert(mv_process_set_position(ctx, ref, 40, 10) == MV_OK);
    assert(mv_process_set_scale(ctx, ref, 10) == MV_OK);
    MvCameraViewport region = {30, 10, 10, 20};
    assert(mv_process_region_set(ctx, ref, &region) == MV_OK);
    assert(mv_process_scroll_set(ctx, ref, 2, 0) == MV_OK);
    MvProcessId target_id;
    MvProcessRef target;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &target_id) == MV_OK);
    assert(mv_process_ref_create(ctx, target_id, &target) == MV_OK);
    MvGraphic target_graph = {.color = {0, 0, 255, 255}};
    assert(mv_graphic_circle(1, &target_graph.shape));
    assert(mv_process_graphic_set(ctx, target, target_graph) == MV_OK);
    assert(mv_process_set_position(ctx, target, 35, 15) == MV_OK);
    int overlap;
    assert(mv_process_collider_test(ctx, ref, target, &overlap) == MV_OK && overlap);
    assert(mv_process_set_position(ctx, ref, 60, 10) == MV_OK);
    assert(mv_process_collider_test(ctx, ref, target, &overlap) == MV_OK && !overlap);
    assert(mv_process_set_position(ctx, ref, 40, 10) == MV_OK);
    assert(mv_process_set_z(ctx, ref, 1) == MV_OK);
    assert(mv_process_signal(ctx, id, MV_SIGNAL_SLEEP, 0) == MV_OK);
    mv_window_begin((MvColor){30, 40, 50, 255});
    assert(mv_window_draw_process_graphics(ctx));
    Image sleeping = LoadImageFromScreen();
    Color hidden = GetImageColor(sleeping, 32 * sleeping.width / 64, 15 * sleeping.height / 64);
    assert(hidden.r == 30 && hidden.g == 40 && hidden.b == 50);
    UnloadImage(sleeping);
    mv_window_end();
    assert(mv_process_signal(ctx, id, MV_SIGNAL_FREEZE, 0) == MV_OK);
    mv_window_begin((MvColor){30, 40, 50, 255});
    assert(mv_window_draw_process_graphics(ctx));
    assert(mv_process_graphic_clear(ctx, ref) == MV_OK);
    assert(released == 1);
    assert(mv_image_draw_region(image, (MvImageRegion){0, 0, 2, 2},
                                (MvImageTransform){10, 10, 0, 0, 10, 0}));
    mv_window_flush();
    Image screen = LoadImageFromScreen();
    assert(screen.data);
    int w = screen.width, h = screen.height;
    Color red = GetImageColor(screen, 15 * w / 64, 15 * h / 64);
    Color clear = GetImageColor(screen, 25 * w / 64, 15 * h / 64);
    Color green = GetImageColor(screen, 15 * w / 64, 25 * h / 64);
    Color process_red = GetImageColor(screen, 35 * w / 64, 15 * h / 64);
    assert(process_red.r > 240 && process_red.g < 10 && process_red.b < 10);
    Color clipped = GetImageColor(screen, 45 * w / 64, 15 * h / 64);
    assert(clipped.r == 30 && clipped.g == 40 && clipped.b == 50);
    Color blue = GetImageColor(screen, 25 * w / 64, 25 * h / 64);
    assert(red.r > 240 && red.g < 10 && red.b < 10);
    assert(clear.r == 30 && clear.g == 40 && clear.b == 50);
    assert(green.g > 240 && green.r < 10 && green.b < 10);
    assert(blue.b > 240 && blue.r < 10 && blue.g < 10);
    UnloadImage(screen);
    mv_window_end();
    assert(mv_process_graphic_clear(ctx, ref) == MV_OK);
    assert(mv_process_image_get(ctx, ref, &out, &present) == MV_OK && !present);
    graph.image = image;
    assert(mv_process_image_set_owned(ctx, ref, graph, &released, owner_released) == MV_OK);
    mv_image_destroy(image);
    int killed;
    assert(mv_process_kill(ctx, ref, &killed) == MV_OK && killed);
    assert(mv_process_tick(ctx) == MV_OK);
    assert(mv_process_image_get(ctx, ref, &out, &present) == MV_NOT_FOUND);
    assert(released == 2);
    image = mv_image_from_rgba(2, 2, pixels, sizeof(pixels));
    assert(image);
    graph.image = image;
    assert(mv_process_image_set_owned(ctx, target, graph, &released, owner_released) == MV_OK);
    assert(mv_process_graphic_set(ctx, target, target_graph) == MV_OK && released == 3);
    assert(mv_process_image_set_owned(ctx, target, graph, &released, owner_released) == MV_OK);
    mv_image_destroy(image);
    mv_context_destroy(ctx);
    assert(released == 4);
    mv_context_destroy(other);
    mv_window_close();
    return 0;
}
