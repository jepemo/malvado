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

#ifndef MALVADO_PLATFORM_H
#define MALVADO_PLATFORM_H

#include <stddef.h>
#include <stdint.h>
#include "malvado/malvado.h"
#include "malvado/graphic.h"
#include "malvado/palette.h"
#include "malvado/animation.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Copied runner drawing defaults. Initialize with mv_draw_state_init; fields
 * are read-only to callers. This value owns no window, process or resources. */
typedef struct { MvColor color, background; } MvDrawState;
/* Default to opaque white drawing and opaque black background. NULL fails. */
int mv_draw_state_init(MvDrawState *state);
/* Channels must be in 0..255. Return 1 on success, 0 for NULL/invalid channels.
 * Failure preserves the whole state. Background alpha is always 255.
 * These operations do not draw or change any platform-global state. */
int mv_draw_state_color(MvDrawState *state, int64_t r, int64_t g, int64_t b, int64_t a);
int mv_draw_state_background(MvDrawState *state, int64_t r, int64_t g, int64_t b);

typedef struct {
    MvColor current, start, target;
    unsigned duration, elapsed;
} MvFade;
/* Initialize to {0}. Start a transition from the current color. Duration is
 * 0..1000000 ticks; zero changes the color immediately. Return 0 on invalid
 * input without changing the state. Step once per tick and draw current. */
int mv_fade_start(MvFade *fade, MvColor target, unsigned ticks);
int mv_fade_step(MvFade *fade);
int mv_fade_active(const MvFade *fade);

/* A copied, backend-independent FIFO. Initialize to {0}; do not modify its
 * fields except through these operations. One active transition and at most
 * 16 pending transitions. Read fade.current for the current overlay color. */
typedef struct { MvColor target; unsigned ticks; } MvFadeTransition;
typedef struct {
    MvFade fade;
    MvFadeTransition pending[16];
    unsigned head, count;
} MvFadeQueue;
/* Return 1 on success, 0 for NULL or duration > 1000000, -1 for a full queue.
 * Failure changes nothing. An idle queue starts immediately, including a
 * zero-tick change. A busy queue appends, including zero-tick changes. */
int mv_fade_queue_push(MvFadeQueue *queue, MvColor target, unsigned ticks);
/* Advance the active transition once, then start pending transitions in FIFO
 * order. Drain zero-tick transitions on that same step. A newly started timed
 * transition first advances on the next step. Return 1 if state changed, or 0
 * for NULL or idle. Call once per simulation tick, independent of rendering. */
int mv_fade_queue_step(MvFadeQueue *queue);
/* Return 1 while a timed transition or pending request remains, otherwise 0. */
int mv_fade_queue_active(const MvFadeQueue *queue);
/* Draw a full-window overlay in the active frame. Call after scene drawing.
 * Return 0 without drawing outside a frame or inside a clip/scroll scope.
 * Return 1 on success, including a transparent no-op. Does not advance fades. */
int mv_window_draw_fade(MvColor color);
/* Draw canonical geometry from mv_graphic_rect/circle in an active frame.
 * Rectangles support centered or top-left offsets; circles must be centered.
 * Transform values must be finite with magnitude <= FLT_MAX/16; scale must
 * be positive. Scaled dimensions must be in FLT_MIN..FLT_MAX/16. Return 1 on
 * success, 0 without drawing on invalid input or outside a graphics frame.
 * Clip/scroll scopes apply normally. No pointers or resources are retained. */
int mv_window_draw_graphic(MvCollisionShape shape, MvCollisionTransform transform, MvColor color);
/* Draw primitive/image graphs, then each process's stored commands, in native
 * z/creation order. Requires an active frame and live owner-thread context.
 * Sleep hides; freeze stays visible. Invalid graph transforms skip only graphs.
 * Clip/scroll scopes compose with process camera/region and are restored.
 * Does not tick or activate processes. Return 0 for invalid context/frame,
 * snapshot allocation failure, or a render-scope failure, otherwise 1.
 * Queued image uses are flushed.
 * Raylib callers must enter with the default shader and alpha blend mode active.
 * Process blend scopes return to those defaults; raylib has no public getters to
 * preserve arbitrary incoming shader/factor state. */
int mv_window_draw_process_graphics(MvContext *ctx);
/* Draw the enabled FPS/stats HUD in native window coordinates. Call as the
 * final draw step, after text and fades, with clip/scroll scopes closed.
 * An enabled HUD presents the virtual canvas before it draws over the window,
 * including the bars. Call mv_window_end after the HUD. Requires an
 * active frame and owner-thread context. FPS uses the last measured frame
 * interval; no FPS line is drawn until that interval is valid. Stats report
 * tick count, not ticks per second.
 * Returns 1 for a valid active frame, 0 otherwise. */
int mv_window_draw_debug_hud(MvContext *ctx);
/* Draw only this process's stored commands in current clip/scroll scopes.
 * Caller chooses visibility and projection. Flushes borrowed texture uses.
 * Return 0 outside a frame, for invalid/dead references or blend-scope failure,
 * otherwise 1. Raylib callers must enter with the default shader and alpha
 * blend mode active; arbitrary incoming shader/factor state is not preserved. */
int mv_window_draw_process_commands(MvContext *ctx, MvProcessRef process);
/* Maximum obstacle outlines one mv_window_draw_world call draws. The world
 * keeps every stored obstacle; the overlay stops its walk after this cap. */
#define MV_DEBUG_WORLD_OBSTACLE_CAP 4096
/* Draw a borrowed world's stored obstacle rectangles as the "world" debug
 * layer. Explicit and synchronous: call inside an active frame; the world
 * and projection are borrowed for this call only and no pointer, callback
 * or resource is retained. Requires MV_DEBUG_WORLD enabled in ctx;
 * otherwise returns 0 without drawing. A non-NULL projection draws each
 * obstacle through that process's camera/region projection and clip, like
 * its own graph, temporarily suspending and restoring host clip/scroll
 * scopes; NULL draws in current window coordinates under the active
 * scopes. At most MV_DEBUG_WORLD_OBSTACLE_CAP obstacles are examined per
 * call, in the world's internal order. The pass does not tick, activate
 * processes or allocate, and does not change collision results. Return 1
 * when the overlay pass ran, 0 for invalid input, no window, no active
 * frame or a disabled layer. */
int mv_window_draw_world(MvContext *ctx, const MvCollisionWorld *world,
                         const MvProcessRef *projection);

/** Version 1 copied platform diagnostics. Initialize size=sizeof(*snapshot)
 * and version=1. A bad pointer, size, or version returns MV_INVALID_ARGUMENT
 * and leaves the output unchanged. The call does not scan processes or retain
 * resources. Counts are lifetime gauges or window-session counters and do not
 * wrap. Availability is per shared platform service: window fields are valid
 * only with MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE, and audio fields only
 * with MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE. A valid snapshot succeeds with
 * unavailable scopes represented by clear bits and zero values (including in
 * the headless SDK).
 *
 * window_end_calls counts completed mv_window_begin/mv_window_end SDK frame
 * pairs for the current successfully opened window; it resets on each
 * successful reopen. textures counts unique live MvImage-backed GPU textures;
 * fonts counts live MvFont objects; decoded_sound_samples counts shared WAV
 * samples (not sound clones); music_streams and sound_instances count live
 * objects of those types.
 * These are shared window/audio scope, not per-context counts. They reflect
 * allocations and final releases by this platform adapter, not external
 * raylib allocations. No voice count is reported. Owner-thread only. */
typedef struct {
    uint32_t size, version;
    uint32_t availability;
    uint32_t reserved;
    uint64_t window_end_calls;
    uint64_t textures;
    uint64_t fonts;
    uint64_t decoded_sound_samples;
    uint64_t music_streams;
    uint64_t sound_instances;
} MvPlatformDiagnosticSnapshot;
enum {
    MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE = 1u,
    MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE = 2u
};
MvResult mv_platform_diagnostic_snapshot(MvPlatformDiagnosticSnapshot *out);
typedef enum {
    MV_KEY_0 = '0', MV_KEY_1, MV_KEY_2, MV_KEY_3, MV_KEY_4,
    MV_KEY_5, MV_KEY_6, MV_KEY_7, MV_KEY_8, MV_KEY_9,
    MV_KEY_A = 'A', MV_KEY_B, MV_KEY_C, MV_KEY_D, MV_KEY_E, MV_KEY_F,
    MV_KEY_G, MV_KEY_H, MV_KEY_I, MV_KEY_J, MV_KEY_K, MV_KEY_L, MV_KEY_M,
    MV_KEY_N, MV_KEY_O, MV_KEY_P, MV_KEY_Q, MV_KEY_R, MV_KEY_S, MV_KEY_T,
    MV_KEY_U, MV_KEY_V, MV_KEY_W, MV_KEY_X, MV_KEY_Y, MV_KEY_Z,
    MV_KEY_ESCAPE = 256, MV_KEY_SPACE, MV_KEY_LEFT, MV_KEY_RIGHT,
    MV_KEY_UP, MV_KEY_DOWN, MV_KEY_ENTER, MV_KEY_TAB, MV_KEY_BACKSPACE
} MvKey;
typedef enum { MV_MOUSE_LEFT = 1, MV_MOUSE_MIDDLE, MV_MOUSE_RIGHT } MvMouseButton;
typedef enum {
    MV_PAD_A, MV_PAD_B, MV_PAD_X, MV_PAD_Y,
    MV_PAD_UP, MV_PAD_DOWN, MV_PAD_LEFT, MV_PAD_RIGHT,
    MV_PAD_LB, MV_PAD_RB, MV_PAD_BACK, MV_PAD_START
} MvPadButton;
typedef enum {
    MV_PAD_LEFT_X, MV_PAD_LEFT_Y, MV_PAD_RIGHT_X, MV_PAD_RIGHT_Y,
    MV_PAD_LEFT_TRIGGER, MV_PAD_RIGHT_TRIGGER
} MvPadAxis;
typedef struct MvImage MvImage;
typedef struct MvSound MvSound;
typedef struct MvMusic MvMusic;
typedef struct MvFont MvFont;
/* Transfer one caller-owned native reference into the context resource manager.
 * Success owns data and writes a borrowed resource pointer; retain it for
 * each independent use. Failure leaves data with the caller and out unchanged.
 * Data must be non-NULL, live, and not already transferred. For cached images,
 * each successful load supplies one independently transferable reference.
 * NULL owner selects the context; other owners must be live in that context.
 * Transfer/release follow mv_resource_* rules. No extra platform lifetime is
 * retained: keep the window/audio device open until final native destruction.
 * These calls do not load, clone, play, stop or update resources. Owner-thread. */
MvResult mv_resource_adopt_image(MvContext *ctx, const MvProcessRef *owner, MvImage *data, MvResource **out);
MvResult mv_resource_adopt_font(MvContext *ctx, const MvProcessRef *owner, MvFont *data, MvResource **out);
MvResult mv_resource_adopt_sound(MvContext *ctx, const MvProcessRef *owner, MvSound *data, MvResource **out);
MvResult mv_resource_adopt_music(MvContext *ctx, const MvProcessRef *owner, MvMusic *data, MvResource **out);

typedef struct { int x, y, width, height; } MvImageRegion;
typedef struct {
    double x, y;
    float pivot_x, pivot_y;
    float scale, rotation;
} MvImageTransform;

/* The raylib adapter owns one window and is used on the main thread.
 * Return 0 if opening fails. Android waits for its first native surface;
 * Activity destruction before that surface returns 0 without opening a window. */
int mv_window_open(int width, int height, const char *title);
typedef enum {
    MV_WINDOW_MODE_WINDOWED = 0,
    MV_WINDOW_MODE_BORDERLESS = 1,
    MV_WINDOW_MODE_FULLSCREEN = 2
} MvWindowMode;
typedef struct {
    int width, height;
    const char *title;
    MvWindowMode mode;
} MvWindowOptions;
/* Checked additive constructor. A zero-initialized options value is windowed.
 * Explicit non-windowed modes require a desktop GLFW backend. */
int mv_window_open_options(const MvWindowOptions *options);
/* Like mv_window_open_options, with an explicit desktop resize policy.
 * Resizable must be 0 or 1. Non-desktop backends reject false. The ordinary
 * open functions retain their resizable=true behavior. */
int mv_window_open_options_resizable(const MvWindowOptions *options, int resizable);
typedef enum { MV_SCALE_INTEGER = 0, MV_SCALE_FIT = 1 } MvScaleMode;
typedef struct { int width, height; MvScaleMode scale_mode; } MvGameResolution;
/* Open a window with an optional logical game resolution. A NULL game value
 * has the same behavior as mv_window_open_options. Explicit resolutions must
 * use positive dimensions no greater than 4096 per axis or 4194304 pixels.
 * Scaling is available on desktop GLFW only. */
int mv_window_open_game(const MvWindowOptions *window, const MvGameResolution *game);
int mv_window_open_game_resizable(const MvWindowOptions *window,
                                  const MvGameResolution *game, int resizable);
/* Set or read the effective mode. Setter is owner-thread and outside-frame;
 * minimized/maximized windows reject changes. */
int mv_window_set_mode(MvWindowMode mode);
int mv_window_mode(MvWindowMode *mode);
/* Set the window title. Return 0 for NULL or when no window is open. */
int mv_window_set_title(const char *title);
/* Request a size in positive logical pixels on the desktop GLFW window.
 * Call on the owner thread outside a draw frame. Return 0 on invalid input,
 * backend rejection or unsupported state, including a missing window.
 * Read the current, possibly constrained dimensions with mv_window_size. */
int mv_window_set_size(int width, int height);
/* Write window dimensions in logical pixels. Return 0 and write zeros when
 * no window is open, or return 0 without writing for a NULL output pointer. */
int mv_window_size(int *width, int *height);
/* Non-consuming event committed by mv_input_tick; coalesces logical-size changes. */
int mv_window_resized(void);
typedef enum { MV_WINDOW_STATE_NORMAL, MV_WINDOW_STATE_MINIMIZED,
               MV_WINDOW_STATE_MAXIMIZED } MvWindowState;
/* Position is signed logical desktop space. Position and center are
 * unsupported on Wayland and fullscreen windows. State getters report
 * observed state; request functions report OS acceptance and require owner
 * thread/outside-frame. Wayland and fullscreen state requests are rejected.
 * Window managers can defer or ignore supported requests. Getters return 0 when
 * unavailable. mv_window_focused returns 1/0 for focused/not focused and -1
 * when focus queries are unsupported. Headless/Android return unavailable. */
int mv_window_position(int *x, int *y);
int mv_window_set_position(int x, int y);
int mv_window_center(void);
int mv_window_state(MvWindowState *state);
int mv_window_focused(void);
int mv_window_minimize(void);
int mv_window_maximize(void);
int mv_window_restore(void);
/* Read configured logical game dimensions, or the window size when no game
 * resolution was configured. Return 0 and write zeros when unavailable. */
int mv_game_size(int *width, int *height);
/* Convert window-relative logical pixels to game coordinates. Coordinates are
 * half-open. Bars, a zero-sized drawable, or no window return 0 without writing
 * outputs. Without configured resolution, conversion is identity. */
int mv_window_to_game(double x, double y, double *game_x, double *game_y);
/* Write fractional game coordinates for the current mouse position. Bars,
 * unavailable mouse/window state, or unsupported backends return 0 without
 * changing outputs. The integer/raw mv_mouse_position API remains unchanged. */
int mv_mouse_game_position(double *game_x, double *game_y);
void mv_window_close(void);
int mv_window_should_close(void);
int mv_window_escape_down(void);
int mv_window_space_down(void);
/* Parse a supported lowercase key name. Return 1 on success, or 0 without
 * changing the output for an invalid name or NULL argument. No window is needed. */
int mv_key_from_name(const char *name, MvKey *key);
/* Return 1 while the key is held. Return 0 for an unsupported key or no window. */
int mv_key_down(MvKey key);
/* Commit buffered key, mouse, and controller transitions before each logical
 * tick. mv_window_end captures platform events. Frames without ticks retain
 * pending events; extra catch-up ticks see no repeat.
 * The Lua runner calls this automatically. Use on the window owner thread. */
void mv_input_tick(void);
/* Non-consuming transition snapshots for the current logical tick. Return 0
 * for unsupported keys or no window. Both can be true if press and release
 * were observed between ticks. These are not OS autorepeat or text events. */
int mv_key_pressed(MvKey key);
int mv_key_released(MvKey key);
/* Parse "left", "middle", or "right". Return 1 on success, or 0 without
 * changing the output for an invalid name or NULL argument. No window is needed. */
int mv_mouse_button_from_name(const char *name, MvMouseButton *button);
/* Write window-relative pixel coordinates. Return 0 and write zeros if no
 * window is open. Return 0 without writing if either pointer is NULL. */
int mv_mouse_position(int *x, int *y);
/* Return 1 while the button is held, or 0 for an invalid button or no window. */
int mv_mouse_down(MvMouseButton button);
/* Non-consuming logical-tick transitions. Both can be true if both were
 * observed between ticks. Invalid buttons and unavailable input give zero. */
int mv_mouse_pressed(MvMouseButton button);
int mv_mouse_released(MvMouseButton button);
/* Slots are 0 through 3. Input is updated when the window processes events.
 * A disconnected device, invalid input, or no window gives zero. */
int mv_pad_connected(int slot);
int mv_pad_button_down(int slot, MvPadButton button);
/* Non-consuming logical-tick transitions. Connection establishes the held
 * baseline. Disconnection clears edges without generating releases. */
int mv_pad_button_pressed(int slot, MvPadButton button);
int mv_pad_button_released(int slot, MvPadButton button);
float mv_pad_axis(int slot, MvPadAxis axis);
/* Parse a case-sensitive control name. Return 1 on success, or 0 without
 * changing the output for an invalid name or NULL argument. No window is needed. */
int mv_pad_button_from_name(const char *name, MvPadButton *button);
int mv_pad_axis_from_name(const char *name, MvPadAxis *axis);
/* Remove one Unicode scalar from the shared text queue. Return 1 on success.
 * Return 0 without changing *codepoint if the queue is empty or the pointer
 * is NULL. The queue holds 256 characters and drops new characters when full. */
int mv_text_input_next(uint32_t *codepoint);
/* Request the Android on-screen keyboard on the live window owner thread.
 * Pass 1 to show it or 0 to hide it. Return 1 if the request was submitted
 * to the Android Activity, or 0 for invalid input, an unavailable host, or no window. */
int mv_text_input_set_keyboard(int visible);
/* Encode one Unicode scalar into up to four bytes. Return the byte count, or
 * 0 for an invalid scalar or NULL output. The bytes are not NUL-terminated. */
size_t mv_utf8_encode(uint32_t codepoint, char output[4]);
/* Decode one Unicode scalar. Return bytes consumed, or 0 for invalid input
 * without changing the output. The input need not be NUL-terminated. */
size_t mv_utf8_decode(const char *input, size_t length, uint32_t *codepoint);
/* Audio and sound functions use the owner thread. Open the device before
 * loading sounds. Destroy all sounds before closing the device. */
int mv_audio_open(void);
/* Refill every started, unpaused native music stream, including streams loaded
 * by another language host. Completed and stopped streams are not restarted.
 * Return 1 for an open device, 0 for no device/headless. No allocation by this
 * adapter, reference transfer, scheduler, input or sound control. Backend refill
 * may allocate its own decode buffer. Loaded streams form a borrowed index;
 * destroy still stops/releases the caller's instance immediately. Call regularly
 * on the device owner thread; destroy all resources before device close. */
int mv_audio_update(void);
void mv_audio_close(void);
/* Load a WAV file. Return an owned sound, or NULL on failure. */
MvSound *mv_sound_load(const char *path);
/** Resolve the path with the game context before calling mv_sound_load. */
MvSound *mv_sound_load_for_game(const MvContext *ctx, const char *path);
/* Create an independent playback instance that shares the sound data.
 * Each instance is owned and must be destroyed before closing the device. */
MvSound *mv_sound_clone(const MvSound *sound);
void mv_sound_destroy(MvSound *sound);
/* Play restarts this sound. These functions return 0 for invalid arguments. */
int mv_sound_play(MvSound *sound);
int mv_sound_stop(MvSound *sound);
int mv_sound_pause(MvSound *sound);
int mv_sound_resume(MvSound *sound);
int mv_sound_playing(const MvSound *sound);
/* Native pause state, independent of backend playing (which is false while
 * paused). Play/stop/resume clear it; repeated pause preserves it. Pausing an
 * idle/completed instance does not mark it paused. NULL/no device/headless: 0.
 * Read and control on the device owner thread. Clones start unpaused. */
int mv_sound_paused(const MvSound *sound);
/* Volume must be finite and in the range 0 to 1. */
int mv_sound_set_volume(MvSound *sound, float volume);
/* Streams require regular updates on the audio owner thread. Destroy each
 * stream before closing the device. The loop argument must be 0 or 1. */
MvMusic *mv_music_load(const char *path, int loop);
/** Resolve the path with the game context before calling mv_music_load. */
MvMusic *mv_music_load_for_game(const MvContext *ctx, const char *path, int loop);
void mv_music_destroy(MvMusic *music);
int mv_music_play(MvMusic *music);
int mv_music_update(MvMusic *music);
int mv_music_stop(MvMusic *music);
int mv_music_pause(MvMusic *music);
int mv_music_resume(MvMusic *music);
int mv_music_playing(const MvMusic *music);
/* Same pause-state contract as sound_paused; paused streams are not refilled
 * by audio_update. Explicit music_update remains available and unchanged. */
int mv_music_paused(const MvMusic *music);
int mv_music_set_volume(MvMusic *music, float volume);
void mv_window_begin(MvColor background);
/* Clip subsequent drawing to a rectangle inside the logical window. Call
 * between window_begin and window_end. Rectangles must be nonempty and fully
 * inside the window. Nested clips are rejected. Invalid calls leave the clip
 * unchanged. clip_end restores unrestricted drawing. window_end also clears
 * an active clip. Return 1 on success, 0 on invalid state or arguments. */
int mv_window_clip_begin(int x, int y, int width, int height);
int mv_window_clip_end(void);
/* Translate world drawing by (-x, -y) within the current frame. Coordinates
 * must be finite and within FLT_MAX / 16. Start any clip before scrolling;
 * nesting scrolls or changing the clip while scrolling is rejected. Ending a
 * frame restores both states. Return 1 on success, 0 on invalid input/state. */
int mv_window_scroll_begin(float x, float y);
int mv_window_scroll_end(void);
void mv_window_draw_text(const char *text, int x, int y, int size, MvColor color);
/* Return the built-in font width in pixels, or 0 for invalid input, no window,
 * or a width that cannot fit in an int. Multiline text measures the widest
 * line; the height adds one line per '\n'. Empty text measures 0. */
int mv_window_text_width(const char *text, int size);
int mv_window_text_height(const char *text, int size);
/* Load a TTF/OTF font after opening a window. The caller owns the font and
 * must destroy it before closing the window. The initial glyph set covers
 * printable ASCII and Latin-1. Base size must be in 1..256. */
MvFont *mv_font_load(const char *path, int base_size);
/** Resolve the path with the game context before calling mv_font_load. */
MvFont *mv_font_load_for_game(const MvContext *ctx, const char *path, int base_size);
/* Load 1..1024 distinct Unicode scalars as the font glyph set. Code point 0
 * and surrogate values are invalid. The input array is borrowed. */
MvFont *mv_font_load_codepoints(const char *path, int base_size,
                                const uint32_t *codepoints, size_t count);
/** Resolve the path with the game context before calling mv_font_load_codepoints. */
MvFont *mv_font_load_codepoints_for_game(const MvContext *ctx, const char *path, int base_size, const uint32_t *codepoints, size_t count);
/* Acquire one shared immutable native font reference. NULL/reference overflow
 * returns 0 unchanged. Destroy releases one reference; the last unloads the GPU
 * resource. Keep every reference on the window owner thread, release all before
 * window close. Retain does not retain or reopen the window. Headless returns 0. */
int mv_font_retain(MvFont *font);
void mv_font_destroy(MvFont *font);
/* Queue a copy of the text and style with a retained custom font. The caller
 * supplies a live font and a size in 1..1024, and keeps the window open until
 * command cleanup. The owned form takes the optional owner/release pair only
 * on success. Cleanup releases the native font before calling release(owner).
 * Both functions follow the core process command lifetime and error rules. */
MvResult mv_process_draw_text_font(MvContext *ctx, MvProcessRef process,
    const char *text, int x, int y, int size, int alignment, MvColor color, MvFont *font);
MvResult mv_process_draw_text_font_owned(MvContext *ctx, MvProcessRef process,
    const char *text, int x, int y, int size, int alignment, MvColor color, MvFont *font,
    void *owner, MvResourceDestroy release);
int mv_font_text_width(const MvFont *font, const char *text, int size);
int mv_font_text_height(const MvFont *font, const char *text, int size);
int mv_font_draw(const MvFont *font, const char *text, int x, int y, int size, MvColor color);
/* Bind copied size (1..1024) and color to a context text entry. NULL font uses
 * the built-in font; otherwise acquire one native font reference. Replacement,
 * clear, removal, owner cleanup and context shutdown release that reference.
 * Failure preserves old style and caller ownership. Entries start unstyled.
 * Font references do not retain the window; release entries before closing it.
 * Clear is idempotent for live entries; missing IDs return MV_NOT_FOUND.
 * All operations stay on the context/window owner thread. */
MvResult mv_text_entry_font(MvContext *ctx, uint64_t id, MvFont *font, int size, MvColor color);
/* Optional binding lifetime owner. Both owner and destroy must be present or
 * both NULL. Success transfers owner; failure preserves caller ownership.
 * Cleanup releases the native font before invoking destroy exactly once. The
 * callback may only release binding/platform data; no context/process calls.
 * Use this to retain a host window through the style's native lifetime. */
MvResult mv_text_entry_font_owned(MvContext *ctx, uint64_t id, MvFont *font, int size,
    MvColor color, void *owner, MvResourceDestroy destroy);
MvResult mv_text_entry_font_clear(MvContext *ctx, uint64_t id);
/* Draw styled entries in creation order at screen coordinates. Call after
 * process graphics and before overlay as needed. No allocation, scheduler tick,
 * or content change. Unstyled entries are skipped. Require a live window/frame
 * with no clip/scroll scope; otherwise return 0 without drawing. Headless 0. */
int mv_window_draw_texts(MvContext *ctx);
/* Draw a rectangle or circle between begin and end. Filled must be 0 or 1.
 * A rectangle starts at (x, y) with exclusive far edges at (x + width,
 * y + height). Both dimensions must be positive and far edges must fit int.
 * Return 0 for invalid geometry, an invalid flag, or no window. */
int mv_window_draw_box(int x, int y, int width, int height, int filled, MvColor color);
int mv_window_draw_circle(int x, int y, int radius, int filled, MvColor color);
/* Draw one vector shape now. Each function has the values, checks and pixels of
 * the mv_process_draw_* function with the same name in graphic.h. Return 1, also
 * for an arc or sector with a zero sweep. Return 0 for invalid input, no memory,
 * no window, or a call outside begin and end. */
int mv_window_draw_point(int x, int y, MvColor color);
int mv_window_draw_line(int x1, int y1, int x2, int y2, double thickness, MvColor color);
int mv_window_draw_rect(int x, int y, int width, int height, double radius, int filled,
    double thickness, MvColor color);
int mv_window_draw_circle_styled(int x, int y, int radius, int filled, double thickness,
    MvColor color);
int mv_window_draw_triangle(int x1, int y1, int x2, int y2, int x3, int y3, int filled,
    double thickness, MvColor color);
int mv_window_draw_ellipse(int x, int y, int radius_x, int radius_y, double angle, int filled,
    double thickness, MvColor color);
int mv_window_draw_polygon(const MvDrawPoint *points, size_t count, int filled,
    double thickness, MvColor color);
int mv_window_draw_polyline(const MvDrawPoint *points, size_t count, int closed,
    double thickness, MvColor color);
int mv_window_draw_arc(int x, int y, int radius, double start, double sweep, double thickness,
    MvColor color);
int mv_window_draw_sector(int x, int y, int radius, double start, double sweep, int filled,
    double thickness, MvColor color);
int mv_window_draw_bezier(const MvDrawPoint *points, size_t count, double thickness,
    MvColor color);
/* Filled shapes at floating-point coordinates. Rectangles rotate clockwise
 * around the supplied pivot, in local pixels. Return 0 for invalid input. */
int mv_window_draw_transformed_rect(float x, float y, float width, float height,
                                    float pivot_x, float pivot_y, float angle, MvColor color);
int mv_window_draw_filled_circle(float x, float y, float radius, MvColor color);
/* Load a PNG after opening a window. Returns NULL on failure. Repeated loads
 * of the same resolved absolute path share the live image/texture. Each success
 * returns one owned reference: destroy it once per load, before window close.
 * The weak cache releases the texture with its last reference. Live images do
 * not reload when their source file changes. RGBA-created images are not cached. */
MvImage *mv_image_load(const char *path);
/** Resolve the path with the game context before calling mv_image_load. */
MvImage *mv_image_load_for_game(const MvContext *ctx, const char *path);
/* Create an image from packed RGBA bytes. Input is borrowed only during the
 * call. Width and height are positive, at most 8192, and length must cover
 * width * height * 4 bytes. Requires an open graphics window. Returns an
 * owned image or NULL; destroy it before closing the window. */
MvImage *mv_image_from_rgba(int width, int height, const uint8_t *pixels, size_t length);
/* Decode a borrowed PNG buffer of 1..64 MiB into an independent image.
 * Requires an open owner-thread window. No path cache or input retention.
 * NULL, invalid/non-PNG input, dimensions outside 1..8192, missing
 * window, or allocation/backend failure returns NULL. Destroy before closing
 * the window, as for mv_image_from_rgba. */
MvImage *mv_image_from_png(const uint8_t *data, size_t length);
/* Decode PNG and map exact opaque RGB values to source_palette indices. Fully
 * transparent pixels have separate coverage. Partial alpha, duplicate source RGB, or
 * opaque unmapped pixels fail with a diagnostic. Success returns one owned
 * image reference and retains the live default palette. *out is unchanged on
 * failure. Requires the owner-thread window. */
MvResult mv_image_from_indexed_png(const uint8_t *data, size_t length,
    MvPalette *source_palette, MvImage **out, char *diagnostic, size_t diagnostic_capacity);
/* Mutable images keep their pixels in CPU memory as tightly packed rows of
 * straight-alpha RGBA8. The first draw after one or more edits uploads the
 * full texture once. Every draw path and every shared reference shows the
 * edits. The size never changes, and edits do not change colliders.
 *
 * Rules for the functions below:
 * - They need an open window and run on its owner thread.
 * - (0, 0) is the top-left pixel. A region must not be empty and must lie fully
 *   inside its image. Pass {0, 0, width, height} for the whole image.
 * - Invalid input returns MV_INVALID_ARGUMENT, also for a missing window or an
 *   edit of an image that is not mutable.
 * - An edit between mv_window_begin and mv_window_end returns MV_BUSY.
 * - A failure changes neither the image nor the outputs.
 * - Clone, crop, blit, save and encode also accept images that are not mutable.
 *   Indexed images give their current palette colors. For other images, these
 *   functions read the pixels back from the GPU. This is slow, and it returns
 *   MV_BUSY between mv_window_begin and mv_window_end.
 * The graphics backend does not report a failed upload of edited pixels. */

/* Create a mutable image with one color. Each side is 1..8192. The caller owns
 * the new image and destroys it before closing the window. This function, PNG
 * load, clone and crop return MV_IO_ERROR if the device supports only smaller
 * textures. */
MvResult mv_image_create(int width, int height, MvColor color, MvImage **out);
/* Decode PNG bytes as mv_image_from_png does, but into a mutable image. */
MvResult mv_image_mutable_from_png(const uint8_t *data, size_t length, MvImage **out);
/* Copy an image, or one region of it, into a new independent mutable image.
 * Each side of the copy must be 1..8192, also if a loaded source is larger. */
MvResult mv_image_clone(const MvImage *image, MvImage **out);
MvResult mv_image_crop(const MvImage *image, MvImageRegion region, MvImage **out);
/* Return 1 if the pixels can be edited. Return 0 for other images and NULL. */
int mv_image_is_mutable(const MvImage *image);
/* The pixel functions below need a mutable image. Reads work inside a frame. */
MvResult mv_image_get_pixel(const MvImage *image, int x, int y, MvColor *color);
MvResult mv_image_set_pixel(MvImage *image, int x, int y, MvColor color);
MvResult mv_image_clear(MvImage *image, MvColor color);
MvResult mv_image_fill(MvImage *image, MvImageRegion region, MvColor color);
/* Copy a region to packed RGBA8 bytes, row by row from the top. This writes
 * width * height * 4 bytes. A smaller capacity returns MV_BUFFER_TOO_SMALL. */
MvResult mv_image_get_pixels(const MvImage *image, MvImageRegion region, uint8_t *out, size_t capacity);
/* Replace a region from packed RGBA8 bytes. The length must be exactly
 * width * height * 4 bytes. */
MvResult mv_image_set_pixels(MvImage *image, MvImageRegion region, const uint8_t *pixels, size_t length);
typedef enum {
    MV_IMAGE_BLIT_ALPHA = 0, /* Draw the source over the destination. */
    MV_IMAGE_BLIT_REPLACE    /* Copy all four channels, also from transparent pixels. */
} MvImageBlitMode;
/* The source region goes to (x, y) in the destination. A source of {0} selects
 * the whole image. A zero-initialized value draws all of it at (0, 0). */
typedef struct {
    int x, y;
    MvImageRegion source;
    MvImageBlitMode mode;
} MvImageBlit;
/* Draw an image into a mutable image. The copy is clipped to the destination,
 * and a copy fully outside it does nothing. Both images can be the same image.
 * The result then uses the old source pixels. NULL options select the defaults. */
MvResult mv_image_blit(MvImage *destination, const MvImage *source, const MvImageBlit *options);
typedef enum { MV_IMAGE_FORMAT_PNG = 0 } MvImageFormat;
/* Encode an image, including its alpha. This does not use the file system. Free
 * the bytes with mv_image_bytes_free. MV_IO_ERROR means the encoder failed.
 * Encoding a large image can take longer than one frame. */
MvResult mv_image_encode(const MvImage *image, MvImageFormat format, uint8_t **bytes, size_t *length);
void mv_image_bytes_free(uint8_t *bytes);
/* Write a PNG file to a normal file system path. The name must end in .png, in
 * any letter case. A relative path uses the current directory, never the asset
 * or storage directories. The folder must exist, or the result is MV_NOT_FOUND.
 * The new file replaces an old file in one step. A target that is a folder, a
 * symbolic link, or a file with more than one hard link returns
 * MV_INVALID_ARGUMENT. MV_IO_ERROR means that the encoder or the file system
 * failed. The old file then stays, except when only the folder sync failed.
 * A failure stores static text in the optional diagnostic. */
MvResult mv_image_save(const MvImage *image, const char *path, const char **diagnostic);
/* Acquire another owned reference to a live image. Return 0 for NULL or
 * reference overflow, with no change. Each success needs one destroy call.
 * This does not retain the window; use only on its owner thread. */
int mv_image_retain(MvImage *image);
void mv_image_destroy(MvImage *image);
int mv_image_width(const MvImage *image);
int mv_image_height(const MvImage *image);
/* Draw the image at its top-left position between begin and end. */
void mv_image_draw(const MvImage *image, int x, int y);
/* One selected image graph, mutually exclusive with a primitive graph.
 * Set copies the descriptor and retains its image. The region must fit the
 * image; finite fractional pivots can lie outside it. Replacement, graphic_clear, process
 * cleanup and context shutdown release the reference exactly once.
 * The native process drawing pass flushes texture uses before returning, so
 * later graph replacement or process cleanup in that frame is safe.
 * Get copies a borrowed image reference, valid until graph replacement/cleanup;
 * retain it explicitly for independent ownership. Absent get leaves out alone
 * and writes present=0. NULL outputs fail. Errors preserve state and outputs.
 * Keep the window open through process/context cleanup. Owner-thread only.
 * Default bound colliders use this sprite geometry; fixed/local/disabled
 * collider selection remains unchanged. Headless set fails for absent images.
 * Safe binding owners can retain the window with image_set_owned. */
typedef struct {
    MvImage *image;
    MvImageRegion region;
    double pivot_x, pivot_y;
} MvImageGraphic;
/* Append a retained image-region command in world coordinates. Region/transform
 * validation matches mv_image_region_valid. Optional owner/release must be paired;
 * success transfers owner, failure preserves it. Images are released before the
 * owner on command clear or process cleanup. C hosts keep the window open. */
MvResult mv_process_draw_image_region_owned(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform,
    void *owner, MvResourceDestroy release);
MvResult mv_process_draw_image_region(MvContext *ctx, MvProcessRef process,
    MvImage *image, MvImageRegion region, MvImageTransform transform);
MvResult mv_process_image_set(MvContext *ctx, MvProcessRef process, MvImageGraphic graphic);
/* As image_set, with an optional lifetime owner. owner/release must both be
 * NULL or both non-NULL. Success transfers owner; failure leaves it with the
 * caller and never calls release. Replacement/clear/process cleanup/shutdown
 * calls release exactly once, after releasing the stored native image.
 * release must not unwind, call process/context operations or replace graphs.
 * It may release the window after all other platform uses have ended.
 * This permits bindings to retain their window through native graph lifetime. */
MvResult mv_process_image_set_owned(MvContext *ctx, MvProcessRef process,
    MvImageGraphic graphic, void *owner, MvResourceDestroy release);
MvResult mv_process_image_get(MvContext *ctx, MvProcessRef process, MvImageGraphic *out, int *present);
/* Set a graph-scoped palette override. The graph must be indexed and palette
 * size must match its source palette. NULL resets to the image's default.
 * Success retains the palette; get returns a borrowed pointer (or NULL if no
 * override). The pointer is valid until the override or graph changes or the
 * process ends. Outputs and graph remain unchanged on error. */
MvResult mv_process_image_palette_set(MvContext *ctx, MvProcessRef process, MvPalette *palette);
MvResult mv_process_image_palette_get(MvContext *ctx, MvProcessRef process, MvPalette **out);

/* Copied visual frames. Duration is 1..3600000000 microseconds. */
typedef struct { MvImageGraphic graphic; uint64_t duration_us; } MvImageAnimationFrame;
/* Assign 1..8192 copied frames with retained images and an optional owner.
 * Owner/release transfer follows image_set_owned. Loop is 0 or 1; integer rate
 * must match host ticks (1..1000000). Validation/allocation failure preserves
 * the prior graph, clock and owner. Initial selection is frame zero; the same
 * native clock phase selects subsequent images. Default collision geometry is
 * the fixed local union of all frames, matching Lua animation bounds.
 * Degenerate/non-finite union geometry fails without changing the process.
 * Sleep/freeze pause; cadence does not alter speed. Non-looping holds the end.
 * Graph replacement/clear and process/context cleanup stop and release it.
 * Clock get remains available (graph_id = index+1); separate clock set/clear
 * returns MV_BUSY while bound. Explicit colliders keep their existing rules.
 * No backend work is performed by the core scheduler. Keep the C window live
 * through cleanup or transfer a binding owner that retains it. */
MvResult mv_process_image_animation_set_owned(MvContext *ctx, MvProcessRef process,
    const MvImageAnimationFrame *frames, size_t count, int loop, unsigned tick_rate,
    void *owner, MvResourceDestroy release);
MvResult mv_process_image_animation_set(MvContext *ctx, MvProcessRef process,
    const MvImageAnimationFrame *frames, size_t count, int loop, unsigned tick_rate);

/* Bind existing immutable timing to one copied graphic per definition frame.
 * Count must match animation_count. Definition IDs/durations/looping remain
 * unchanged; the process retains the definition and all images on success.
 * Owner transfer, validation, bound-clock protection and cleanup follow the
 * image-animation setters. Failure preserves the prior graph/clock/owner. */
MvResult mv_process_image_animation_bind_owned(MvContext *ctx, MvProcessRef process,
    MvAnimation *definition, const MvImageGraphic *frames, size_t count,
    unsigned tick_rate, void *owner, MvResourceDestroy release);

/* Region and pivot use source pixels. Position uses window pixels; rotation
 * is clockwise in degrees. Scale must be positive. Returns 1 if valid. */
int mv_image_region_valid(const MvImage *image, MvImageRegion region, MvImageTransform transform);
/* Draw between begin and end. Returns 0 for invalid arguments. */
int mv_image_draw_region(const MvImage *image, MvImageRegion region, MvImageTransform transform);
void mv_window_flush(void);
void mv_window_end(void);
/* Monotonic elapsed clock in seconds with an unspecified origin. Available
 * without a window. Return 0 on clock failure. For an explicit failure result,
 * use mv_monotonic_time. */
double mv_platform_time(void);
/* Nonpositive, nonfinite, or unrepresentable durations are ignored.
 * Durations must be below UINT32_MAX/1000 seconds on Windows and INT_MAX
 * seconds on other platforms. The wait can end early if interrupted. */
void mv_platform_wait(double seconds);

/* Write monotonic elapsed-time clock seconds with an unspecified origin.
 * Return 1 on success, or 0 without changing the output on failure. */
int mv_monotonic_time(double *seconds);

#ifdef __cplusplus
}
#endif
#endif
