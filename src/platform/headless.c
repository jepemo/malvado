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

#define _POSIX_C_SOURCE 199309L
#include "malvado/platform.h"
#include "log_internal.h"
#include "input_internal.h"
#include "render_internal.h"
#include "presentation_internal.h"
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

void
malvado_image_reload_complex(MvImage *image, int acquire)
{
    /* Headless sessions have no live texture replacement. */
    (void)image;
    (void)acquire;
}

int
malvado_image_reload_source(MvImage *image, const char *path)
{
    (void)image;
    (void)path;
    return 1;
}

int mv_window_open(int width, int height, const char *title)
{
    (void)width; (void)height; (void)title;
    return 0;
}
int mv_window_open_options(const MvWindowOptions *options)
{
    return options && options->width > 0 && options->height > 0 && options->title &&
           options->mode == MV_WINDOW_MODE_WINDOWED ? mv_window_open(options->width,
           options->height, options->title) : 0;
}
int mv_window_open_options_resizable(const MvWindowOptions *options, int resizable)
{
    (void)resizable;
    return mv_window_open_options(options);
}
int mv_window_open_game(const MvWindowOptions *window, const MvGameResolution *game)
{
    if (game && !mv_game_resolution_valid(game)) return 0;
    return game ? 0 : mv_window_open_options(window);
}
int mv_window_open_game_resizable(const MvWindowOptions *window,
                                  const MvGameResolution *game, int resizable)
{
    (void)resizable;
    return mv_window_open_game(window, game);
}
int mv_window_set_mode(MvWindowMode mode) { (void)mode; return 0; }
int mv_window_mode(MvWindowMode *mode) { (void)mode; return 0; }
MvResult
mv_platform_diagnostic_snapshot(MvPlatformDiagnosticSnapshot *out)
{
    if (!out || out->size != sizeof(*out) || out->version != 1)
        return MV_INVALID_ARGUMENT;
    *out = (MvPlatformDiagnosticSnapshot){
        .size = sizeof(*out), .version = 1
    };
    return MV_OK;
}
void mv_window_close(void) { mv_input_reset(); }
int mv_window_set_title(const char *title) { (void)title; return 0; }
int
mv_window_set_size(int width, int height)
{
    (void)width;
    (void)height;
    return 0;
}
int mv_window_size(int *width, int *height)
{
    if (!width || !height)
        return 0;
    *width = 0;
    *height = 0;
    return 0;
}
int mv_window_position(int *x, int *y) { (void)x; (void)y; return 0; }
int mv_window_set_position(int x, int y) { (void)x; (void)y; return 0; }
int mv_window_center(void) { return 0; }
int mv_window_state(MvWindowState *state) { (void)state; return 0; }
int mv_window_focused(void) { return -1; }
int mv_window_minimize(void) { return 0; }
int mv_window_maximize(void) { return 0; }
int mv_window_restore(void) { return 0; }
int mv_game_size(int *width, int *height)
{
    if (!width || !height) return 0;
    *width = 0;
    *height = 0;
    return 0;
}
int mv_window_to_game(double x, double y, double *game_x, double *game_y)
{
    (void)x; (void)y; (void)game_x; (void)game_y;
    return 0;
}
int mv_mouse_game_position(double *game_x, double *game_y)
{
    (void)game_x; (void)game_y;
    return 0;
}
int mv_window_should_close(void) { return 1; }
int mv_window_escape_down(void) { return 0; }
int mv_window_space_down(void) { return 0; }
int mv_key_down(MvKey key) { (void)key; return 0; }
int mv_mouse_position(int *x, int *y)
{
    if (!x || !y)
        return 0;
    *x = 0;
    *y = 0;
    return 0;
}
int mv_mouse_down(MvMouseButton button) { (void)button; return 0; }
int mv_pad_connected(int slot) { (void)slot; return 0; }
int mv_pad_button_down(int slot, MvPadButton button) { (void)slot; (void)button; return 0; }
float mv_pad_axis(int slot, MvPadAxis axis) { (void)slot; (void)axis; return 0; }
void mv_text_input_sample(uint32_t codepoint) { (void)codepoint; }
int mv_text_input_next(uint32_t *codepoint) { (void)codepoint; return 0; }
int mv_text_input_set_keyboard(int visible) { (void)visible; return 0; }
int mv_audio_open(void) { return 0; }
void mv_audio_close(void) {}
void malvado_platform_lua_log_level_set(int level) { (void)level; }
void malvado_platform_lua_log_level_reset(void) {}
MvSound *mv_sound_load(const char *path) { (void)path; return NULL; }
MvSound *mv_sound_clone(const MvSound *sound) { (void)sound; return NULL; }
void mv_sound_destroy(MvSound *sound) { (void)sound; }
int mv_sound_play(MvSound *sound) { (void)sound; return 0; }
int mv_sound_stop(MvSound *sound) { (void)sound; return 0; }
int mv_sound_pause(MvSound *sound) { (void)sound; return 0; }
int mv_sound_resume(MvSound *sound) { (void)sound; return 0; }
int mv_sound_playing(const MvSound *sound) { (void)sound; return 0; }
int mv_sound_set_volume(MvSound *sound, float volume) { (void)sound; (void)volume; return 0; }
MvMusic *mv_music_load(const char *path, int loop) { (void)path; (void)loop; return NULL; }
void mv_music_destroy(MvMusic *music) { (void)music; }
int mv_music_play(MvMusic *music) { (void)music; return 0; }
int mv_music_update(MvMusic *music) { (void)music; return 0; }
int mv_music_stop(MvMusic *music) { (void)music; return 0; }
int mv_music_pause(MvMusic *music) { (void)music; return 0; }
int mv_music_resume(MvMusic *music) { (void)music; return 0; }
int mv_music_playing(const MvMusic *music) { (void)music; return 0; }
int mv_music_set_volume(MvMusic *music, float volume) { (void)music; (void)volume; return 0; }
void mv_window_begin(MvColor color) { (void)color; }
int mv_window_clip_begin(int x, int y, int width, int height)
{
    (void)x; (void)y; (void)width; (void)height;
    return 0;
}
int mv_window_clip_end(void) { return 0; }
int mv_window_scroll_begin(float x, float y) { (void)x; (void)y; return 0; }
int mv_window_scroll_end(void) { return 0; }
void mv_window_draw_text(const char *text, int x, int y, int size, MvColor color)
{
    (void)text; (void)x; (void)y; (void)size; (void)color;
}
int mv_window_text_width(const char *text, int size) { (void)text; (void)size; return 0; }
int mv_window_text_height(const char *text, int size) { (void)text; (void)size; return 0; }
MvFont *mv_font_load(const char *path, int base_size) { (void)path; (void)base_size; return NULL; }
MvFont *mv_font_load_codepoints(const char *path, int base_size, const uint32_t *codepoints, size_t count)
{
    (void)path; (void)base_size; (void)codepoints; (void)count;
    return NULL;
}
int mv_font_retain(MvFont *font) { (void)font; return 0; }
void mv_font_destroy(MvFont *font) { (void)font; }
int mv_font_text_width(const MvFont *font, const char *text, int size)
{
    (void)font; (void)text; (void)size;
    return 0;
}
int mv_font_text_height(const MvFont *font, const char *text, int size)
{
    (void)font; (void)text; (void)size;
    return 0;
}
int mv_font_draw(const MvFont *font, const char *text, int x, int y, int size, MvColor color)
{
    (void)font; (void)text; (void)x; (void)y; (void)size; (void)color;
    return 0;
}
int mv_window_draw_box(int x, int y, int width, int height, int filled, MvColor color)
{
    (void)x; (void)y; (void)width; (void)height; (void)filled; (void)color;
    return 0;
}
int mv_window_draw_circle(int x, int y, int radius, int filled, MvColor color)
{
    (void)x; (void)y; (void)radius; (void)filled; (void)color;
    return 0;
}
int mv_window_draw_point(int x, int y, MvColor color)
{
    (void)x; (void)y; (void)color;
    return 0;
}
int mv_window_draw_line(int x1, int y1, int x2, int y2, double thickness, MvColor color)
{
    (void)x1; (void)y1; (void)x2; (void)y2; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_rect(int x, int y, int width, int height, double radius, int filled,
                        double thickness, MvColor color)
{
    (void)x; (void)y; (void)width; (void)height; (void)radius; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_circle_styled(int x, int y, int radius, int filled, double thickness,
                                 MvColor color)
{
    (void)x; (void)y; (void)radius; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_triangle(int x1, int y1, int x2, int y2, int x3, int y3, int filled,
                            double thickness, MvColor color)
{
    (void)x1; (void)y1; (void)x2; (void)y2; (void)x3; (void)y3; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_ellipse(int x, int y, int radius_x, int radius_y, double angle, int filled,
                           double thickness, MvColor color)
{
    (void)x; (void)y; (void)radius_x; (void)radius_y; (void)angle; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_polygon(const MvDrawPoint *points, size_t count, int filled,
                           double thickness, MvColor color)
{
    (void)points; (void)count; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_polyline(const MvDrawPoint *points, size_t count, int closed,
                            double thickness, MvColor color)
{
    (void)points; (void)count; (void)closed; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_arc(int x, int y, int radius, double start, double sweep, double thickness,
                       MvColor color)
{
    (void)x; (void)y; (void)radius; (void)start; (void)sweep; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_sector(int x, int y, int radius, double start, double sweep, int filled,
                          double thickness, MvColor color)
{
    (void)x; (void)y; (void)radius; (void)start; (void)sweep; (void)filled; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_bezier(const MvDrawPoint *points, size_t count, double thickness,
                          MvColor color)
{
    (void)points; (void)count; (void)thickness; (void)color;
    return 0;
}
int mv_window_draw_transformed_rect(float x, float y, float width, float height,
                                    float pivot_x, float pivot_y, float angle, MvColor color)
{
    (void)x; (void)y; (void)width; (void)height; (void)pivot_x; (void)pivot_y; (void)angle; (void)color;
    return 0;
}
int mv_window_draw_filled_circle(float x, float y, float radius, MvColor color)
{
    (void)x; (void)y; (void)radius; (void)color;
    return 0;
}
MvImage *mv_image_load(const char *path) { (void)path; return NULL; }
MvImage *mv_image_from_png(const uint8_t *data, size_t length)
{ (void)data; (void)length; return NULL; }
MvResult mv_image_from_indexed_png(const uint8_t *data, size_t length, MvPalette *palette,
    MvImage **out, char *diagnostic, size_t capacity)
{
    (void)data; (void)length; (void)palette; (void)out;
    if (diagnostic && capacity) {
        const char message[]="indexed PNG loading is unavailable without graphics";
        size_t n=sizeof(message)<capacity ? sizeof(message) : capacity;
        for (size_t i=0;i<n;++i) diagnostic[i]=message[i];
        diagnostic[capacity-1]='\0';
    }
    return MV_INVALID_ARGUMENT;
}
int malvado_image_indexed_palette_size(const MvImage *image, size_t *out)
{ (void)image; (void)out; return 0; }
MvResult malvado_image_palette_lease(MvImage *image, MvPalette *palette, int acquire)
{ (void)image; (void)palette; return acquire ? MV_INVALID_ARGUMENT : MV_OK; }
MvImage *mv_image_from_rgba(int width, int height, const uint8_t *pixels, size_t length)
{
    (void)width; (void)height; (void)pixels; (void)length;
    return NULL;
}
MvResult mv_image_create(int width, int height, MvColor color, MvImage **out)
{ (void)width; (void)height; (void)color; (void)out; return MV_INVALID_ARGUMENT; }
MvResult mv_image_mutable_from_png(const uint8_t *data, size_t length, MvImage **out)
{ (void)data; (void)length; (void)out; return MV_INVALID_ARGUMENT; }
MvResult mv_image_clone(const MvImage *image, MvImage **out)
{ (void)image; (void)out; return MV_INVALID_ARGUMENT; }
MvResult mv_image_crop(const MvImage *image, MvImageRegion region, MvImage **out)
{ (void)image; (void)region; (void)out; return MV_INVALID_ARGUMENT; }
int mv_image_is_mutable(const MvImage *image) { (void)image; return 0; }
MvResult mv_image_get_pixel(const MvImage *image, int x, int y, MvColor *color)
{ (void)image; (void)x; (void)y; (void)color; return MV_INVALID_ARGUMENT; }
MvResult mv_image_set_pixel(MvImage *image, int x, int y, MvColor color)
{ (void)image; (void)x; (void)y; (void)color; return MV_INVALID_ARGUMENT; }
MvResult mv_image_clear(MvImage *image, MvColor color)
{ (void)image; (void)color; return MV_INVALID_ARGUMENT; }
MvResult mv_image_fill(MvImage *image, MvImageRegion region, MvColor color)
{ (void)image; (void)region; (void)color; return MV_INVALID_ARGUMENT; }
MvResult mv_image_get_pixels(const MvImage *image, MvImageRegion region, uint8_t *out, size_t capacity)
{ (void)image; (void)region; (void)out; (void)capacity; return MV_INVALID_ARGUMENT; }
MvResult mv_image_set_pixels(MvImage *image, MvImageRegion region, const uint8_t *pixels, size_t length)
{ (void)image; (void)region; (void)pixels; (void)length; return MV_INVALID_ARGUMENT; }
MvResult mv_image_blit(MvImage *destination, const MvImage *source, const MvImageBlit *options)
{ (void)destination; (void)source; (void)options; return MV_INVALID_ARGUMENT; }
MvResult mv_image_encode(const MvImage *image, MvImageFormat format, uint8_t **bytes, size_t *length)
{ (void)image; (void)format; (void)bytes; (void)length; return MV_INVALID_ARGUMENT; }
void mv_image_bytes_free(uint8_t *bytes) { (void)bytes; }
MvResult mv_image_save(const MvImage *image, const char *path, const char **diagnostic)
{
    (void)image; (void)path;
    if (diagnostic) *diagnostic = "saving an image needs a graphics window";
    return MV_INVALID_ARGUMENT;
}
int mv_image_retain(MvImage *image) { (void)image; return 0; }
void mv_image_destroy(MvImage *image) { (void)image; }
int mv_image_width(const MvImage *image) { (void)image; return 0; }
int mv_image_height(const MvImage *image) { (void)image; return 0; }
void mv_image_draw(const MvImage *image, int x, int y)
{
    (void)image; (void)x; (void)y;
}
int mv_image_draw_region(const MvImage *image, MvImageRegion region, MvImageTransform transform)
{
    (void)image; (void)region; (void)transform;
    return 0;
}
void mv_window_flush(void) {}
void mv_window_end(void) {}

int
mv_window_draw_fade(MvColor color)
{
    (void)color;
    return 0;
}

int mv_window_draw_process_graphics(MvContext *ctx)
{
    (void)ctx;
    return 0;
}

int mv_window_draw_debug_hud(MvContext *ctx)
{
    (void)ctx;
    return 0;
}

int
mv_window_draw_graphic(MvCollisionShape shape, MvCollisionTransform transform, MvColor color)
{
    (void)shape;
    (void)transform;
    (void)color;
    return 0;
}

int mv_window_draw_process_commands(MvContext *ctx, MvProcessRef process)
{ (void)ctx; (void)process; return 0; }

int mv_window_draw_texts(MvContext *ctx) { (void)ctx; return 0; }

int
malvado_window_draw_process_graphics(MvContext *ctx, MvRenderPrepare prepare, void *user)
{
    (void)ctx;
    (void)prepare;
    (void)user;
    return 0;
}

void malvado_window_present(void) {}

int
mv_window_draw_world(MvContext *ctx, const MvCollisionWorld *world,
                     const MvProcessRef *projection)
{
    /* Headless builds store the debug layer selection but never open a
     * window, so there is no frame to borrow the world in. */
    (void)ctx;
    (void)world;
    (void)projection;
    return 0;
}

int mv_audio_update(void) { return 0; }
int mv_sound_paused(const MvSound *sound) { (void)sound; return 0; }
int mv_music_paused(const MvMusic *music) { (void)music; return 0; }
