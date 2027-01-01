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

/* realpath is a POSIX.1-2008 interface, including under strict C11 builds. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include "malvado/camera.h"
#include "malvado/platform.h"
#include "input_internal.h"
#include "render_internal.h"
#include "presentation_internal.h"
#include "log_internal.h"
#include "../core/camera_internal.h"
#include "../core/context_internal.h"
#include "../core/draw_geometry.h"
#include "../core/process.h"
#include "../core/process_graphics.h"
#include "../core/indexed_image.h"
#include "../core/pixel_ops.h"
#include "../core/storage_internal.h"
#include "raylib.h"
#ifdef MV_DESKTOP_GLFW
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "external/glad.h"
#ifdef __APPLE__
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#include <CoreGraphics/CoreGraphics.h>
#endif
#endif
#ifdef __ANDROID__
#include "android_window.h"
#include <GLES2/gl2.h>
#include <pthread.h>
#endif
#include "rlgl.h"
#include <math.h>
#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdatomic.h>
#ifdef MV_DESKTOP_GLFW
#include "window_placement.h"
#endif

static int image_draw_region_palette(const MvImage *image, MvPalette *palette,
    MvImageRegion region, MvImageTransform transform, int rebased);
int malvado_image_indexed_palette_size(const MvImage *image, size_t *out);
MvResult malvado_image_palette_lease(MvImage *image, MvPalette *palette, int acquire);
#ifdef __ANDROID__
#include <android/log.h>
#endif

enum { INDEXED_VARIANT_SLOTS = 4 };
#define INDEXED_VARIANT_BYTE_LIMIT (16u * 1024u * 1024u)
#define INDEXED_PIXEL_LIMIT (4u * 1024u * 1024u)
typedef struct {
    MvPalette *palette;
    MvColor snapshot[256];
    Texture2D texture;
    size_t leases, bytes;
    uint64_t failure_frame;
    int failure_logged;
} IndexedVariant;

typedef struct {
    uint8_t *indices, *mask;
    size_t pixel_count, palette_count, variant_bytes;
    MvPalette *source_palette;
    MvColor default_snapshot[256];
    uint64_t default_failure_frame;
    int default_failure_logged;
    IndexedVariant variants[INDEXED_VARIANT_SLOTS];
} IndexedImage;

struct MvImage {
    Texture2D texture;
    size_t references;
    char *path;
    IndexedImage *indexed;
    /* Packed RGBA8 pixels of a mutable image, otherwise NULL. Dirty pixels
     * differ from the texture until the next draw uploads them. */
    uint8_t *pixels;
    int dirty;
    size_t reload_complex;
    struct MvImage *next;
    struct MvImage *next_live;
};
/* Weak index: only immutable entries are reusable by the image cache.
 * Independently decoded file-backed entries only participate in preflight. */
static MvImage *image_sources;

static char *
image_resolve_path(const char *path)
{
#ifdef _WIN32
    return _fullpath(NULL, path, 0);
#else
    return realpath(path, NULL);
#endif
}

static void
image_register_source(MvImage *image, char *path)
{
    image->path = path;
    image->next = image_sources;
    image_sources = image;
}

static int
image_path_equal(const char *left, const char *right)
{
#ifdef _WIN32
    for (; *left && *right; ++left, ++right) {
        char a = *left == '/' ? '\\' : *left;
        char b = *right == '/' ? '\\' : *right;
        if (a != b) return 0;
    }
    return *left == *right;
#else
    return strcmp(left, right) == 0;
#endif
}
static MvImage *live_image_list;
static uint64_t image_render_frame;

static void
image_live_register(MvImage *image)
{
    image->next_live = live_image_list;
    live_image_list = image;
}

static void
image_render_frame_advance(void)
{
    if (++image_render_frame != 0) return;
    /* Clear stamps on wrap so an ancient frame ID cannot suppress retries. */
    image_render_frame = 1;
    for (MvImage *image = live_image_list; image; image = image->next_live) {
        if (!image->indexed) continue;
        image->indexed->default_failure_frame = 0;
        for (size_t i = 0; i < INDEXED_VARIANT_SLOTS; ++i)
            image->indexed->variants[i].failure_frame = 0;
    }
}
typedef struct {
    Sound original;
    size_t references;
} SharedSound;
struct MvSound {
    Sound sound;
    SharedSound *shared;
    int alias, paused;
};
struct MvMusic {
    Music stream;
    int paused, active;
    struct MvMusic *next;
};
/* Borrowed index; loaded streams retain no extra reference to their device. */
static MvMusic *music_streams;
struct MvFont {
    size_t references;
    Font font;
};

enum { TEXT_QUEUE_CAPACITY = 256 };
static uint32_t text_queue[TEXT_QUEUE_CAPACITY];
static size_t text_head, text_count;
#ifdef __ANDROID__
static pthread_mutex_t text_mutex = PTHREAD_MUTEX_INITIALIZER;
#endif

static void
text_input_clear(void)
{
#ifdef __ANDROID__
    pthread_mutex_lock(&text_mutex);
#endif
    text_head = 0;
    text_count = 0;
#ifdef __ANDROID__
    pthread_mutex_unlock(&text_mutex);
#endif
}
static int drawing_active, clip_active, scroll_active;
static MvGameResolution configured_game;
static int game_resolution_active, game_target_active, game_target_presented;
static RenderTexture2D game_target;
static int game_framebuffer_width, game_framebuffer_height;
static MvCameraViewport current_clip;
static float current_scroll_x, current_scroll_y;
typedef struct {
    MvCameraViewport clip;
    /* Ordinary unit views keep the legacy translation. Other views rebase
     * world coordinates in double precision before submitting floats. */
    double x, y, zoom, origin_x, origin_y;
    int scissor, rebased;
} ProcessRenderView;
static ProcessRenderView active_process_view;
static int process_view_rebase_active;
static int view_coordinate_valid(double local, double zoom, double offset);
static int process_view_local(double x, double y, double *local_x, double *local_y);
#define STROKE_DEPTH_STEPS 32768 /* Safe for 16-bit depth buffers. */
static size_t stroke_depth; /* Steps used since the last depth clear. */
typedef struct {
    MvColor tint;
    double alpha;
    MvBlend blend;
} ProcessDrawStyle;
static ProcessDrawStyle process_draw_style = {{255, 255, 255, 255}, 1, MV_BLEND_ALPHA};
static int process_draw_style_active;
static Shader multiply_shader;
static int multiply_shader_attempted;
#ifdef MV_VISUAL_TEST_HOOKS
static int test_multiply_shader_failure;
static unsigned test_multiply_shader_attempt_count, test_multiply_shader_unload_count;
static int test_multiply_shader_fell_back;
static unsigned test_indexed_texture_failures, test_indexed_texture_attempts;
static unsigned test_indexed_texture_warnings;
static unsigned test_image_upload_count;
static int test_texture_limit;
#endif
static uint64_t window_end_calls, live_images, live_fonts, live_sound_samples;
static uint64_t live_music_streams, live_sound_instances;
static int backend_log_configured;
static int backend_log_native;
static atomic_flag backend_log_lock = ATOMIC_FLAG_INIT;
static atomic_int lua_backend_log_override = -1;
static atomic_int backend_effective_log_threshold = MV_DIAG_WARN;
static atomic_int backend_base_log_threshold = MV_DIAG_WARN;
static _Thread_local struct {
    int active, captured, emitted, ray_level;
    char message[1024];
} backend_startup_scope;
/* These markers are thread-local. A snapshot on another thread must not query
 * raylib or read counters that belong to the window/audio owner. */
static _Thread_local int sdk_window_session, sdk_audio_session;

static void
diagnostic_increment(uint64_t *value)
{
    if (*value != UINT64_MAX) ++*value;
}

static int
backend_level(const char *name)
{
    static const char *const names[] = {"trace", "debug", "info", "warn", "error", "off"};
    for (int level = MV_DIAG_TRACE; level <= MV_DIAG_OFF; ++level) {
        const char *expected = names[level];
        size_t i = 0;
        while (name[i] && expected[i] &&
               (name[i] == expected[i] ||
                (name[i] >= 'A' && name[i] <= 'Z' && name[i] - 'A' + 'a' == expected[i]))) ++i;
        if (!name[i] && !expected[i]) return level;
    }
    return MV_DIAG_WARN;
}

#ifdef __ANDROID__
static void
backend_android_sink(const char *record, size_t length, void *user)
{
    (void)length;
    __android_log_write(*(const int *)user, "raylib", record);
}
#endif

static void
backend_emit(MvDiagnosticLevel level, const char *prefix, const char *message,
             size_t message_length, int android_priority)
{
    char text[1200];
    int formatted = snprintf(text, sizeof(text), "%s%.*s", prefix,
                             (int)message_length, message ? message : "");
    if (formatted < 0) return;
    size_t length = (size_t)formatted;
    if (length >= sizeof(text)) length = sizeof(text) - 1;
#ifdef __ANDROID__
    malvado_diagnostic_backend_emit(level, text, length, backend_android_sink,
                                    &android_priority);
#else
    (void)android_priority;
    malvado_diagnostic_backend_emit(level, text, length, NULL, NULL);
#endif
}

static void
backend_trace_log(int ray_level, const char *format, va_list args)
{
    MvDiagnosticLevel level;
    switch (ray_level) {
    case LOG_TRACE: level = MV_DIAG_TRACE; break;
    case LOG_DEBUG: level = MV_DIAG_DEBUG; break;
    case LOG_INFO: level = MV_DIAG_INFO; break;
    case LOG_WARNING: level = MV_DIAG_WARN; break;
    case LOG_ERROR: level = MV_DIAG_ERROR; break;
    case LOG_FATAL: level = MV_DIAG_ERROR; break;
    default: return;
    }
    int threshold = atomic_load_explicit(&backend_effective_log_threshold, memory_order_relaxed);
    int filtered = ray_level != LOG_FATAL &&
        (threshold == MV_DIAG_OFF || level < threshold);
    int capture_startup = backend_startup_scope.active &&
        ray_level >= LOG_WARNING && ray_level <= LOG_ERROR &&
        (!backend_startup_scope.captured || ray_level > backend_startup_scope.ray_level);
    if (filtered && !capture_startup) return;

    char message[1024];
    int formatted = vsnprintf(message, sizeof(message), format, args);
    size_t length = formatted < 0 ? 0 : (size_t)formatted;
    if (length >= sizeof(message)) length = sizeof(message) - 1;
    if (filtered) {
        /* Keep the first cause at each severity. Raylib can follow it with a
         * more general warning as the error unwinds through its init code. */
        memcpy(backend_startup_scope.message, message, length);
        backend_startup_scope.message[length] = '\0';
        backend_startup_scope.ray_level = ray_level;
        backend_startup_scope.captured = 1;
        return;
    }
    if (backend_startup_scope.active && ray_level >= LOG_WARNING)
        backend_startup_scope.emitted = 1;
#ifdef __ANDROID__
    int priority = ANDROID_LOG_WARN;
    if (ray_level == LOG_TRACE) priority = ANDROID_LOG_VERBOSE;
    else if (ray_level == LOG_DEBUG) priority = ANDROID_LOG_DEBUG;
    else if (ray_level == LOG_INFO) priority = ANDROID_LOG_INFO;
    else if (ray_level == LOG_ERROR) priority = ANDROID_LOG_ERROR;
    else if (ray_level == LOG_FATAL) priority = ANDROID_LOG_FATAL;
#endif
    backend_emit(level, ray_level == LOG_FATAL ? "raylib: FATAL: " : "raylib: ",
                 message, length,
#ifdef __ANDROID__
                 priority
#else
                 0
#endif
    );
    if (ray_level == LOG_FATAL) exit(EXIT_FAILURE);
}

/* Raylib exposes mutable process globals for its callback and level. The lock
 * serializes first use by independent SDK window/audio owners. The host must
 * not use raylib concurrently while this installation is made. */
static void
backend_log_configure(void)
{
    while (atomic_flag_test_and_set_explicit(&backend_log_lock, memory_order_acquire)) { }
    if (backend_log_configured) {
        atomic_flag_clear_explicit(&backend_log_lock, memory_order_release);
        return;
    }
    const char *setting = getenv("MALVADO_LOG_LEVEL");
    /* `native` leaves raylib's global callback/level under the embedder's
     * control. Other values select the backend-only threshold. */
    if (setting && strcmp(setting, "native") == 0) {
        backend_log_native = 1;
        backend_log_configured = 1;
        atomic_flag_clear_explicit(&backend_log_lock, memory_order_release);
        return;
    }
    int base_threshold = setting ? backend_level(setting) : MV_DIAG_WARN;
    atomic_store_explicit(&backend_base_log_threshold, base_threshold, memory_order_relaxed);
    int override = atomic_load_explicit(&lua_backend_log_override, memory_order_relaxed);
    int threshold = override >= MV_DIAG_TRACE && override <= MV_DIAG_OFF ? override : base_threshold;
    atomic_store_explicit(&backend_effective_log_threshold, threshold,
                          memory_order_release);
    SetTraceLogCallback(backend_trace_log);
    /* Raylib's earlier native threshold check would otherwise discard logs
     * before our callback, including fatal records that must still exit. */
    SetTraceLogLevel(LOG_TRACE);
    backend_log_configured = 1;
    atomic_flag_clear_explicit(&backend_log_lock, memory_order_release);
}

static void
backend_startup_begin(void)
{
    backend_startup_scope.active = 1;
    backend_startup_scope.captured = 0;
    backend_startup_scope.emitted = 0;
    backend_startup_scope.ray_level = 0;
    backend_startup_scope.message[0] = '\0';
}

static void
backend_startup_finish(const char *service, int succeeded, int preserve_warning)
{
    int captured = backend_startup_scope.captured;
    int emitted = backend_startup_scope.emitted;
    int ray_level = backend_startup_scope.ray_level;
    char detail[sizeof(backend_startup_scope.message)];
    memcpy(detail, backend_startup_scope.message, sizeof(detail));
    backend_startup_scope.active = 0;

    int threshold = atomic_load_explicit(&backend_effective_log_threshold, memory_order_relaxed);
    if (backend_log_native || threshold < MV_DIAG_ERROR) return;
    if (captured && !emitted && (!succeeded || preserve_warning)) {
        backend_emit(MV_DIAG_ERROR, ray_level == LOG_ERROR ? "raylib: startup error: " :
                     "raylib: startup warning: ", detail, strlen(detail),
#ifdef __ANDROID__
                     ANDROID_LOG_ERROR
#else
                     0
#endif
        );
    } else if (!succeeded && !emitted && !captured) {
        char message[128];
        int formatted = snprintf(message, sizeof(message), "%s initialization failed", service);
        if (formatted < 0) return;
        size_t length = (size_t)formatted;
        if (length >= sizeof(message)) length = sizeof(message) - 1;
        backend_emit(MV_DIAG_ERROR, "raylib: ", message, length,
#ifdef __ANDROID__
                     ANDROID_LOG_ERROR
#else
                     0
#endif
        );
    }
}

void
malvado_platform_lua_log_level_set(int level)
{
    if (level < MV_DIAG_TRACE || level > MV_DIAG_OFF) return;
    while (atomic_flag_test_and_set_explicit(&backend_log_lock, memory_order_acquire)) { }
    atomic_store_explicit(&lua_backend_log_override, level, memory_order_relaxed);
    if (backend_log_configured && !backend_log_native)
        atomic_store_explicit(&backend_effective_log_threshold, level, memory_order_release);
    atomic_flag_clear_explicit(&backend_log_lock, memory_order_release);
}

void
malvado_platform_lua_log_level_reset(void)
{
    while (atomic_flag_test_and_set_explicit(&backend_log_lock, memory_order_acquire)) { }
    atomic_store_explicit(&lua_backend_log_override, -1, memory_order_relaxed);
    if (backend_log_configured && !backend_log_native)
        atomic_store_explicit(&backend_effective_log_threshold,
            atomic_load_explicit(&backend_base_log_threshold, memory_order_relaxed),
            memory_order_release);
    atomic_flag_clear_explicit(&backend_log_lock, memory_order_release);
}

#ifdef MV_DESKTOP_GLFW
/* A non-NULL pointer also identifies the owner thread without reading
 * shared window state from threads that do not own the window. */
static _Thread_local GLFWwindow *owned_window;
static GLFWjoystickfun previous_joystick_callback;
static int watch_session_callbacks_installed;
static GLFWwindowsizefun previous_window_size_callback;
static unsigned changed_pad_slots;
static int saved_window_x, saved_window_y, saved_window_width, saved_window_height;
static int saved_window_frame_top;
static int window_restore_pending;
static MvWindowRect previous_monitor_bounds;
static int previous_monitor_bounds_valid;

static void
pad_hotplug(int slot, int event)
{
    if (slot >= 0 && slot < MV_INPUT_PAD_SLOTS) {
        /* raylib samples buttons before dispatching hotplug events. Wait for
         * the next sample before exposing the replacement device's state. */
        changed_pad_slots |= 1u << slot;
        mv_pad_sample(slot, 0, 0);
    }
    if (previous_joystick_callback)
        previous_joystick_callback(slot, event);
}

static void
window_size_changed(GLFWwindow *window, int width, int height)
{
    if (window == owned_window)
        mv_window_resize_sample(width, height);
    if (previous_window_size_callback)
        previous_window_size_callback(window, width, height);
}
#endif

int
mv_pad_connected(int slot)
{
    if (slot < 0 || slot >= MV_INPUT_PAD_SLOTS || !IsWindowReady())
        return 0;
#ifdef MV_DESKTOP_GLFW
    if (changed_pad_slots & (1u << slot))
        return 0;
#endif
    return IsGamepadAvailable(slot);
}

int
mv_pad_button_down(int slot, MvPadButton button)
{
    static const int buttons[] = {
        GAMEPAD_BUTTON_RIGHT_FACE_DOWN, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,
        GAMEPAD_BUTTON_RIGHT_FACE_LEFT, GAMEPAD_BUTTON_RIGHT_FACE_UP,
        GAMEPAD_BUTTON_LEFT_FACE_UP, GAMEPAD_BUTTON_LEFT_FACE_DOWN,
        GAMEPAD_BUTTON_LEFT_FACE_LEFT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
        GAMEPAD_BUTTON_LEFT_TRIGGER_1, GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
        GAMEPAD_BUTTON_MIDDLE_LEFT, GAMEPAD_BUTTON_MIDDLE_RIGHT
    };
    if ((int)button < 0 || (size_t)button >= sizeof(buttons) / sizeof(buttons[0]) || !mv_pad_connected(slot))
        return 0;
    return IsGamepadButtonDown(slot, buttons[button]);
}

float
mv_pad_axis(int slot, MvPadAxis axis)
{
    static const int axes[] = { GAMEPAD_AXIS_LEFT_X, GAMEPAD_AXIS_LEFT_Y,
                                GAMEPAD_AXIS_RIGHT_X, GAMEPAD_AXIS_RIGHT_Y,
                                GAMEPAD_AXIS_LEFT_TRIGGER, GAMEPAD_AXIS_RIGHT_TRIGGER };
    if ((int)axis < 0 || (size_t)axis >= sizeof(axes) / sizeof(axes[0]) || !mv_pad_connected(slot))
        return 0;
    if (GetGamepadAxisCount(slot) <= axes[axis])
        return 0;
    float value = GetGamepadAxisMovement(slot, axes[axis]);
    if (!isfinite(value))
        return 0;
    if (value < -1) value = -1;
    if (value > 1) value = 1;
    return axis == MV_PAD_LEFT_TRIGGER || axis == MV_PAD_RIGHT_TRIGGER ? (value + 1) / 2 : value;
}

int
mv_audio_open(void)
{
    if (IsAudioDeviceReady()) {
        sdk_audio_session = 1;
        return 1;
    }
    backend_log_configure();
    backend_startup_begin();
    InitAudioDevice();
    int opened = IsAudioDeviceReady();
    backend_startup_finish("audio device", opened, 0);
    sdk_audio_session = opened;
#ifdef __ANDROID__
    if (opened) mv_android_audio_attach();
#endif
    return opened;
}

void
mv_audio_close(void)
{
    if (!IsAudioDeviceReady()) { sdk_audio_session = 0; return; }
#ifdef __ANDROID__
    mv_android_audio_detach();
#endif
    CloseAudioDevice();
    sdk_audio_session = 0;
}

MvSound *
mv_sound_load(const char *path)
{
    if (!path || !IsAudioDeviceReady() || !IsFileExtension(path, ".wav"))
        return NULL;
    Sound loaded = LoadSound(path);
    if (!IsSoundValid(loaded))
        return NULL;
    MvSound *sound = malloc(sizeof(*sound));
    SharedSound *shared = malloc(sizeof(*shared));
    if (!sound || !shared) {
        free(sound);
        free(shared);
        UnloadSound(loaded);
        return NULL;
    }
    sound->sound = loaded;
    sound->shared = shared;
    sound->alias = 0;
    sound->paused = 0;
    *shared = (SharedSound){loaded, 1};
    diagnostic_increment(&live_sound_samples);
    diagnostic_increment(&live_sound_instances);
    return sound;
}

MvSound *
mv_sound_clone(const MvSound *sound)
{
    if (!sound || !IsAudioDeviceReady() || sound->shared->references == SIZE_MAX)
        return NULL;
    MvSound *copy = malloc(sizeof(*copy));
    if (!copy)
        return NULL;
    Sound alias = LoadSoundAlias(sound->shared->original);
    if (!IsSoundValid(alias)) {
        free(copy);
        return NULL;
    }
    sound->shared->references++;
    *copy = (MvSound){alias, sound->shared, 1, 0};
    diagnostic_increment(&live_sound_instances);
    return copy;
}

void
mv_sound_destroy(MvSound *sound)
{
    if (!sound)
        return;
    SharedSound *shared = sound->shared;
    if (sound->alias)
        UnloadSoundAlias(sound->sound);
    else
        StopSound(sound->sound);
    if (--shared->references == 0) {
        UnloadSound(shared->original);
        free(shared);
        if (live_sound_samples) --live_sound_samples;
    }
    if (live_sound_instances) --live_sound_instances;
    free(sound);
}

int
mv_sound_play(MvSound *sound)
{
    if (!sound || !IsAudioDeviceReady())
        return 0;
    PlaySound(sound->sound);
    sound->paused = 0;
    return 1;
}

int
mv_sound_stop(MvSound *sound)
{
    if (!sound || !IsAudioDeviceReady())
        return 0;
    StopSound(sound->sound);
    sound->paused = 0;
    return 1;
}

int
mv_sound_pause(MvSound *sound)
{
    if (!sound || !IsAudioDeviceReady())
        return 0;
    if (IsSoundPlaying(sound->sound)) sound->paused = 1;
    PauseSound(sound->sound);
    return 1;
}

int
mv_sound_resume(MvSound *sound)
{
    if (!sound || !IsAudioDeviceReady())
        return 0;
    ResumeSound(sound->sound);
    sound->paused = 0;
    return 1;
}

int
mv_sound_playing(const MvSound *sound)
{
    return sound && IsAudioDeviceReady() && IsSoundPlaying(sound->sound);
}

int
mv_sound_paused(const MvSound *sound)
{
    return sound && IsAudioDeviceReady() && sound->paused;
}

int
mv_sound_set_volume(MvSound *sound, float volume)
{
    if (!sound || !IsAudioDeviceReady() || !isfinite(volume) || volume < 0 || volume > 1)
        return 0;
    SetSoundVolume(sound->sound, volume);
    return 1;
}

MvMusic *
mv_music_load(const char *path, int loop)
{
    if (!path || !IsAudioDeviceReady() || (loop != 0 && loop != 1) ||
        (!IsFileExtension(path, ".wav") && !IsFileExtension(path, ".ogg")))
        return NULL;
    Music stream = LoadMusicStream(path);
    if (!IsMusicValid(stream)) {
        UnloadMusicStream(stream);
        return NULL;
    }
    MvMusic *music = malloc(sizeof(*music));
    if (!music) {
        UnloadMusicStream(stream);
        return NULL;
    }
    stream.looping = loop != 0;
    music->stream = stream;
    music->paused = music->active = 0;
    music->next = music_streams;
    music_streams = music;
    diagnostic_increment(&live_music_streams);
    return music;
}

void
mv_music_destroy(MvMusic *music)
{
    if (!music)
        return;
    MvMusic **link = &music_streams;
    while (*link && *link != music) link = &(*link)->next;
    if (*link) *link = music->next;
    UnloadMusicStream(music->stream);
    free(music);
    if (live_music_streams) --live_music_streams;
}

int
mv_music_play(MvMusic *music)
{
    if (!music || !IsAudioDeviceReady())
        return 0;
    PlayMusicStream(music->stream);
    music->active = 1;
    music->paused = 0;
    return 1;
}

int
mv_music_update(MvMusic *music)
{
    if (!music || !IsAudioDeviceReady())
        return 0;
    UpdateMusicStream(music->stream);
    if (music->active && !music->paused && !IsMusicStreamPlaying(music->stream))
        music->active = 0;
    return 1;
}

int
mv_music_stop(MvMusic *music)
{
    if (!music || !IsAudioDeviceReady())
        return 0;
    StopMusicStream(music->stream);
    music->active = music->paused = 0;
    return 1;
}

int
mv_music_pause(MvMusic *music)
{
    if (!music || !IsAudioDeviceReady())
        return 0;
    if (IsMusicStreamPlaying(music->stream)) music->paused = 1;
    PauseMusicStream(music->stream);
    return 1;
}

int
mv_music_resume(MvMusic *music)
{
    if (!music || !IsAudioDeviceReady())
        return 0;
    ResumeMusicStream(music->stream);
    music->paused = 0;
    return 1;
}

int
mv_music_playing(const MvMusic *music)
{
    return music && IsAudioDeviceReady() && IsMusicStreamPlaying(music->stream);
}

int
mv_music_paused(const MvMusic *music)
{
    return music && IsAudioDeviceReady() && music->paused;
}

int
mv_audio_update(void)
{
    if (!IsAudioDeviceReady()) return 0;
    for (MvMusic *music = music_streams; music; music = music->next)
        if (music->active && !music->paused)
            (void)mv_music_update(music);
    return 1;
}

int
mv_music_set_volume(MvMusic *music, float volume)
{
    if (!music || !IsAudioDeviceReady() || !isfinite(volume) || volume < 0 || volume > 1)
        return 0;
    SetMusicVolume(music->stream, volume);
    return 1;
}

static int watch_suspend_window, watch_resume_window;
static int watch_authored_width, watch_authored_height;

void
malvado_watch_window_retain(void)
{
    if (IsWindowReady()) watch_suspend_window = 1;
}

static void
watch_reuse_window_failure(const char *operation)
{
    TraceLog(LOG_ERROR, "Cannot %s on the retained window; keeping it for the next save",
             operation);
    malvado_watch_window_retain();
    mv_window_close();
}

void
malvado_watch_window_finish(int retain)
{
    /* A retired session has already detached its callbacks and resources. */
    if (retain && watch_resume_window) return;
    if (retain && IsWindowReady()) watch_suspend_window = 1;
    if (!retain) {
        watch_suspend_window = 0;
        watch_resume_window = 0;
    }
    mv_window_close();
}

#ifdef MV_DESKTOP_GLFW
static int
watch_restore_for_authored_resize(void)
{
    if (!IsWindowMinimized() && !IsWindowMaximized()) return 1;
    if (!mv_window_restore()) return 0;
    /* Some window managers acknowledge restore asynchronously. Do not wait
     * indefinitely or run game code before the authored settings apply. */
    double deadline = glfwGetTime() + 0.25;
    while (IsWindowMinimized() || IsWindowMaximized()) {
        double remaining = deadline - glfwGetTime();
        if (remaining <= 0 || WindowShouldClose()) return 0;
        glfwWaitEventsTimeout(remaining < 0.01 ? remaining : 0.01);
    }
    return 1;
}
#endif

int
malvado_watch_window_idle(void)
{
    if (!IsWindowReady()) return 0;
    if (WindowShouldClose()) {
        malvado_watch_window_finish(0);
        return 0;
    }
    BeginDrawing();
    ClearBackground((Color){245, 245, 245, 255});
    DrawText("Malvado watch: waiting for changes", 16, 16, 20, (Color){64, 64, 64, 255});
    EndDrawing();
    return 1;
}

static int
window_open_options_internal(const MvWindowOptions *options, const MvGameResolution *game,
                             int resizable)
{
    if (!options) return 0;
    if (game && !mv_game_resolution_valid(game)) return 0;
#ifndef MV_DESKTOP_GLFW
    if (game || !resizable) return 0;
#endif
    int width = options->width, height = options->height;
    const char *title = options->title;
    MvWindowMode mode = options->mode;
    int reuse = watch_resume_window && IsWindowReady();
    watch_resume_window = 0;
    if (width <= 0 || height <= 0 || !title || (IsWindowReady() && !reuse) ||
        (resizable != 0 && resizable != 1)) return 0;
    if (mode < MV_WINDOW_MODE_WINDOWED || mode > MV_WINDOW_MODE_FULLSCREEN) return 0;
#ifndef MV_DESKTOP_GLFW
    if (mode != MV_WINDOW_MODE_WINDOWED) return 0;
#endif
    process_draw_style = (ProcessDrawStyle){{255, 255, 255, 255}, 1, MV_BLEND_ALPHA};
    process_draw_style_active = 0;
    multiply_shader = (Shader){0};
    multiply_shader_attempted = 0;
    text_input_clear();
#ifdef __ANDROID__
    if (!mv_android_window_wait_surface()) return 0;
#endif
    backend_log_configure();
    int opened = 1;
    if (!reuse) {
#ifdef MV_DESKTOP_GLFW
        /* Raylib's SetConfigFlags only sets bits. Reconcile a stale resizable
         * flag after InitWindow, when the new GLFW window exists. */
        SetConfigFlags((resizable ? FLAG_WINDOW_RESIZABLE : 0) |
                       FLAG_WINDOW_HIDDEN | FLAG_WINDOW_ALWAYS_RUN);
#endif
        backend_startup_begin();
        InitWindow(width, height, title);
        opened = IsWindowReady();
        backend_startup_finish("window", opened,
#ifdef __ANDROID__
                               1
#else
                               0
#endif
        );
        if (!opened) return 0;
#ifdef MV_DESKTOP_GLFW
        if (!resizable) ClearWindowState(FLAG_WINDOW_RESIZABLE);
#endif
    } else {
        SetWindowTitle(title);
        if (resizable) SetWindowState(FLAG_WINDOW_RESIZABLE);
        else ClearWindowState(FLAG_WINDOW_RESIZABLE);
    }
    sdk_window_session = 1;
    window_end_calls = 0;
    mv_input_open();
#ifdef MV_DESKTOP_GLFW
    owned_window = glfwGetCurrentContext();
    window_restore_pending = 0;
    previous_monitor_bounds_valid = 0;
    if (mode != MV_WINDOW_MODE_WINDOWED && glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        TraceLog(LOG_ERROR, "Non-windowed window modes are not supported on Wayland; use windowed mode");
        mv_window_close();
        return 0;
    }
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) {
        MvWindowMode attached_mode;
        if (!mv_window_mode(&attached_mode)) {
            mv_window_close();
            return 0;
        }
        /* Preserve the windowed restore rectangle across retained fullscreen
         * or borderless generations. The attached display bounds are not the
         * user's saved windowed placement. */
        if (attached_mode == MV_WINDOW_MODE_WINDOWED) {
            glfwGetWindowPos(owned_window, &saved_window_x, &saved_window_y);
            glfwGetWindowSize(owned_window, &saved_window_width, &saved_window_height);
        }
    }
    changed_pad_slots = 0;
    previous_joystick_callback = glfwSetJoystickCallback(pad_hotplug);
    previous_window_size_callback =
        glfwSetWindowSizeCallback(owned_window, window_size_changed);
    watch_session_callbacks_installed = 1;
#endif
#ifdef __ANDROID__
    mv_android_window_attach();
#endif
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
#ifdef MV_DESKTOP_GLFW
    /* Raylib tracks hidden state separately from GLFW visibility. Clear it
     * with the helper while windowed. GLFW may ignore show on attached fullscreen. */
    if (!reuse) {
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        if (!glfwGetWindowAttrib(owned_window, GLFW_VISIBLE))
            glfwShowWindow(owned_window);
    }
    if (!reuse && !glfwGetWindowAttrib(owned_window, GLFW_VISIBLE)) {
        TraceLog(LOG_ERROR, "Cannot show the Malvado window");
        mv_window_close();
        return 0;
    }
    if (reuse) {
        MvWindowMode actual;
        int authored_size_changed =
            width != watch_authored_width || height != watch_authored_height;
        int mode_ready = 0;
        /* Lua-authored modes are known only after top-level Lua runs. Apply
         * them to this retained window; only restore windowed placement when
         * leaving a non-windowed mode, then apply any authored resize below. */
        if (!mv_window_mode(&actual)) {
            watch_reuse_window_failure("inspect Lua-authored window mode");
            return 0;
        }
        mode_ready = actual == mode && !authored_size_changed;
        if (!mode_ready) {
            if (actual != MV_WINDOW_MODE_WINDOWED &&
                !mv_window_set_mode(MV_WINDOW_MODE_WINDOWED)) {
                watch_reuse_window_failure("restore the retained windowed placement");
                return 0;
            }
            /* An authored size change is explicit. If the authored dimensions
             * are unchanged, preserve the size the user or window manager chose. */
            if (authored_size_changed &&
                (!watch_restore_for_authored_resize() || !mv_window_set_size(width, height))) {
                watch_reuse_window_failure("apply the authored retained-window size");
                return 0;
            }
        }
        if (!mode_ready && mode != MV_WINDOW_MODE_WINDOWED && !mv_window_set_mode(mode)) {
            watch_reuse_window_failure("apply the Lua-authored window mode");
            return 0;
        }
    } else if (mode != MV_WINDOW_MODE_WINDOWED && !mv_window_set_mode(mode)) {
        mv_window_close();
        return 0;
    }
    watch_authored_width = width;
    watch_authored_height = height;
    int startup_width, startup_height;
    glfwGetWindowSize(owned_window, &startup_width, &startup_height);
    mv_window_resize_sample(startup_width, startup_height);
#endif
    if (game) {
        configured_game = *game;
        game_resolution_active = 1;
        game_target = LoadRenderTexture(game->width, game->height);
        if (!IsRenderTextureValid(game_target) || !rlFramebufferComplete(game_target.id)) {
            if (game_target.id) UnloadRenderTexture(game_target);
            game_target = (RenderTexture2D){0};
            game_resolution_active = 0;
            mv_window_close();
            return 0;
        }
        game_target_active = 1;
        SetTextureFilter(game_target.texture, TEXTURE_FILTER_POINT);
    }
    return 1;
}

int
mv_window_open_options(const MvWindowOptions *options)
{
    return window_open_options_internal(options, NULL, 1);
}

int
mv_window_open_options_resizable(const MvWindowOptions *options, int resizable)
{
    return window_open_options_internal(options, NULL, resizable);
}

int mv_window_open(int width, int height, const char *title)
{
    MvWindowOptions options = {width, height, title, MV_WINDOW_MODE_WINDOWED};
    return mv_window_open_options(&options);
}

int
mv_window_open_game(const MvWindowOptions *window, const MvGameResolution *game)
{
    return window_open_options_internal(window, game, 1);
}

int
mv_window_open_game_resizable(const MvWindowOptions *window, const MvGameResolution *game,
                              int resizable)
{
    return window_open_options_internal(window, game, resizable);
}

int
mv_window_mode(MvWindowMode *mode)
{
    if (!mode) return 0;
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || glfwGetCurrentContext() != owned_window) return 0;
    GLFWmonitor *monitor = glfwGetWindowMonitor(owned_window);
    if (monitor) *mode = MV_WINDOW_MODE_FULLSCREEN;
    else if (!glfwGetWindowAttrib(owned_window, GLFW_DECORATED)) *mode = MV_WINDOW_MODE_BORDERLESS;
    else *mode = MV_WINDOW_MODE_WINDOWED;
    return 1;
#else
    (void)mode;
    return 0;
#endif
}

#ifdef MV_DESKTOP_GLFW
static int
monitor_bounds_get(GLFWmonitor *monitor, MvWindowRect *bounds)
{
    if (!monitor || !bounds) return 0;
#ifdef __APPLE__
    CGDirectDisplayID display = glfwGetCocoaMonitor(monitor);
    if (display == kCGNullDirectDisplay) return 0;
    CGRect rect = CGDisplayBounds(display);
    if (CGRectIsNull(rect) || CGRectIsInfinite(rect) || rect.size.width <= 0 ||
        rect.size.height <= 0) return 0;
    *bounds = (MvWindowRect){(int)lround(CGRectGetMinX(rect)),
                             (int)lround(CGRectGetMinY(rect)),
                             (int)lround(rect.size.width), (int)lround(rect.size.height)};
#else
    int x = 0, y = 0;
    (void)glfwGetError(NULL);
    glfwGetMonitorPos(monitor, &x, &y);
    if (glfwGetError(NULL) != GLFW_NO_ERROR) return 0;
    const GLFWvidmode *video = glfwGetVideoMode(monitor);
    if (!video) return 0;
    *bounds = (MvWindowRect){x, y, video->width, video->height};
#endif
    return bounds->width > 0 && bounds->height > 0;
}

static int
monitor_workarea_get(GLFWmonitor *monitor, MvWindowRect *area)
{
    int x = 0, y = 0, width = 0, height = 0;
    (void)glfwGetError(NULL);
    glfwGetMonitorWorkarea(monitor, &x, &y, &width, &height);
    if (glfwGetError(NULL) != GLFW_NO_ERROR || width <= 0 || height <= 0) return 0;
    *area = (MvWindowRect){x, y, width, height};
    return 1;
}

static int
monitor_rect_equal(MvWindowRect a, MvWindowRect b)
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

static int
monitor_connected(GLFWmonitor *monitor)
{
    int count = 0;
    GLFWmonitor **monitors = glfwGetMonitors(&count);
    for (int i = 0; monitors && i < count; ++i)
        if (monitors[i] == monitor) return 1;
    return 0;
}

static GLFWmonitor *
monitor_select(GLFWmonitor **monitors, int count, MvWindowRect window,
              GLFWmonitor *attached, int require_workarea,
              MvWindowRect *selected_bounds, MvWindowRect *selected_workarea)
{
    GLFWmonitor *primary = glfwGetPrimaryMonitor();
    MvWindowMonitorChoice choice;
    mv_window_monitor_choice_init(&choice);
    for (int i = 0; i < count; ++i) {
        MvWindowRect bounds = {0}, workarea = {0};
        int bounds_valid = monitor_bounds_get(monitors[i], &bounds);
        int area_valid = monitor_workarea_get(monitors[i], &workarea);
        int previous = previous_monitor_bounds_valid && bounds_valid &&
                       monitor_rect_equal(bounds, previous_monitor_bounds);
        MvWindowRect selection_rect = bounds_valid ? bounds : workarea;
        int candidate_valid = require_workarea ? area_valid : bounds_valid;
        mv_window_monitor_choice_consider(&choice, window, selection_rect, i,
            candidate_valid, monitors[i] == attached,
            previous, monitors[i] == primary);
    }
    int index = mv_window_monitor_choice_result(&choice);
    if (index < 0 || index >= count) return NULL;
    MvWindowRect bounds = {0}, workarea = {0};
    if (selected_bounds && !monitor_bounds_get(monitors[index], &bounds) && !require_workarea)
        return NULL;
    if (selected_workarea && !monitor_workarea_get(monitors[index], &workarea)) return NULL;
    if (selected_bounds) *selected_bounds = bounds;
    if (selected_workarea) *selected_workarea = workarea;
    return monitors[index];
}

static int
monitor_title_reachable(GLFWmonitor **monitors, int count, MvWindowRect window)
{
    for (int i = 0; i < count; ++i) {
        MvWindowRect area;
        if (monitor_workarea_get(monitors[i], &area) &&
            mv_window_title_reachable(window, saved_window_frame_top, area)) return 1;
    }
    return 0;
}
#endif

int
mv_window_set_mode(MvWindowMode mode)
{
#ifdef MV_DESKTOP_GLFW
    if (mode < MV_WINDOW_MODE_WINDOWED || mode > MV_WINDOW_MODE_FULLSCREEN || !owned_window ||
        !IsWindowReady() || glfwGetCurrentContext() != owned_window || drawing_active ||
        IsWindowMinimized() || IsWindowMaximized()) return 0;
    MvWindowMode actual;
    if (!mv_window_mode(&actual)) return 0;
    if (actual == mode && !(mode == MV_WINDOW_MODE_WINDOWED && window_restore_pending)) return 1;
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) return 0;
    GLFWmonitor *monitor = glfwGetWindowMonitor(owned_window);
    int old_x, old_y, old_width, old_height;
    glfwGetWindowPos(owned_window, &old_x, &old_y);
    glfwGetWindowSize(owned_window, &old_width, &old_height);
    if (actual == MV_WINDOW_MODE_WINDOWED && mode != MV_WINDOW_MODE_WINDOWED &&
        !window_restore_pending) {
        saved_window_x = old_x;
        saved_window_y = old_y;
        saved_window_width = old_width;
        saved_window_height = old_height;
        saved_window_frame_top = 0;
        glfwGetWindowFrameSize(owned_window, NULL, &saved_window_frame_top, NULL, NULL);
    }
    int count = 0;
    GLFWmonitor **monitors = glfwGetMonitors(&count);
    if (!monitors || count <= 0) return 0;
    MvWindowRect old_rect = {old_x, old_y, old_width, old_height};
    MvWindowRect saved_rect = {saved_window_x, saved_window_y,
                               saved_window_width, saved_window_height};
    MvWindowRect target_bounds = {0};
    MvWindowRect restored_monitor_bounds = {0};
    int restored_monitor_bounds_valid = 0;
    GLFWmonitor *target = NULL;
    if (mode != MV_WINDOW_MODE_WINDOWED) {
        if (monitor) {
            if (!monitor_bounds_get(monitor, &target_bounds)) return 0;
            target = monitor;
        } else {
            target = monitor_select(monitors, count, old_rect, NULL, 0, &target_bounds, NULL);
        }
        if (!target) return 0;
    }
    int x, y, width, height;
    (void)glfwGetError(NULL);
    if (mode == MV_WINDOW_MODE_FULLSCREEN) {
        const GLFWvidmode *video = glfwGetVideoMode(target);
        if (!video) {
            return 0;
        }
        x = target_bounds.x;
        y = target_bounds.y;
        width = video->width;
        height = video->height;
        (void)glfwGetError(NULL);
        glfwSetWindowAttrib(owned_window, GLFW_DECORATED, GLFW_TRUE);
        if (glfwGetError(NULL) != GLFW_NO_ERROR) {
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED,
                                actual != MV_WINDOW_MODE_BORDERLESS);
            return 0;
        }
        (void)glfwGetError(NULL);
        glfwSetWindowMonitor(owned_window, target, x, y, width, height, video->refreshRate);
        if (glfwGetError(NULL) != GLFW_NO_ERROR) {
            glfwSetWindowMonitor(owned_window, monitor, old_x, old_y, old_width, old_height,
                                 GLFW_DONT_CARE);
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED,
                                actual != MV_WINDOW_MODE_BORDERLESS);
            return 0;
        }
    } else {
        if (mode == MV_WINDOW_MODE_WINDOWED) {
            MvWindowRect restored = saved_rect;
            MvWindowRect restore_bounds = {0}, restore_area = {0};
            GLFWmonitor *restore_monitor = monitor_select(monitors, count, saved_rect, NULL, 1,
                                                           &restore_bounds, &restore_area);
            if (!restore_monitor) return 0;
            if (!monitor_title_reachable(monitors, count, saved_rect)) {
                if (saved_window_frame_top > 0 && saved_window_frame_top < restore_area.height &&
                    (int64_t)restore_area.y + saved_window_frame_top <= INT_MAX) {
                    restore_area.y += saved_window_frame_top;
                    restore_area.height -= saved_window_frame_top;
                }
                if (!mv_window_fit_to_workarea(&restored, restore_area)) return 0;
            }
            x = restored.x; y = restored.y; width = restored.width; height = restored.height;
            restored_monitor_bounds = restore_bounds;
            restored_monitor_bounds_valid = restore_bounds.width > 0 &&
                                           restore_bounds.height > 0;
        } else {
            x = target_bounds.x; y = target_bounds.y;
            width = target_bounds.width; height = target_bounds.height;
            /* Cocoa constrains a titled window to the work area. Remove its
             * decoration before asking for the full logical display bounds. */
            (void)glfwGetError(NULL);
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED, GLFW_FALSE);
            if (glfwGetError(NULL) != GLFW_NO_ERROR) return 0;
        }
        (void)glfwGetError(NULL);
        glfwSetWindowMonitor(owned_window, NULL, x, y, width, height, GLFW_DONT_CARE);
        if (glfwGetError(NULL) != GLFW_NO_ERROR) {
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED,
                                actual != MV_WINDOW_MODE_BORDERLESS);
            return 0;
        }
        (void)glfwGetError(NULL);
        if (mode == MV_WINDOW_MODE_WINDOWED) {
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED, GLFW_TRUE);
        } else if (monitor) {
            /* Leaving exclusive fullscreen can restore a different desktop
             * mode. Size the borderless window to the restored display. */
            MvWindowRect desktop;
            if (monitor_connected(target) && monitor_bounds_get(target, &desktop) &&
                !monitor_rect_equal(desktop, target_bounds)) {
                glfwSetWindowMonitor(owned_window, NULL, desktop.x, desktop.y,
                                     desktop.width, desktop.height, GLFW_DONT_CARE);
            }
        }
        if (glfwGetError(NULL) != GLFW_NO_ERROR) {
            /* Restore the previous placement, attachment and decoration. */
            glfwSetWindowMonitor(owned_window, monitor, old_x, old_y, old_width, old_height,
                                 GLFW_DONT_CARE);
            glfwSetWindowAttrib(owned_window, GLFW_DECORATED,
                                actual != MV_WINDOW_MODE_BORDERLESS);
            return 0;
        }
    }
    if (mode == MV_WINDOW_MODE_WINDOWED) {
        window_restore_pending = 0;
        previous_monitor_bounds = restored_monitor_bounds;
        previous_monitor_bounds_valid = restored_monitor_bounds_valid;
    } else {
        window_restore_pending = 1;
        if (monitor_bounds_get(target, &previous_monitor_bounds))
            previous_monitor_bounds_valid = 1;
    }
    return 1;
#else
    (void)mode;
    return 0;
#endif
}
int
mv_window_set_title(const char *title)
{
    if (!title || !IsWindowReady())
        return 0;
    SetWindowTitle(title);
    return 1;
}

int
mv_window_set_size(int width, int height)
{
#ifdef MV_DESKTOP_GLFW
    if (width <= 0 || height <= 0 || !owned_window || !IsWindowReady() || drawing_active)
        return 0;
    MvWindowMode mode;
    if (glfwGetCurrentContext() != owned_window || !mv_window_mode(&mode) ||
        mode != MV_WINDOW_MODE_WINDOWED || IsWindowMinimized() || IsWindowMaximized())
        return 0;
    int current_width, current_height;
    if (!mv_window_size(&current_width, &current_height))
        return 0;
    if (width == current_width && height == current_height)
        return 1;

    if (width > UINT16_MAX || height > UINT16_MAX) {
        /* X11 and Win32 pass dimensions in 16-bit fields. Wayland adds
         * decoration sizes and scales buffers with signed arithmetic. */
        int platform = glfwGetPlatform();
        if (platform == GLFW_PLATFORM_X11 || platform == GLFW_PLATFORM_WIN32 ||
            platform == GLFW_PLATFORM_WAYLAND)
            return 0;
    }
    /* Raylib's setter records the requested size before GLFW applies it.
     * Keep its framebuffer callback in charge of updating the renderer. */
    (void)glfwGetError(NULL);
    glfwSetWindowSize(owned_window, width, height);
    return glfwGetError(NULL) == GLFW_NO_ERROR;
#else
    (void)width;
    (void)height;
    return 0;
#endif
}

int
mv_window_size(int *width, int *height)
{
    if (!width || !height)
        return 0;
    *width = 0;
    *height = 0;
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady())
        return 0;
    glfwGetWindowSize(owned_window, width, height);
#else
    if (!IsWindowReady())
        return 0;
    *width = GetScreenWidth();
    *height = GetScreenHeight();
#endif
    return *width > 0 && *height > 0;
}

int
mv_window_position(int *x, int *y)
{
    if (!x || !y) return 0;
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || glfwGetCurrentContext() != owned_window ||
        glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ||
        glfwGetWindowMonitor(owned_window)) return 0;
    glfwGetWindowPos(owned_window, x, y);
    return 1;
#else
    return 0;
#endif
}

int
mv_window_set_position(int x, int y)
{
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || drawing_active ||
        glfwGetCurrentContext() != owned_window || glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ||
        glfwGetWindowMonitor(owned_window))
        return 0;
    (void)glfwGetError(NULL);
    glfwSetWindowPos(owned_window, x, y);
    return glfwGetError(NULL) == GLFW_NO_ERROR;
#else
    (void)x; (void)y; return 0;
#endif
}

#ifdef MV_DESKTOP_GLFW
static GLFWmonitor *monitor_select(GLFWmonitor **monitors, int count, MvWindowRect window,
                                   GLFWmonitor *attached, int require_workarea,
                                   MvWindowRect *selected_bounds,
                                   MvWindowRect *selected_workarea);
#endif

int
mv_window_center(void)
{
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || drawing_active ||
        glfwGetCurrentContext() != owned_window || glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ||
        glfwGetWindowMonitor(owned_window)) return 0;
    int count = 0, x = 0, y = 0, width = 0, height = 0;
    GLFWmonitor **monitors = glfwGetMonitors(&count);
    glfwGetWindowPos(owned_window, &x, &y);
    glfwGetWindowSize(owned_window, &width, &height);
    MvWindowRect workarea;
    if (!monitor_select(monitors, count, (MvWindowRect){x, y, width, height},
                        NULL, 1, NULL, &workarea)) return 0;
    return mv_window_set_position(workarea.x + (workarea.width - width) / 2,
                                  workarea.y + (workarea.height - height) / 2);
#else
    return 0;
#endif
}

int
mv_window_state(MvWindowState *state)
{
    if (!state) return 0;
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || glfwGetCurrentContext() != owned_window) return 0;
    *state = glfwGetWindowAttrib(owned_window, GLFW_ICONIFIED) ? MV_WINDOW_STATE_MINIMIZED :
             glfwGetWindowAttrib(owned_window, GLFW_MAXIMIZED) ? MV_WINDOW_STATE_MAXIMIZED :
             MV_WINDOW_STATE_NORMAL;
    return 1;
#else
    return 0;
#endif
}
int mv_window_focused(void) {
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || glfwGetCurrentContext() != owned_window)
        return -1;
    return glfwGetWindowAttrib(owned_window, GLFW_FOCUSED) ? 1 : 0;
#else
    return -1;
#endif
}
int mv_window_minimize(void) {
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || drawing_active || glfwGetCurrentContext() != owned_window) return 0;
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND || glfwGetWindowMonitor(owned_window)) return 0;
    (void)glfwGetError(NULL);
    glfwIconifyWindow(owned_window); return glfwGetError(NULL) == GLFW_NO_ERROR;
#else
    return 0;
#endif
}
int mv_window_maximize(void) {
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || drawing_active || glfwGetCurrentContext() != owned_window) return 0;
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND || glfwGetWindowMonitor(owned_window)) return 0;
    (void)glfwGetError(NULL);
    glfwMaximizeWindow(owned_window); return glfwGetError(NULL) == GLFW_NO_ERROR;
#else
    return 0;
#endif
}
int mv_window_restore(void) {
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || !IsWindowReady() || drawing_active || glfwGetCurrentContext() != owned_window) return 0;
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND || glfwGetWindowMonitor(owned_window)) return 0;
    (void)glfwGetError(NULL);
    glfwRestoreWindow(owned_window); return glfwGetError(NULL) == GLFW_NO_ERROR;
#else
    return 0;
#endif
}

int
mv_game_size(int *width, int *height)
{
    if (!width || !height) return 0;
    if (!IsWindowReady()) {
        *width = 0;
        *height = 0;
        return 0;
    }
    if (game_resolution_active) {
        *width = configured_game.width;
        *height = configured_game.height;
        return 1;
    }
    return mv_window_size(width, height);
}

int
mv_window_to_game(double x, double y, double *game_x, double *game_y)
{
    int window_width = 0, window_height = 0;
    if (!game_x || !game_y || !isfinite(x) || !isfinite(y) ||
        !mv_window_size(&window_width, &window_height)) return 0;
    int game_width = window_width, game_height = window_height;
    if (game_resolution_active) {
        game_width = configured_game.width;
        game_height = configured_game.height;
    }
    int drawable_width = 0, drawable_height = 0;
#ifdef MV_DESKTOP_GLFW
    if (!owned_window || glfwGetCurrentContext() != owned_window) return 0;
    glfwGetFramebufferSize(owned_window, &drawable_width, &drawable_height);
#else
    drawable_width = GetScreenWidth();
    drawable_height = GetScreenHeight();
#endif
    if (drawable_width <= 0 || drawable_height <= 0) return 0;
    MvPresentationRect rect;
    if (!mv_presentation_rect(game_resolution_active ? &configured_game : NULL,
                              drawable_width, drawable_height, &rect)) return 0;
    return mv_window_to_game_coordinates(x, y, window_width, window_height,
                                         drawable_width, drawable_height, &rect,
                                         game_width, game_height, game_x, game_y);
}

void mv_window_close(void)
{
    sdk_window_session = 0;
#ifdef __ANDROID__
    (void)mv_android_keyboard_request(0);
    mv_android_window_detach();
#endif
    if (IsWindowReady()) {
        if (game_target_active && drawing_active) {
            if (scroll_active) (void)mv_window_scroll_end();
            if (clip_active) (void)mv_window_clip_end();
            if (!game_target_presented) EndTextureMode();
        }
        if (game_target_active) UnloadRenderTexture(game_target);
        game_target = (RenderTexture2D){0};
        game_target_active = 0;
        game_resolution_active = 0;
        if (multiply_shader.locs && multiply_shader.id != rlGetShaderIdDefault())
            UnloadShader(multiply_shader);
#ifdef MV_DESKTOP_GLFW
        if (owned_window && watch_session_callbacks_installed) {
            if (watch_suspend_window)
                glfwSetWindowSizeCallback(owned_window, previous_window_size_callback);
            glfwSetJoystickCallback(previous_joystick_callback);
        }
        watch_session_callbacks_installed = 0;
        owned_window = NULL;
        previous_window_size_callback = NULL;
        window_restore_pending = 0;
        previous_monitor_bounds_valid = 0;
        previous_joystick_callback = NULL;
#endif
        if (watch_suspend_window) {
            watch_suspend_window = 0;
            watch_resume_window = 1;
            while (GetKeyPressed()) {}
            while (GetCharPressed()) {}
        } else {
            watch_resume_window = 0;
            CloseWindow();
        }
    }
    mv_input_reset();
    drawing_active = 0;
    clip_active = 0;
    scroll_active = 0;
    process_draw_style = (ProcessDrawStyle){{255, 255, 255, 255}, 1, MV_BLEND_ALPHA};
    process_draw_style_active = 0;
    multiply_shader = (Shader){0};
    multiply_shader_attempted = 0;
    text_input_clear();
}
int mv_window_should_close(void)
{
#ifdef __ANDROID__
    if (mv_android_window_close_requested()) return 1;
#endif
    return WindowShouldClose();
}
int mv_window_escape_down(void) { return mv_key_down(MV_KEY_ESCAPE); }
int mv_window_space_down(void) { return mv_key_down(MV_KEY_SPACE); }

static int
key_code(MvKey key)
{
    int code;
    if (key >= MV_KEY_A && key <= MV_KEY_Z)
        code = KEY_A + (key - MV_KEY_A);
    else if (key >= MV_KEY_0 && key <= MV_KEY_9)
        code = KEY_ZERO + (key - MV_KEY_0);
    else {
        switch (key) {
        case MV_KEY_ESCAPE: code = KEY_ESCAPE; break;
        case MV_KEY_SPACE: code = KEY_SPACE; break;
        case MV_KEY_LEFT: code = KEY_LEFT; break;
        case MV_KEY_RIGHT: code = KEY_RIGHT; break;
        case MV_KEY_UP: code = KEY_UP; break;
        case MV_KEY_DOWN: code = KEY_DOWN; break;
        case MV_KEY_ENTER: code = KEY_ENTER; break;
        case MV_KEY_TAB: code = KEY_TAB; break;
        case MV_KEY_BACKSPACE: code = KEY_BACKSPACE; break;
        default: return KEY_NULL;
        }
    }
    return code;
}

int
mv_key_down(MvKey key)
{
    int code = key_code(key);
#ifdef __ANDROID__
    return IsWindowReady() && code != KEY_NULL && mv_android_key_down(key);
#else
    return IsWindowReady() && code != KEY_NULL && IsKeyDown(code);
#endif
}

static void
capture_keyboard(void)
{
    for (int key = MV_KEY_0; key <= MV_KEY_BACKSPACE; ++key) {
        int code = key_code((MvKey)key);
        if (code != KEY_NULL) {
#ifdef __ANDROID__
            /* Own observed held history so supported keys share the same
             * tick transition contract. This also handles the truncated
             * previous-state history in the former raylib 5.5 backend. */
            mv_keyboard_sample_held((MvKey)key, mv_android_key_down((MvKey)key));
#else
            mv_keyboard_sample((MvKey)key, IsKeyPressed(code), IsKeyReleased(code));
#endif
        }
    }
}

int
mv_mouse_position(int *x, int *y)
{
    if (!x || !y)
        return 0;
    if (!IsWindowReady()) {
        *x = 0;
        *y = 0;
        return 0;
    }
    *x = GetMouseX();
    *y = GetMouseY();
    return 1;
}

int
mv_mouse_game_position(double *game_x, double *game_y)
{
#ifdef MV_DESKTOP_GLFW
    if (!game_x || !game_y || !owned_window || !IsWindowReady() ||
        glfwGetCurrentContext() != owned_window) return 0;
    double x = 0, y = 0;
    glfwGetCursorPos(owned_window, &x, &y);
    return mv_window_to_game(x, y, game_x, game_y);
#else
    (void)game_x;
    (void)game_y;
    return 0;
#endif
}

#ifndef __ANDROID__
static int
mouse_code(MvMouseButton button)
{
    switch (button) {
    case MV_MOUSE_LEFT: return MOUSE_BUTTON_LEFT;
    case MV_MOUSE_MIDDLE: return MOUSE_BUTTON_MIDDLE;
    case MV_MOUSE_RIGHT: return MOUSE_BUTTON_RIGHT;
    default: return -1;
    }
}

static void
capture_mouse(void)
{
    for (int button = MV_MOUSE_LEFT; button <= MV_MOUSE_RIGHT; ++button) {
        int code = mouse_code((MvMouseButton)button);
        mv_mouse_sample((MvMouseButton)button, IsMouseButtonPressed(code), IsMouseButtonReleased(code));
    }
}
#endif

static void
capture_pads(void)
{
    for (int slot = 0; slot < MV_INPUT_PAD_SLOTS; ++slot) {
        int connected = mv_pad_connected(slot);
        unsigned held = 0;
        if (connected) {
            for (int button = MV_PAD_A; button <= MV_PAD_START; ++button) {
                if (mv_pad_button_down(slot, (MvPadButton)button))
                    held |= 1u << button;
            }
        }
        mv_pad_sample(slot, connected, held);
    }
}

int
mv_mouse_down(MvMouseButton button)
{
    if (!IsWindowReady())
        return 0;
#ifdef __ANDROID__
    return mv_android_mouse_down(button);
#else
    int code = mouse_code(button);
    return code >= 0 && IsMouseButtonDown(code);
#endif
}

int
mv_text_input_set_keyboard(int visible)
{
#ifdef __ANDROID__
    return (visible == 0 || visible == 1) && IsWindowReady() &&
           mv_android_keyboard_request(visible);
#else
    (void)visible;
    return 0;
#endif
}

int
mv_text_input_next(uint32_t *codepoint)
{
    if (!codepoint || !IsWindowReady()) return 0;
#ifdef __ANDROID__
    pthread_mutex_lock(&text_mutex);
#endif
    int available = text_count != 0;
    if (available) {
        *codepoint = text_queue[text_head];
        text_head = (text_head + 1) % TEXT_QUEUE_CAPACITY;
        --text_count;
    }
#ifdef __ANDROID__
    pthread_mutex_unlock(&text_mutex);
#endif
    return available;
}

static void
text_input_append(uint32_t codepoint)
{
    if (codepoint == 0 || codepoint > 0x10ffff ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff) || text_count == TEXT_QUEUE_CAPACITY)
        return;
    size_t end = (text_head + text_count) % TEXT_QUEUE_CAPACITY;
    text_queue[end] = codepoint;
    ++text_count;
}

void
mv_text_input_sample(uint32_t codepoint)
{
    if (!IsWindowReady()) return;
#ifdef __ANDROID__
    pthread_mutex_lock(&text_mutex);
#endif
    text_input_append(codepoint);
#ifdef __ANDROID__
    pthread_mutex_unlock(&text_mutex);
#endif
}

#ifdef __ANDROID__
void
mv_text_input_commit_utf16(const uint16_t *text, size_t length)
{
    pthread_mutex_lock(&text_mutex);
    for (size_t i = 0; i < length && text_count < TEXT_QUEUE_CAPACITY; ++i) {
        uint32_t codepoint = text[i];
        if (codepoint >= 0xd800 && codepoint <= 0xdbff && i + 1 < length &&
            text[i + 1] >= 0xdc00 && text[i + 1] <= 0xdfff) {
            codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (text[++i] - 0xdc00);
        }
        if (codepoint >= 32 && (codepoint < 127 || codepoint > 159))
            text_input_append(codepoint);
    }
    pthread_mutex_unlock(&text_mutex);
}
#endif

static void
capture_text_input(void)
{
    int value;
    while ((value = GetCharPressed()) != 0)
        mv_text_input_sample((uint32_t)value);
}
void mv_window_begin(MvColor c)
{
    image_render_frame_advance();
    BeginDrawing();
    drawing_active = 1;
    stroke_depth = 0; /* ClearBackground also clears the depth buffer. */
    game_target_presented = 0;
    if (game_target_active) {
        game_framebuffer_width = rlGetFramebufferWidth();
        game_framebuffer_height = rlGetFramebufferHeight();
        ClearBackground(BLACK);
        BeginTextureMode(game_target);
    }
    ClearBackground((Color){c.r, c.g, c.b, c.a});
}
int
mv_window_clip_begin(int x, int y, int width, int height)
{
    if (!IsWindowReady() || !drawing_active || clip_active || scroll_active || x < 0 || y < 0 ||
        width <= 0 || height <= 0 || x >= (game_resolution_active ? configured_game.width : GetScreenWidth()) ||
        y >= (game_resolution_active ? configured_game.height : GetScreenHeight()) ||
        width > (game_resolution_active ? configured_game.width : GetScreenWidth()) - x ||
        height > (game_resolution_active ? configured_game.height : GetScreenHeight()) - y)
        return 0;
    BeginScissorMode(x, y, width, height);
    clip_active = 1;
    current_clip = (MvCameraViewport){x, y, width, height};
    return 1;
}

int
mv_window_clip_end(void)
{
    if (!IsWindowReady() || !drawing_active || !clip_active || scroll_active)
        return 0;
    EndScissorMode();
    clip_active = 0;
    return 1;
}

int
mv_window_scroll_begin(float x, float y)
{
    if (!IsWindowReady() || !drawing_active || scroll_active || !isfinite(x) || !isfinite(y) ||
        fabsf(x) > FLT_MAX / 16 || fabsf(y) > FLT_MAX / 16)
        return 0;
    Camera2D camera = {.offset = {0, 0}, .target = {x, y}, .rotation = 0, .zoom = 1};
    BeginMode2D(camera);
    scroll_active = 1;
    current_scroll_x = x;
    current_scroll_y = y;
    return 1;
}

int
mv_window_scroll_end(void)
{
    if (!IsWindowReady() || !drawing_active || !scroll_active)
        return 0;
    EndMode2D();
    scroll_active = 0;
    return 1;
}

int
mv_window_text_width(const char *text, int size)
{
    if (!text || size < 1 || !IsWindowReady())
        return 0;
    /* Match DrawText's default font size and spacing, but check the result
     * before converting it to an integer. */
    int font_size = size < 10 ? 10 : size;
    float width = MeasureTextEx(GetFontDefault(), text, (float)font_size,
                                (float)(font_size / 10)).x;
    if (!isfinite(width) || width < 0 || (double)width > INT_MAX)
        return 0;
    return (int)width;
}

int
mv_window_text_height(const char *text, int size)
{
    if (!text || size < 1 || !IsWindowReady())
        return 0;
    int font_size = size < 10 ? 10 : size;
    float height = MeasureTextEx(GetFontDefault(), text, (float)font_size,
                                 (float)(font_size / 10)).y;
    if (!isfinite(height) || height < 0 || (double)height > INT_MAX)
        return 0;
    return (int)height;
}

MvFont *
mv_font_load(const char *path, int base_size)
{
    uint32_t codepoints[191];
    size_t count = 0;
    for (uint32_t codepoint = 32; codepoint <= 126; ++codepoint)
        codepoints[count++] = codepoint;
    for (uint32_t codepoint = 160; codepoint <= 255; ++codepoint)
        codepoints[count++] = codepoint;
    return mv_font_load_codepoints(path, base_size, codepoints, count);
}

MvFont *
mv_font_load_codepoints(const char *path, int base_size, const uint32_t *codepoints, size_t count)
{
    if (!path || !IsWindowReady() || base_size < 1 || base_size > 256 ||
        !codepoints || count == 0 || count > 1024 ||
        (!IsFileExtension(path, ".ttf") && !IsFileExtension(path, ".otf")))
        return NULL;
    int *glyphs = malloc(count * sizeof(*glyphs));
    if (!glyphs)
        return NULL;
    for (size_t i = 0; i < count; ++i) {
        uint32_t value = codepoints[i];
        if (value == 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
            free(glyphs);
            return NULL;
        }
        for (size_t j = 0; j < i; ++j) {
            if (codepoints[j] == value) {
                free(glyphs);
                return NULL;
            }
        }
        glyphs[i] = (int)value;
    }
    Font loaded = LoadFontEx(path, base_size, glyphs, (int)count);
    free(glyphs);
    if (!IsFontValid(loaded) || loaded.texture.id == 0 ||
        loaded.texture.id == GetFontDefault().texture.id) {
        if (loaded.texture.id != GetFontDefault().texture.id)
            UnloadFont(loaded);
        return NULL;
    }
    MvFont *font = malloc(sizeof(*font));
    if (!font) {
        UnloadFont(loaded);
        return NULL;
    }
    font->font = loaded;
    font->references = 1;
    diagnostic_increment(&live_fonts);
    return font;
}

int
mv_font_retain(MvFont *font)
{
    if (!font || font->references == SIZE_MAX)
        return 0;
    ++font->references;
    return 1;
}

void
mv_font_destroy(MvFont *font)
{
    if (!font)
        return;
    if (--font->references)
        return;
    if (drawing_active)
        rlDrawRenderBatchActive();
    UnloadFont(font->font);
    free(font);
    if (live_fonts) --live_fonts;
}

int
mv_font_text_width(const MvFont *font, const char *text, int size)
{
    if (!font || !text || !IsWindowReady() || size < 1 || size > 1024)
        return 0;
    float width = MeasureTextEx(font->font, text, (float)size, size / 10.0f).x;
    if (!isfinite(width) || width < 0 || (double)width > INT_MAX)
        return 0;
    return (int)ceilf(width);
}

int
mv_font_text_height(const MvFont *font, const char *text, int size)
{
    if (!font || !text || !IsWindowReady() || size < 1 || size > 1024)
        return 0;
    float height = MeasureTextEx(font->font, text, (float)size, size / 10.0f).y;
    if (!isfinite(height) || height < 0 || (double)height > INT_MAX)
        return 0;
    return (int)ceilf(height);
}

static MvColor process_tint_color(MvColor color);

int
mv_font_draw(const MvFont *font, const char *text, int x, int y, int size, MvColor color)
{
    if (!font || !text || !IsWindowReady() || size < 1 || size > 1024)
        return 0;
    color = process_tint_color(color);
    Vector2 position = {(float)x, (float)y};
    if (process_view_rebase_active) {
        double local_x, local_y;
        if (!process_view_local(x, y, &local_x, &local_y) ||
            !view_coordinate_valid(local_x, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_y, active_process_view.zoom, active_process_view.y))
            return 0;
        position = (Vector2){(float)local_x, (float)local_y};
    }
    DrawTextEx(font->font, text, position, (float)size, size / 10.0f,
               (Color){color.r, color.g, color.b, color.a});
    return 1;
}

int
mv_window_draw_graphic(MvCollisionShape shape, MvCollisionTransform transform, MvColor color)
{
    if (!drawing_active || !isfinite(transform.x) || !isfinite(transform.y) ||
        !isfinite(transform.angle) || !isfinite(transform.scale) || transform.scale <= 0 ||
        fabs(transform.x) > FLT_MAX / 16 || fabs(transform.y) > FLT_MAX / 16 ||
        fabs(transform.angle) > FLT_MAX / 16 || transform.scale > FLT_MAX / 16)
        return 0;
    MvCollisionShape checked;
    if (shape.kind == MV_COLLISION_CIRCLE) {
        if (shape.offset_x != 0 || shape.offset_y != 0 ||
            !mv_graphic_circle(shape.radius, &checked) ||
            !mv_graphic_circle(shape.radius * transform.scale, &checked))
            return 0;
        return mv_window_draw_filled_circle((float)transform.x, (float)transform.y,
                                             (float)checked.radius, color);
    }
    if (shape.kind != MV_COLLISION_RECT)
        return 0;
    int top_left = shape.offset_x != 0 || shape.offset_y != 0;
    if (!mv_graphic_rect(shape.width, shape.height, top_left, &checked) ||
        checked.offset_x != shape.offset_x || checked.offset_y != shape.offset_y ||
        !mv_graphic_rect(shape.width * transform.scale, shape.height * transform.scale,
                         top_left, &checked))
        return 0;
    return mv_window_draw_transformed_rect((float)transform.x, (float)transform.y,
        (float)checked.width, (float)checked.height,
        top_left ? 0 : (float)(checked.width / 2),
        top_left ? 0 : (float)(checked.height / 2), (float)transform.angle, color);
}

static int
draw_selected_graph(MvGraphic graphic, const MvImageGraphic *image,
                    MvCollisionTransform transform, MvPalette *palette)
{
    if (!image) {
        return mv_window_draw_graphic(graphic.shape, transform,
                                      process_tint_color(graphic.color));
    }
    MvImageTransform visual = {(float)transform.x, (float)transform.y,
        (float)image->pivot_x, (float)image->pivot_y,
        (float)transform.scale, (float)transform.angle};
    return image_draw_region_palette(image->image, palette, image->region, visual, 1);
}

static uint8_t
process_tint_channel(uint8_t channel, uint8_t tint)
{
    return (uint8_t)((channel * tint + 127) / 255);
}

static MvColor
process_tint_color(MvColor color)
{
    if (!process_draw_style_active)
        return color;
    color.r = process_tint_channel(color.r, process_draw_style.tint.r);
    color.g = process_tint_channel(color.g, process_draw_style.tint.g);
    color.b = process_tint_channel(color.b, process_draw_style.tint.b);
    double alpha = (double)color.a * process_draw_style.tint.a * process_draw_style.alpha / 255.0;
    color.a = (uint8_t)(alpha + 0.5);
    return color;
}

static int
process_multiply_shader_valid(void)
{
    return IsShaderValid(multiply_shader) && multiply_shader.id != rlGetShaderIdDefault() &&
           multiply_shader.locs != rlGetShaderLocsDefault();
}

static int
process_custom_blend_profile_supported(void)
{
    /* raylib 6.2 compiles rlSetBlendMode/factor changes only for the GL 3.3
     * and GLES2 backends. Its GL 4.3 default shaders still use GLSL 330, but
     * that backend cannot apply these custom factors through the rlgl API. */
    switch (rlGetVersion()) {
    case RL_OPENGL_33:
    case RL_OPENGL_ES_20:
    case RL_OPENGL_ES_30:
        return 1;
    default:
        return 0;
    }
}

static int
process_multiply_shader_ensure(void)
{
    if (multiply_shader_attempted)
        return process_multiply_shader_valid();
    multiply_shader_attempted = 1;
    const char *fragment = NULL;
    switch (rlGetVersion()) {
    case RL_OPENGL_33:
    case RL_OPENGL_43: /* raylib's OpenGL 4.3 default shaders also use GLSL 330. */
        fragment = "#version 330\nin vec2 fragTexCoord; in vec4 fragColor;"
            "uniform sampler2D texture0; out vec4 finalColor;"
            "void main(){ vec4 c=texture(texture0,fragTexCoord)*fragColor;"
            "finalColor=vec4(c.rgb*c.a,c.a); }";
        break;
    case RL_OPENGL_ES_20:
        fragment = "#version 100\nprecision mediump float; varying vec2 fragTexCoord;"
            "varying vec4 fragColor; uniform sampler2D texture0;"
            "void main(){ vec4 c=texture2D(texture0,fragTexCoord)*fragColor;"
            "gl_FragColor=vec4(c.rgb*c.a,c.a); }";
        break;
    case RL_OPENGL_ES_30:
        fragment = "#version 300 es\nprecision mediump float; in vec2 fragTexCoord;"
            "in vec4 fragColor; uniform sampler2D texture0; out vec4 finalColor;"
            "void main(){ vec4 c=texture(texture0,fragTexCoord)*fragColor;"
            "finalColor=vec4(c.rgb*c.a,c.a); }";
        break;
    default:
        TraceLog(LOG_ERROR, "Process multiply blend is unsupported by raylib GL profile %d",
                 rlGetVersion());
        return 0;
    }
#ifdef MV_VISUAL_TEST_HOOKS
    ++test_multiply_shader_attempt_count;
    /* The default vertex shader uses a mat4 uniform with this name. */
    if (test_multiply_shader_failure && rlGetVersion() == RL_OPENGL_33)
        fragment = "#version 330\nuniform vec4 mvp; out vec4 finalColor;"
                   "void main(){ finalColor=mvp; }";
#endif
    multiply_shader = LoadShaderFromMemory(NULL, fragment);
#ifdef MV_VISUAL_TEST_HOOKS
    test_multiply_shader_fell_back = multiply_shader.id == rlGetShaderIdDefault() &&
                                   multiply_shader.locs == rlGetShaderLocsDefault();
#endif
    if (process_multiply_shader_valid())
        return 1;
    /* raylib can return its default shader after custom shader link failure.
     * Do not unload that shared object. Failed id-0 loads own their loc array. */
    if (multiply_shader.locs && multiply_shader.id != rlGetShaderIdDefault()) {
        UnloadShader(multiply_shader);
#ifdef MV_VISUAL_TEST_HOOKS
        ++test_multiply_shader_unload_count;
#endif
    }
    multiply_shader = (Shader){0};
    TraceLog(LOG_ERROR, "Process multiply blend shader is unavailable; process draw skipped");
    return 0;
}

#ifdef MV_VISUAL_TEST_HOOKS
void
malvado_test_multiply_shader_failure(int enabled)
{
    test_multiply_shader_failure = enabled != 0;
    test_multiply_shader_attempt_count = 0;
    test_multiply_shader_unload_count = 0;
    test_multiply_shader_fell_back = 0;
}

unsigned malvado_test_multiply_shader_attempts(void)
{
    return test_multiply_shader_attempt_count;
}

unsigned malvado_test_multiply_shader_unloads(void)
{
    return test_multiply_shader_unload_count;
}

int malvado_test_multiply_shader_fallback(void)
{
    return test_multiply_shader_fell_back;
}
#endif

/* Callers must enter process passes with raylib's default shader and alpha
 * blend mode active. Process scopes return to those defaults; raylib exposes
 * no public getters to preserve arbitrary incoming shader/factor state. */
static int
process_blend_begin(MvBlend blend)
{
    if (blend == MV_BLEND_ALPHA)
        return 1;
    if (!process_custom_blend_profile_supported()) {
        TraceLog(LOG_ERROR, "Process blend mode %d is unsupported by raylib GL profile %d",
                 blend, rlGetVersion());
        return 0;
    }
    if (blend == MV_BLEND_MULTIPLY && !process_multiply_shader_ensure())
        return 0;
    mv_window_flush();
    int src_rgb = RL_SRC_ALPHA;
    int dst_rgb = blend == MV_BLEND_ADD ? RL_ONE : RL_ONE_MINUS_SRC_ALPHA;
    if (blend == MV_BLEND_MULTIPLY)
        src_rgb = RL_DST_COLOR;
    rlSetBlendFactorsSeparate(src_rgb, dst_rgb, RL_SRC_ALPHA,
        RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
    if (blend == MV_BLEND_MULTIPLY)
        BeginShaderMode(multiply_shader);
    return 1;
}

static void
process_blend_end(MvBlend blend)
{
    if (blend == MV_BLEND_ALPHA)
        return;
    if (blend == MV_BLEND_MULTIPLY && !process_multiply_shader_valid())
        return;
    if (blend == MV_BLEND_MULTIPLY)
        EndShaderMode();
    mv_window_flush();
    rlSetBlendMode(RL_BLEND_ALPHA);
}

static void
draw_stored_line(const MvStoredDraw *command)
{
    Vector2 start = {(float)command->x + 0.5f, (float)command->y + 0.5f};
    Vector2 end = {(float)command->x2 + 0.5f, (float)command->y2 + 0.5f};
    float thickness = command->thickness;
    if (process_view_rebase_active) {
        double sx, sy, ex, ey;
        if (!process_view_local(command->x, command->y, &sx, &sy) ||
            !process_view_local(command->x2, command->y2, &ex, &ey))
            return;
        sx += 0.5; sy += 0.5; ex += 0.5; ey += 0.5;
        if (!view_coordinate_valid(sx, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(sy, active_process_view.zoom, active_process_view.y) ||
            !view_coordinate_valid(ex, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(ey, active_process_view.zoom, active_process_view.y) ||
            !isfinite(thickness * active_process_view.zoom) ||
            fabs(thickness * active_process_view.zoom) > FLT_MAX / 16)
            return;
        start = (Vector2){(float)sx, (float)sy};
        end = (Vector2){(float)ex, (float)ey};
    }
    Color color = {command->color.r, command->color.g, command->color.b, command->color.a};
    if (start.x == end.x && start.y == end.y) {
        DrawRectangleRec((Rectangle){start.x - thickness / 2, start.y - thickness / 2,
            thickness, thickness}, color);
        return;
    }
    DrawLineEx(start, end, thickness, color);
}

/* Triangle i has depth z. A later triangle is farther than an earlier one. */
static void
draw_triangles(const MvDrawMesh *mesh, Color color, int use_depth)
{
    rlBegin(RL_TRIANGLES);
    rlColor4ub(color.r, color.g, color.b, color.a);
    for (size_t i = 0; i < mesh->count; ++i) {
        const double *t = mesh->points + 6 * i;
        if (process_view_rebase_active) {
            int valid = 1;
            for (int k = 0; k < 3; ++k) {
                double x = t[2 * k] - active_process_view.origin_x;
                double y = t[2 * k + 1] - active_process_view.origin_y;
                if (!view_coordinate_valid(x, active_process_view.zoom, active_process_view.x) ||
                    !view_coordinate_valid(y, active_process_view.zoom, active_process_view.y)) {
                    valid = 0;
                    break;
                }
            }
            if (!valid) continue;
        }
        float z = use_depth ? -1 + (float)(stroke_depth + mesh->count - i) / STROKE_DEPTH_STEPS : 0;
        for (int k = 0; k < 3; ++k) {
            double x = process_view_rebase_active ?
                t[2 * k] - active_process_view.origin_x : t[2 * k];
            double y = process_view_rebase_active ?
                t[2 * k + 1] - active_process_view.origin_y : t[2 * k + 1];
            rlVertex3f((float)x, (float)y, z);
        }
    }
    rlEnd();
}

/* Paint each pixel of a stroke once. The depth test rejects a second triangle on
 * the same pixel. The next stroke is nearer, so it still blends with this one.
 * Do not return between the enable and disable calls. */
static void
draw_stroke_once(const MvDrawMesh *mesh, Color color)
{
    mv_window_flush();
    if (stroke_depth + mesh->count > STROKE_DEPTH_STEPS) {
        if (clip_active) rlDisableScissorTest(); /* A clear obeys the clip. */
        rlColorMask(false, false, false, false);
        rlClearScreenBuffers(); /* Depth only. */
        rlColorMask(true, true, true, true);
        if (clip_active) rlEnableScissorTest();
        stroke_depth = 0;
    }
    rlEnableDepthTest();
    draw_triangles(mesh, color, 1);
    mv_window_flush();
    rlDisableDepthTest();
    stroke_depth += mesh->count;
}

static void
draw_stored_mesh(const MvDrawMesh *mesh, MvColor color)
{
    Color c = {color.r, color.g, color.b, color.a};
    int blended = color.a < 255 ||
                  (process_draw_style_active && process_draw_style.blend != MV_BLEND_ALPHA);
    if (mesh->stroke && blended)
        draw_stroke_once(mesh, c);
    else
        draw_triangles(mesh, c, 0);
}

static void
draw_stored_command(const MvStoredDraw *command, void *user)
{
    (void)user;
    MvColor color = process_tint_color(command->color);
    switch (command->kind) {
    case MV_STORED_BOX:
        (void)mv_window_draw_box(command->x, command->y, command->width,
            command->height, command->filled, color);
        break;
    case MV_STORED_CIRCLE:
        (void)mv_window_draw_circle(command->x, command->y, command->radius,
            command->filled, color);
        break;
    case MV_STORED_LINE:
    {
        MvStoredDraw tinted = *command;
        tinted.color = color;
        draw_stored_line(&tinted);
        break;
    }
    case MV_STORED_TEXT:
        malvado_draw_stored_text(command);
        break;
    case MV_STORED_CUSTOM:
        (void)command->draw(command->data);
        break;
    case MV_STORED_MESH:
        draw_stored_mesh(command->data, color);
        break;
    }
}

static int
visit_process_commands(MvContext *ctx, MvProcessRef process)
{
    MvResult result = malvado_process_draw_visit(ctx, process, draw_stored_command, NULL);
    /* Complete queued texture uses before command-owned resources can be
     * released and before the enclosing process blend scope changes. */
    mv_window_flush();
    return result == MV_OK;
}

int
mv_window_draw_process_commands(MvContext *ctx, MvProcessRef process)
{
    if (!drawing_active) return 0;
    ProcessDrawStyle saved_style = process_draw_style;
    int saved_active = process_draw_style_active;
    if (mv_process_tint(ctx, process, &process_draw_style.tint) != MV_OK ||
        mv_process_alpha(ctx, process, &process_draw_style.alpha) != MV_OK ||
        mv_process_blend(ctx, process, &process_draw_style.blend) != MV_OK) {
        process_draw_style = saved_style;
        process_draw_style_active = saved_active;
        return 0;
    }
    process_draw_style_active = 1;
    if (!process_blend_begin(process_draw_style.blend)) {
        process_draw_style = saved_style;
        process_draw_style_active = saved_active;
        return 0;
    }
    int result = visit_process_commands(ctx, process);
    process_blend_end(process_draw_style.blend);
    process_draw_style = saved_style;
    process_draw_style_active = saved_active;
    return result;
}

static int
draw_projected_commands(MvContext *ctx, MvProcessRef process, double x, double y)
{
    if (x == 0 && y == 0)
        return visit_process_commands(ctx, process);
    if (!mv_window_scroll_begin((float)-x, (float)-y))
        return 0;
    int drawn = visit_process_commands(ctx, process);
    int restored = mv_window_scroll_end();
    return drawn && restored;
}

typedef struct {
    const MvCameraViewport *host_clip;
    int width, height;
    float scroll_x, scroll_y;
} ProcessRenderFrame;

static double
process_rebase(double camera, double scroll, double *origin)
{
    double residual;
    double center = malvado_camera_center(camera, scroll, &residual);
    *origin = floor(center);
    return (center - *origin) + residual;
}

static int
process_render_view(MvContext *ctx, MvProcessRef ref, ProcessRenderFrame frame,
                    ProcessRenderView *view)
{
    MvCamera camera;
    MvCameraViewport region;
    float scroll_x, scroll_y;
    int has_region;
    if (mv_process_camera_resolve(ctx, ref, &camera) != MV_OK ||
        mv_process_region_get(ctx, ref, &region, &has_region) != MV_OK ||
        mv_process_scroll_get(ctx, ref, &scroll_x, &scroll_y) != MV_OK ||
        mv_process_view_clip(ctx, ref, frame.host_clip, frame.width, frame.height, &view->clip) != MV_OK ||
        !view->clip.width ||
        !mv_camera_zoom(&camera, &view->zoom))
        return 0;
    view->origin_x = view->origin_y = 0;
    /* Keep baseline unit-zoom pixels at ordinary coordinates. Rebase before
     * float spacing exceeds one eighth of a pixel near the visible origin. */
    view->rebased = view->zoom != 1 || fabs(camera.x + scroll_x) >= 0x1p20 ||
                    fabs(camera.y + scroll_y) >= 0x1p20;
    if (!view->rebased) {
        double projected_x, projected_y;
        if (mv_process_view_offset(ctx, ref, &projected_x, &projected_y) != MV_OK)
            return 0;
        view->x = projected_x - frame.scroll_x;
        view->y = projected_y - frame.scroll_y;
    } else {
        /* Rebase near the visible world origin before narrowing to floats. */
        double residual_x = process_rebase(camera.x, scroll_x, &view->origin_x);
        double residual_y = process_rebase(camera.y, scroll_y, &view->origin_y);
        view->x = camera.viewport.x - residual_x * view->zoom - frame.scroll_x;
        view->y = camera.viewport.y - residual_y * view->zoom - frame.scroll_y;
        if (!isfinite(view->x) || !isfinite(view->y) ||
            fabs(view->x) > FLT_MAX / 16 || fabs(view->y) > FLT_MAX / 16)
            return 0;
    }
    view->scissor = frame.host_clip || camera.viewport.width || has_region;
    return 1;
}

static int
begin_process_view(ProcessRenderView view)
{
    if (view.scissor && !mv_window_clip_begin(view.clip.x, view.clip.y,
                                               view.clip.width, view.clip.height))
        return 0;
    if (view.rebased) {
        active_process_view = view;
        process_view_rebase_active = 1;
        Camera2D camera = {.offset = {(float)view.x, (float)view.y},
                           .target = {0, 0}, .rotation = 0, .zoom = (float)view.zoom};
        BeginMode2D(camera);
    }
    return 1;
}

static int
end_process_view(ProcessRenderView view)
{
    if (view.rebased) {
        EndMode2D();
        process_view_rebase_active = 0;
    }
    return !view.scissor || mv_window_clip_end();
}

static MvCollisionShape
graphic_bounds_shape(MvGraphic graphic, const MvImageGraphic *image)
{
    if (!image) return graphic.shape;
    double width = image->region.width, height = image->region.height;
    return (MvCollisionShape){.kind = MV_COLLISION_RECT, .width = width, .height = height,
        .offset_x = width / 2 - image->pivot_x, .offset_y = height / 2 - image->pivot_y};
}

static int
view_coordinate_valid(double local, double zoom, double offset)
{
    double projected = local * zoom + offset;
    return isfinite(local) && fabs(local) <= FLT_MAX / 16 &&
           isfinite(projected) && fabs(projected) <= FLT_MAX / 16;
}

static int
view_geometry_valid(MvCollisionShape shape, MvCollisionTransform transform,
                    ProcessRenderView view)
{
    MvCollisionBounds b;
    if (!mv_collision_bounds(shape, transform, &b) ||
        !view_coordinate_valid(transform.x, view.zoom, view.x) ||
        !view_coordinate_valid(transform.y, view.zoom, view.y))
        return 0;
    double left = b.x - b.half_width, right = b.x + b.half_width;
    double top = b.y - b.half_height, bottom = b.y + b.half_height;
    return view_coordinate_valid(left, view.zoom, view.x) &&
           view_coordinate_valid(right, view.zoom, view.x) &&
           view_coordinate_valid(top, view.zoom, view.y) &&
           view_coordinate_valid(bottom, view.zoom, view.y);
}

static int
graphic_view_valid(MvGraphic graphic, const MvImageGraphic *image,
                   MvCollisionTransform transform, ProcessRenderView view)
{
    return view_geometry_valid(graphic_bounds_shape(graphic, image), transform, view);
}

static int
process_view_local(double x, double y, double *local_x, double *local_y)
{
    *local_x = x - active_process_view.origin_x;
    *local_y = y - active_process_view.origin_y;
    return isfinite(*local_x) && isfinite(*local_y) &&
           fabs(*local_x) <= FLT_MAX / 16 && fabs(*local_y) <= FLT_MAX / 16;
}

typedef struct {
    ProcessRenderView view;
    MvCollisionBounds bounds;
    double pivot_x, pivot_y;
    int has_bounds;
} DebugGraph;

/* Copy geometry at submission time. Later prepare/command calls may replace
 * descriptors; the overlay must not keep an image or process pointer alive. */
static DebugGraph
debug_graph(ProcessRenderView view, MvGraphic graphic, const MvImageGraphic *image,
            MvCollisionTransform transform, uint32_t flags)
{
    DebugGraph graph = {.view = view, .pivot_x = transform.x, .pivot_y = transform.y};
    if (flags & MV_DEBUG_BOUNDS)
        graph.has_bounds = mv_collision_bounds(graphic_bounds_shape(graphic, image),
                                               transform, &graph.bounds);
    return graph;
}

static int
debug_extent_visible(ProcessRenderView view, double x, double y, double hx, double hy)
{
    if (!isfinite(x) || !isfinite(y) || !isfinite(hx) || !isfinite(hy) ||
        fabs(x) + hx > FLT_MAX / 16 || fabs(y) + hy > FLT_MAX / 16)
        return 0;
    x = x * view.zoom + view.x;
    y = y * view.zoom + view.y;
    hx *= view.zoom;
    hy *= view.zoom;
    return isfinite(x) && isfinite(y) && isfinite(hx) && isfinite(hy) &&
           fabs(x) + hx <= FLT_MAX / 16 && fabs(y) + hy <= FLT_MAX / 16 &&
           x + hx >= view.clip.x && x - hx <= (double)view.clip.x + view.clip.width &&
           y + hy >= view.clip.y && y - hy <= (double)view.clip.y + view.clip.height;
}

static void
draw_debug_graph(DebugGraph graph, uint32_t flags)
{
    if (!begin_process_view(graph.view)) return;
    MvCollisionBounds b = graph.bounds;
    if (!graph.view.rebased) { b.x += graph.view.x; b.y += graph.view.y; }
    if (graph.has_bounds && debug_extent_visible(graph.view, graph.bounds.x, graph.bounds.y,
                                                  graph.bounds.half_width, graph.bounds.half_height))
        DrawRectangleLinesEx((Rectangle){b.x - b.half_width, b.y - b.half_height,
            2 * b.half_width, 2 * b.half_height}, 1, SKYBLUE);
    double x = graph.pivot_x, y = graph.pivot_y;
    if (!graph.view.rebased) { x += graph.view.x; y += graph.view.y; }
    if ((flags & MV_DEBUG_PIVOTS) && debug_extent_visible(graph.view, graph.pivot_x,
                                                           graph.pivot_y, 4, 4)) {
        DrawRectangleRec((Rectangle){x - 4, y, 9, 1}, YELLOW);
        DrawRectangleRec((Rectangle){x, y - 4, 1, 9}, YELLOW);
    }
    (void)end_process_view(graph.view);
}

static void
draw_debug_collider(MvCollisionGeometry g, ProcessRenderView view)
{
    double x = g.x, y = g.y;
    if (view.rebased) { x -= view.origin_x; y -= view.origin_y; }
    if (!debug_extent_visible(view, x, y, g.bound_x, g.bound_y)) return;
    if (!view.rebased) { x += view.x; y += view.y; }
    if (g.kind == MV_COLLISION_CIRCLE) {
        Vector2 center = {(float)x, (float)y};
        if (view.rebased)
            DrawRing(center, fmaxf(0, (float)g.radius - 0.5f), (float)g.radius + 0.5f,
                     0, 360, 36, MAGENTA);
        else
            DrawCircleLinesV(center, (float)g.radius, MAGENTA);
        return;
    }
    double ax = g.ux * g.hx, ay = g.uy * g.hx;
    double bx = -g.uy * g.hy, by = g.ux * g.hy;
    Vector2 corners[] = {{x - ax - bx, y - ay - by}, {x + ax - bx, y + ay - by},
                         {x + ax + bx, y + ay + by}, {x - ax + bx, y - ay + by}};
    for (size_t i = 0; i < 4; ++i)
        DrawLineEx(corners[i], corners[(i + 1) % 4], 1, MAGENTA);
}

static void
draw_debug_live(MvContext *ctx, ProcessRenderFrame frame, uint32_t flags)
{
    size_t cursor = 0;
    MvLiveProcess live;
    while (malvado_process_live_next(ctx, &cursor, &live)) {
        MvCollisionGeometry collider;
        int has_collider = (flags & MV_DEBUG_COLLIDERS) &&
            malvado_process_collider_geometry(ctx, live, &collider);
        ProcessRenderView view;
        if ((!has_collider && !(flags & MV_DEBUG_PROCESS_IDS)) ||
            !process_render_view(ctx, live.ref, frame, &view) || !begin_process_view(view))
            continue;
        if (has_collider) draw_debug_collider(collider, view);
        double local_x = live.x, local_y = live.y;
        if (view.rebased) {
            local_x -= view.origin_x;
            local_y -= view.origin_y;
        }
        double x = local_x + 5, y = local_y + 5;
        if (!view.rebased) { x += view.x; y += view.y; }
        /* The label is anchored five logical units from the process origin.
         * Test the actual anchor so a visible label is not culled merely
         * because its process origin is just outside the clip. */
        if ((flags & MV_DEBUG_PROCESS_IDS) &&
            debug_extent_visible(view, local_x + 5, local_y + 5, 0, 0)) {
            char text[64];
            snprintf(text, sizeof(text), "ID %" PRIu64 " TYPE %" PRIu64, live.ref.id, live.type);
            DrawTextEx(GetFontDefault(), text, (Vector2){x, y}, 10, 1, LIME);
        }
        (void)end_process_view(view);
    }
}

static void
draw_debug_hud(MvContext *ctx, uint32_t flags)
{
    int y = 4;
    char text[96];
    if (flags & MV_DEBUG_FPS) {
        double interval = GetFrameTime();
        if (isfinite(interval) && interval > 0) {
            snprintf(text, sizeof(text), "FPS: %.1f (%.2f ms)", 1.0 / interval,
                     interval * 1000.0);
            DrawText(text, 4, y, 10, WHITE);
            y += 12;
        }
    }
    if (flags & MV_DEBUG_STATS) {
        MvDiagnosticSnapshot stats = {.size = sizeof(stats), .version = 1};
        if (mv_diagnostic_snapshot(ctx, &stats) == MV_OK) {
            snprintf(text, sizeof(text), "Ticks: %" PRIu64 "  Live: %" PRIu64,
                     stats.actual_ticks, stats.live_processes);
            DrawText(text, 4, y, 10, WHITE);
        }
    }
}

typedef struct {
    /* World-rect projection and the visible screen window, in the coordinate
     * space the obstacle rects are drawn in. */
    double offset_x, offset_y, zoom, origin_x, origin_y;
    double min_x, min_y, max_x, max_y;
    int offered, rebased;
} WorldOverlay;

static int
world_debug_obstacle(size_t id, MvRect rect, void *user)
{
    (void)id;
    WorldOverlay *overlay = user;
    if (overlay->offered >= MV_DEBUG_WORLD_OBSTACLE_CAP)
        return 0;
    ++overlay->offered;
    double local_left = rect.x, local_top = rect.y;
    if (overlay->rebased) {
        local_left -= overlay->origin_x;
        local_top -= overlay->origin_y;
        double local_right = local_left + rect.width, local_bottom = local_top + rect.height;
        if (!isfinite(local_left) || !isfinite(local_top) ||
            !isfinite(local_right) || !isfinite(local_bottom) ||
            fabs(local_left) > FLT_MAX / 16 || fabs(local_top) > FLT_MAX / 16 ||
            fabs(local_right) > FLT_MAX / 16 || fabs(local_bottom) > FLT_MAX / 16)
            return 1;
    }
    double left = local_left * overlay->zoom + overlay->offset_x;
    double top = local_top * overlay->zoom + overlay->offset_y;
    double width = rect.width * overlay->zoom, height = rect.height * overlay->zoom;
    double right = left + width, bottom = top + height;
    /* Rect extents are finite at insertion, but can exceed float drawing
     * range; skip only the outline and keep walking the world. */
    if (!isfinite(left) || !isfinite(top) || !isfinite(width) || !isfinite(height) ||
        fabs(left) > FLT_MAX / 16 || fabs(top) > FLT_MAX / 16 ||
        fabs(width) > FLT_MAX / 16 || fabs(height) > FLT_MAX / 16 ||
        !isfinite(right) || fabs(right) > FLT_MAX / 16 ||
        !isfinite(bottom) || fabs(bottom) > FLT_MAX / 16)
        return 1;
    if (right >= overlay->min_x && left <= overlay->max_x &&
        bottom >= overlay->min_y && top <= overlay->max_y) {
        if (overlay->rebased) {
            left = local_left; top = local_top; width = rect.width; height = rect.height;
        }
        DrawRectangleLinesEx((Rectangle){(float)left, (float)top,
            (float)width, (float)height}, 1, ORANGE);
    }
    return 1;
}

int
mv_window_draw_world(MvContext *ctx, const MvCollisionWorld *world,
                     const MvProcessRef *projection)
{
    if (!IsWindowReady() || !drawing_active || !ctx || !world)
        return 0;
    uint32_t debug = 0;
    if (mv_debug_config(ctx, &debug) != MV_OK || !(debug & MV_DEBUG_WORLD))
        return 0;
    int width, height;
    if (!mv_game_size(&width, &height))
        return 0;
    WorldOverlay overlay = {.zoom = 1};
    if (projection) {
        /* Project and clip like the projection process's own graph: suspend
         * host scopes, apply its camera/region view, then restore. */
        int saved_clip = clip_active, saved_scroll = scroll_active;
        MvCameraViewport clip = current_clip;
        float scroll_x = saved_scroll ? current_scroll_x : 0;
        float scroll_y = saved_scroll ? current_scroll_y : 0;
        if (saved_scroll) (void)mv_window_scroll_end();
        if (saved_clip) (void)mv_window_clip_end();
        int drawn = 0;
        if (malvado_process_camera_registry(ctx)) {
            ProcessRenderFrame frame = {saved_clip ? &clip : NULL, width, height,
                                         scroll_x, scroll_y};
            ProcessRenderView view;
            if (process_render_view(ctx, *projection, frame, &view) &&
                begin_process_view(view)) {
                overlay.offset_x = view.x;
                overlay.offset_y = view.y;
                overlay.zoom = view.zoom;
                overlay.rebased = view.rebased;
                overlay.origin_x = view.origin_x;
                overlay.origin_y = view.origin_y;
                overlay.min_x = view.clip.x;
                overlay.max_x = (double)view.clip.x + view.clip.width;
                overlay.min_y = view.clip.y;
                overlay.max_y = (double)view.clip.y + view.clip.height;
                (void)mv_collision_world_visit(world, world_debug_obstacle, &overlay);
                if (!end_process_view(view)) drawn = 0;
                else drawn = 1;
            }
        }
        if (saved_clip) (void)mv_window_clip_begin(clip.x, clip.y, clip.width, clip.height);
        if (saved_scroll) (void)mv_window_scroll_begin(scroll_x, scroll_y);
        return drawn;
    }
    /* No projection: current window coordinates under the active clip and
     * scroll scopes; the active scissor and camera already clip drawing. */
    double base_x = clip_active ? current_clip.x : 0;
    double base_y = clip_active ? current_clip.y : 0;
    double span_x = clip_active ? current_clip.width : width;
    double span_y = clip_active ? current_clip.height : height;
    double shift_x = scroll_active ? current_scroll_x : 0;
    double shift_y = scroll_active ? current_scroll_y : 0;
    overlay.min_x = base_x + shift_x;
    overlay.max_x = base_x + span_x + shift_x;
    overlay.min_y = base_y + shift_y;
    overlay.max_y = base_y + span_y + shift_y;
    (void)mv_collision_world_visit(world, world_debug_obstacle, &overlay);
    return 1;
}

int
mv_window_draw_texts(MvContext *ctx)
{
    if (!IsWindowReady() || !drawing_active || clip_active || scroll_active || !ctx)
        return 0;
    return malvado_text_entries_draw(ctx);
}

int
malvado_window_draw_process_graphics(MvContext *ctx, MvRenderPrepare prepare, void *user)
{
    if (!drawing_active || !ctx || !malvado_process_camera_registry(ctx))
        return 0;
    size_t count;
    if (mv_process_draw_order(ctx, NULL, 0, &count) != MV_OK ||
        count > SIZE_MAX / sizeof(MvProcessDrawInfo))
        return 0;
    MvProcessDrawInfo *items = count ? malloc(count * sizeof(*items)) : NULL;
    if (count && !items)
        return 0;
    size_t total;
    if (mv_process_draw_order(ctx, items, count, &total) != MV_OK) {
        free(items);
        return 0;
    }
    int width, height;
    if (!mv_game_size(&width, &height)) { free(items); return 0; }
    int saved_clip = clip_active, saved_scroll = scroll_active;
    MvCameraViewport clip = current_clip;
    float scroll_x = saved_scroll ? current_scroll_x : 0;
    float scroll_y = saved_scroll ? current_scroll_y : 0;
    ProcessRenderFrame frame = {saved_clip ? &clip : NULL, width, height, scroll_x, scroll_y};
    uint32_t debug = 0;
    (void)mv_debug_config(ctx, &debug);
    DebugGraph *graphs = NULL;
    size_t graph_count = 0;
    int render_success = 1;
    if ((debug & (MV_DEBUG_BOUNDS | MV_DEBUG_PIVOTS)) && total && total <= SIZE_MAX / sizeof(*graphs))
        graphs = malloc(total * sizeof(*graphs));
    if (saved_scroll && !mv_window_scroll_end())
        render_success = 0;
    if (saved_clip && !mv_window_clip_end())
        render_success = 0;
    for (size_t i = 0; i < total; ++i) {
        MvProcessRef ref;
        MvGraphic graphic = {0};
        MvImageGraphic image;
        int present, has_image;
        if (mv_process_ref_create(ctx, items[i].id, &ref) != MV_OK)
            continue;
        int graph_enabled = 1;
        if (prepare) {
            mv_window_flush();
            graph_enabled = prepare(ref, user);
        }
        if (mv_process_graphic_get(ctx, ref, &graphic, &present) != MV_OK ||
            mv_process_image_get(ctx, ref, &image, &has_image) != MV_OK)
            continue;
        MvCollisionTransform transform;
        if (mv_process_position(ctx, ref, &transform.x, &transform.y) != MV_OK ||
            mv_process_angle(ctx, ref, &transform.angle) != MV_OK ||
            mv_process_scale(ctx, ref, &transform.scale) != MV_OK)
            continue;
        ProcessDrawStyle saved_style = process_draw_style;
        int saved_style_active = process_draw_style_active;
        if (mv_process_tint(ctx, ref, &process_draw_style.tint) != MV_OK ||
            mv_process_alpha(ctx, ref, &process_draw_style.alpha) != MV_OK ||
            mv_process_blend(ctx, ref, &process_draw_style.blend) != MV_OK) {
            process_draw_style = saved_style;
            process_draw_style_active = saved_style_active;
            continue;
        }
        process_draw_style_active = 1;
        size_t command_count = 0;
        if (mv_process_draw_count(ctx, ref, &command_count) != MV_OK) {
            render_success = 0;
            process_draw_style = saved_style;
            process_draw_style_active = saved_style_active;
            continue;
        }
        /* Preserve the primitive world-coordinate limit before projection;
         * camera/scroll cancellation must not make invalid input drawable. */
        int draw_graph = graph_enabled && (present || has_image) && fabs(transform.x) <= FLT_MAX / 16 &&
                         fabs(transform.y) <= FLT_MAX / 16;
        ProcessRenderView view;
        if (!process_render_view(ctx, ref, frame, &view)) {
            process_draw_style = saved_style;
            process_draw_style_active = saved_style_active;
            continue;
        }
        if (!begin_process_view(view)) {
            render_success = 0;
            process_draw_style = saved_style;
            process_draw_style_active = saved_style_active;
            continue;
        }
        const MvImageGraphic *selected_image = has_image ? &image : NULL;
        MvCollisionTransform debug_transform = transform;
        if (!view.rebased) {
            transform.x += view.x;
            transform.y += view.y;
        } else {
            transform.x -= view.origin_x;
            transform.y -= view.origin_y;
            debug_transform = transform;
            if (draw_graph)
                draw_graph = graphic_view_valid(graphic, selected_image, transform, view);
        }
        MvPalette *image_palette = NULL;
        (void)mv_process_image_palette_get(ctx, ref, &image_palette);
        /* Individually valid offsets can exceed the scroll limit when added. */
        int draw_commands = command_count && isfinite(view.x) && isfinite(view.y) &&
                            fabs(view.x) <= FLT_MAX / 16 && fabs(view.y) <= FLT_MAX / 16;
        int scope_needed = draw_graph || draw_commands;
        int process_scope = !scope_needed || process_blend_begin(process_draw_style.blend);
        if (!process_scope)
            render_success = 0;
        if (draw_graph && process_scope &&
            draw_selected_graph(graphic, selected_image, transform, image_palette) && graphs)
            graphs[graph_count++] = debug_graph(view, graphic, selected_image, debug_transform, debug);
        if (draw_commands && process_scope) {
            int commands_drawn = !view.rebased ? draw_projected_commands(ctx, ref, view.x, view.y)
                                                : visit_process_commands(ctx, ref);
            if (!commands_drawn) render_success = 0;
        }
        if (scope_needed && process_scope) process_blend_end(process_draw_style.blend);
        if (!end_process_view(view)) render_success = 0;
        process_draw_style = saved_style;
        process_draw_style_active = saved_style_active;
    }
    /* No preparation callbacks or retained commands run in the overlay pass. */
    for (size_t i = 0; i < graph_count; ++i) draw_debug_graph(graphs[i], debug);
    free(graphs);
    if (debug & (MV_DEBUG_COLLIDERS | MV_DEBUG_PROCESS_IDS)) draw_debug_live(ctx, frame, debug);
    /* Complete queued texture uses before returning to the host. */
    mv_window_flush();
    if (saved_clip && !mv_window_clip_begin(clip.x, clip.y, clip.width, clip.height))
        render_success = 0;
    if (saved_scroll && !mv_window_scroll_begin(scroll_x, scroll_y))
        render_success = 0;
    free(items);
    return render_success;
}

int
mv_window_draw_debug_hud(MvContext *ctx)
{
    if (!IsWindowReady() || !drawing_active || !ctx || clip_active || scroll_active)
        return 0;
    uint32_t debug = 0;
    if (mv_debug_config(ctx, &debug) != MV_OK)
        return 0;
    if (debug & (MV_DEBUG_FPS | MV_DEBUG_STATS)) {
        malvado_window_present();
        draw_debug_hud(ctx, debug);
    }
    return 1;
}

int
mv_window_draw_process_graphics(MvContext *ctx)
{
    return malvado_window_draw_process_graphics(ctx, NULL, NULL);
}

int
mv_window_draw_fade(MvColor color)
{
    if (!drawing_active || clip_active || scroll_active)
        return 0;
    int width, height;
    if (!mv_game_size(&width, &height))
        return 0;
    if (color.a == 0)
        return 1;
    return mv_window_draw_box(0, 0, width, height, 1, color);
}

int
mv_window_draw_box(int x, int y, int width, int height, int filled, MvColor color)
{
    if (!IsWindowReady() || width <= 0 || height <= 0 || (filled != 0 && filled != 1) ||
        (int64_t)x + width > INT_MAX || (int64_t)y + height > INT_MAX)
        return 0;
    Color c = {color.r, color.g, color.b, color.a};
    if (process_view_rebase_active) {
        double local_x, local_y;
        if (!process_view_local(x, y, &local_x, &local_y) ||
            !view_coordinate_valid(local_x, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_y, active_process_view.zoom, active_process_view.y) ||
            !view_coordinate_valid(local_x + width, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_y + height, active_process_view.zoom, active_process_view.y))
            return 0;
        Rectangle rectangle = {(float)local_x, (float)local_y, (float)width, (float)height};
        if (filled || width == 1 || height == 1) DrawRectangleRec(rectangle, c);
        else DrawRectangleLinesEx(rectangle, 1, c);
        return 1;
    }
    /* A one-pixel-wide or one-pixel-high rectangle has no interior. */
    if (filled || width == 1 || height == 1)
        DrawRectangle(x, y, width, height, c);
    else
        DrawRectangleLines(x, y, width, height, c);
    return 1;
}

int
mv_window_draw_circle(int x, int y, int radius, int filled, MvColor color)
{
    if (!IsWindowReady() || radius <= 0 || (filled != 0 && filled != 1) ||
        (int64_t)x + radius > INT_MAX || (int64_t)x - radius < INT_MIN ||
        (int64_t)y + radius > INT_MAX || (int64_t)y - radius < INT_MIN)
        return 0;
    Color c = {color.r, color.g, color.b, color.a};
    if (process_view_rebase_active) {
        double local_x, local_y;
        if (!process_view_local(x, y, &local_x, &local_y) ||
            !view_coordinate_valid(local_x - radius, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_x + radius, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_y - radius, active_process_view.zoom, active_process_view.y) ||
            !view_coordinate_valid(local_y + radius, active_process_view.zoom, active_process_view.y))
            return 0;
        Vector2 center = {(float)local_x, (float)local_y};
        if (filled) DrawCircleV(center, (float)radius, c);
        else DrawRing(center, fmaxf(0, (float)radius - 0.5f), (float)radius + 0.5f,
                      0, 360, 36, c);
        return 1;
    }
    if (filled)
        DrawCircle(x, y, (float)radius, c);
    else
        DrawCircleLines(x, y, (float)radius, c);
    return 1;
}

/* Draw a prepared shape now, with the same code as a stored command. */
static int
draw_prepared(MvStoredDraw *command, MvResult prepared)
{
    if (prepared != MV_OK) return 0;
    if (command->kind != MV_STORED_MESH || command->data)
        draw_stored_command(command, NULL);
    if (command->destroy) command->destroy(command->data);
    return 1;
}

static int
frame_active(void)
{
    return IsWindowReady() && drawing_active;
}

int
mv_window_draw_point(int x, int y, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_point(&command, x, y, color));
}

int
mv_window_draw_line(int x1, int y1, int x2, int y2, double thickness, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_line(&command, x1, y1, x2, y2, thickness, color));
}

int
mv_window_draw_rect(int x, int y, int width, int height, double radius, int filled,
                    double thickness, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_rect(&command, x, y, width, height, radius, filled, thickness, color));
}

int
mv_window_draw_circle_styled(int x, int y, int radius, int filled, double thickness,
                             MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_circle(&command, x, y, radius, filled, thickness, color));
}

int
mv_window_draw_triangle(int x1, int y1, int x2, int y2, int x3, int y3, int filled, double thickness,
                        MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_triangle(&command, x1, y1, x2, y2, x3, y3, filled, thickness, color));
}

int
mv_window_draw_ellipse(int x, int y, int radius_x, int radius_y, double angle, int filled,
                       double thickness, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_ellipse(&command, x, y, radius_x, radius_y, angle, filled, thickness, color));
}

int
mv_window_draw_polygon(const MvDrawPoint *points, size_t count, int filled, double thickness,
                       MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_polygon(&command, points, count, filled, thickness, color));
}

int
mv_window_draw_polyline(const MvDrawPoint *points, size_t count, int closed, double thickness,
                        MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_polyline(&command, points, count, closed, thickness, color));
}

int
mv_window_draw_arc(int x, int y, int radius, double start, double sweep, double thickness,
                   MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_arc(&command, x, y, radius, start, sweep, thickness, color));
}

int
mv_window_draw_sector(int x, int y, int radius, double start, double sweep, int filled,
                      double thickness, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_sector(&command, x, y, radius, start, sweep, filled, thickness, color));
}

int
mv_window_draw_bezier(const MvDrawPoint *points, size_t count, double thickness, MvColor color)
{
    MvStoredDraw command;
    return frame_active() && draw_prepared(&command,
        malvado_prepare_bezier(&command, points, count, thickness, color));
}

int
mv_window_draw_transformed_rect(float x, float y, float width, float height,
                                float pivot_x, float pivot_y, float angle, MvColor color)
{
    if (!IsWindowReady() || !isfinite(x) || !isfinite(y) || !isfinite(width) ||
        !isfinite(height) || !isfinite(pivot_x) || !isfinite(pivot_y) || !isfinite(angle) ||
        width <= 0 || height <= 0)
        return 0;
    DrawRectanglePro((Rectangle){x, y, width, height}, (Vector2){pivot_x, pivot_y}, angle,
                     (Color){color.r, color.g, color.b, color.a});
    return 1;
}

int
mv_window_draw_filled_circle(float x, float y, float radius, MvColor color)
{
    if (!IsWindowReady() || !isfinite(x) || !isfinite(y) || !isfinite(radius) || radius <= 0)
        return 0;
    DrawCircleV((Vector2){x, y}, radius, (Color){color.r, color.g, color.b, color.a});
    return 1;
}

void mv_window_draw_text(const char *text, int x, int y, int size, MvColor c)
{
    c = process_tint_color(c);
    if (process_view_rebase_active) {
        double local_x, local_y;
        if (!process_view_local(x, y, &local_x, &local_y) ||
            !view_coordinate_valid(local_x, active_process_view.zoom, active_process_view.x) ||
            !view_coordinate_valid(local_y, active_process_view.zoom, active_process_view.y))
            return;
        int font_size = size < 10 ? 10 : size;
        DrawTextEx(GetFontDefault(), text, (Vector2){(float)local_x, (float)local_y},
                   (float)font_size, (float)(font_size / 10), (Color){c.r, c.g, c.b, c.a});
        return;
    }
    DrawText(text, x, y, size, (Color){c.r, c.g, c.b, c.a});
}

/* Convert 8-bit pixels to RGBA8 without rounding. Return 0 and unload the image
 * if this fails. ImageFormat is not used because it does not check allocations. */
static int
image_to_rgba8(Image *image)
{
    int channels = 0;
    switch (image->data ? image->format : 0) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: channels = 1; break;
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: channels = 2; break;
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8: channels = 3; break;
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: return 1;
    default: break;
    }
    /* Files can be larger than the size limit of mutable images. */
    size_t count = channels ? (size_t)image->width * (size_t)image->height : 0;
    uint8_t *pixels = count && count <= SIZE_MAX / 4 ? RL_MALLOC(count * 4) : NULL;
    if (pixels) malvado_pixels_expand(image->data, channels, count, pixels);
    UnloadImage(*image);
    image->data = pixels;
    image->format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    return pixels != NULL;
}

/* OpenGL ES can only read back RGBA textures, so Android uploads PNG files as
 * RGBA8. Clone, crop, blit, save and encode need that readback. */
static int
prepare_png_upload(Image *image)
{
#ifdef __ANDROID__
    return image_to_rgba8(image);
#else
    return IsImageValid(*image);
#endif
}

MvImage *
mv_image_load(const char *path)
{
    if (!path || !IsWindowReady() || !IsFileExtension(path, ".png"))
        return NULL;
    char *resolved = image_resolve_path(path);
    if (!resolved) return NULL;
    for (MvImage *cached = image_sources; cached; cached = cached->next) {
        if (!cached->pixels && !cached->indexed && image_path_equal(cached->path, resolved)) {
            free(resolved);
            if (cached->references == SIZE_MAX) return NULL;
            ++cached->references;
            return cached;
        }
    }
    Image source = LoadImage(path);
    if (!prepare_png_upload(&source)) { free(resolved); return NULL; }
    Texture2D texture = LoadTextureFromImage(source);
    UnloadImage(source);
    if (!IsTextureValid(texture)) { free(resolved); return NULL; }
    MvImage *image = calloc(1, sizeof(*image));
    if (!image) {
        UnloadTexture(texture);
        free(resolved);
        return NULL;
    }
    image->texture = texture;
    image->references = 1;
    image_register_source(image, resolved);
    diagnostic_increment(&live_images);
    return image;
}

MvImage *
mv_image_from_rgba(int width, int height, const uint8_t *pixels, size_t length)
{
    if (!IsWindowReady() || !pixels || width < 1 || height < 1 || width > 8192 || height > 8192)
        return NULL;
    size_t required = (size_t)width * (size_t)height * 4;
    if (length < required) return NULL;
    Image source = {.data = (void *)pixels, .width = width, .height = height,
                    .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D texture = LoadTextureFromImage(source);
    if (!IsTextureValid(texture)) return NULL;
    MvImage *image = calloc(1, sizeof(*image));
    if (!image) {
        UnloadTexture(texture);
        return NULL;
    }
    image->texture = texture;
    image->references = 1;
    diagnostic_increment(&live_images);
    return image;
}

static const char *
png_pixel_count(const uint8_t *data, size_t length, size_t *pixels)
{
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!data || length < 24 || length > 64u * 1024u * 1024u ||
        memcmp(data, signature, sizeof(signature)) || memcmp(data + 12, "IHDR", 4))
        return "invalid PNG data or size";
    /* Bound dimensions before asking the backend to allocate decoded pixels. */
    size_t count = 1;
    for (size_t offset = 16; offset <= 20; offset += 4) {
        uint32_t dimension = ((uint32_t)data[offset] << 24) |
            ((uint32_t)data[offset + 1] << 16) | ((uint32_t)data[offset + 2] << 8) |
            data[offset + 3];
        if (!dimension || dimension > 8192) return "PNG dimensions must be in 1..8192";
        count *= dimension;
    }
    *pixels = count;
    return NULL;
}

MvImage *
mv_image_from_png(const uint8_t *data, size_t length)
{
    size_t pixels;
    if (!IsWindowReady() || png_pixel_count(data, length, &pixels)) return NULL;
    Image source = LoadImageFromMemory(".png", data, (int)length);
    if (!prepare_png_upload(&source)) return NULL;
    Texture2D texture = LoadTextureFromImage(source);
    UnloadImage(source);
    if (!IsTextureValid(texture)) return NULL;
    MvImage *image = calloc(1, sizeof(*image));
    if (!image) {
        UnloadTexture(texture);
        return NULL;
    }
    image->texture = texture;
    image->references = 1;
    diagnostic_increment(&live_images);
    return image;
}

static MvResult
image_from_rgba_indexed(int width, int height, uint8_t *pixels, size_t length,
                        MvPalette *source_palette, const MvColor *colors, size_t count,
                        MvImage **out, char *diagnostic, size_t capacity)
{
    if (!pixels || !colors || count < 1 || count > 256 || width < 1 || height < 1 ||
        width > 8192 || height > 8192 || (size_t)width > SIZE_MAX / (size_t)height / 4 ||
        length < (size_t)width * (size_t)height * 4) return MV_INVALID_ARGUMENT;
    size_t pixel_count = (size_t)width * (size_t)height;
    uint8_t *indices = malloc(pixel_count), *mask = malloc(pixel_count);
    if (!indices || !mask) {
        free(indices); free(mask);
        if (diagnostic && capacity) snprintf(diagnostic,capacity,"out of memory indexing pixels");
        return MV_OUT_OF_MEMORY;
    }
    if (malvado_indexed_rgba_map(pixels, pixel_count, colors, count, indices, mask,
                                 diagnostic, capacity, (size_t)width) != MV_OK) {
        free(indices); free(mask); return MV_INVALID_ARGUMENT;
    }
    malvado_indexed_rgba_expand(indices, mask, pixel_count, colors, pixels);
    Image rgba_image={.data=pixels,.width=width,.height=height,.mipmaps=1,
        .format=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D texture=LoadTextureFromImage(rgba_image);
    if (!IsTextureValid(texture)) {
        free(indices); free(mask);
        if (diagnostic && capacity) snprintf(diagnostic,capacity,"could not create indexed image texture");
        return MV_IO_ERROR;
    }
    MvImage *image=calloc(1,sizeof(*image));
    IndexedImage *indexed = calloc(1,sizeof(*indexed));
    if (!image || !indexed) {
        free(image); free(indexed); free(indices); free(mask); UnloadTexture(texture);
        if (diagnostic && capacity) snprintf(diagnostic,capacity,"out of memory creating indexed image");
        return MV_OUT_OF_MEMORY;
    }
    MvResult result = mv_palette_retain(source_palette);
    if (result != MV_OK) {
        free(image); free(indexed); free(indices); free(mask); UnloadTexture(texture); return result;
    }
    image->texture=texture; image->references=1;
    indexed->indices=indices; indexed->mask=mask; indexed->pixel_count=pixel_count;
    indexed->palette_count=count; indexed->source_palette=source_palette;
    memcpy(indexed->default_snapshot,colors,count*sizeof(*colors));
    image->indexed=indexed;
    image_live_register(image);
    SetTextureFilter(image->texture,TEXTURE_FILTER_POINT);
    diagnostic_increment(&live_images);
    *out=image;
    return MV_OK;
}

MvResult
mv_image_from_indexed_png(const uint8_t *data, size_t length, MvPalette *source_palette,
                          MvImage **out, char *diagnostic, size_t diagnostic_capacity)
{
    if (diagnostic && diagnostic_capacity) diagnostic[0]='\0';
    if (!data || !source_palette || !out)
        return MV_INVALID_ARGUMENT;
    if (!IsWindowReady()) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic,diagnostic_capacity,"indexed PNG loading needs a graphics window");
        return MV_INVALID_ARGUMENT;
    }
    size_t pixel_count;
    const char *error = png_pixel_count(data, length, &pixel_count);
    if (!error && pixel_count > INDEXED_PIXEL_LIMIT) error = "indexed PNG exceeds the 4 Mi pixel limit";
    if (error) {
        if (diagnostic && diagnostic_capacity)
            snprintf(diagnostic, diagnostic_capacity, "%s", error);
        return MV_INVALID_ARGUMENT;
    }
    size_t count;
    if (mv_palette_size(source_palette, &count) != MV_OK) return MV_INVALID_ARGUMENT;
    MvColor colors[256];
    if (mv_palette_copy(source_palette, colors, 256) != MV_OK) return MV_INVALID_ARGUMENT;
    Image decoded = LoadImageFromMemory(".png", data, (int)length);
    if (!IsImageValid(decoded)) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic,diagnostic_capacity,"PNG decode failed");
        return MV_INVALID_ARGUMENT;
    }
    int width = decoded.width, height = decoded.height;
    Color *pixels = LoadImageColors(decoded);
    UnloadImage(decoded);
    if (!pixels) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic,diagnostic_capacity,"out of memory decoding PNG pixels");
        return MV_OUT_OF_MEMORY;
    }
    _Static_assert(sizeof(Color) == 4 && offsetof(Color, r) == 0 && offsetof(Color, g) == 1 &&
        offsetof(Color, b) == 2 && offsetof(Color, a) == 3, "raylib Color is packed RGBA");
    MvResult result = image_from_rgba_indexed(width, height, (uint8_t *)pixels,
        (size_t)width * height * 4, source_palette, colors, count, out, diagnostic, diagnostic_capacity);
    UnloadImageColors(pixels);
    return result;
}

int
malvado_image_indexed_palette_size(const MvImage *image, size_t *out)
{
    if (!image || !out || !image->indexed) return 0;
    *out = image->indexed->palette_count;
    return 1;
}

static MvResult
load_indexed_texture(const MvImage *image, const MvColor *colors, Texture2D *out)
{
#ifdef MV_VISUAL_TEST_HOOKS
    ++test_indexed_texture_attempts;
    if (test_indexed_texture_failures) {
        --test_indexed_texture_failures;
        return MV_IO_ERROR;
    }
#endif
    const IndexedImage *indexed = image->indexed;
    uint8_t *rgba = malloc(indexed->pixel_count * 4);
    if (!rgba) return MV_OUT_OF_MEMORY;
    malvado_indexed_rgba_expand(indexed->indices, indexed->mask, indexed->pixel_count, colors, rgba);
    Texture2D texture = LoadTextureFromImage((Image){.data = rgba, .width = image->texture.width,
        .height = image->texture.height, .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    free(rgba);
    if (!IsTextureValid(texture)) return MV_IO_ERROR;
    SetTextureFilter(texture, TEXTURE_FILTER_POINT);
    *out = texture;
    return MV_OK;
}

#ifdef MV_VISUAL_TEST_HOOKS
void
malvado_test_indexed_texture_refresh_failures(unsigned count)
{
    test_indexed_texture_failures = count;
    test_indexed_texture_attempts = 0;
    test_indexed_texture_warnings = 0;
}

unsigned
malvado_test_indexed_texture_refresh_attempts(void)
{
    return test_indexed_texture_attempts;
}

unsigned
malvado_test_indexed_texture_refresh_warnings(void)
{
    return test_indexed_texture_warnings;
}
#endif

MvResult
malvado_image_palette_lease(MvImage *image, MvPalette *palette, int acquire)
{
    if (!image || !image->indexed || !palette) return MV_INVALID_ARGUMENT;
    IndexedImage *indexed=image->indexed;
    size_t count;
    if (mv_palette_size(palette,&count)!=MV_OK || count!=indexed->palette_count)
        return MV_INVALID_ARGUMENT;
    if (palette == indexed->source_palette) return MV_OK;
    for (size_t i=0;i<INDEXED_VARIANT_SLOTS;++i) {
        if (indexed->variants[i].palette==palette) {
            if (acquire) {
                if (indexed->variants[i].leases==SIZE_MAX) return MV_OVERFLOW;
                ++indexed->variants[i].leases;
            } else if (indexed->variants[i].leases) {
                if (--indexed->variants[i].leases==0) {
                    if (IsTextureValid(indexed->variants[i].texture)) {
                        mv_window_flush();
                        UnloadTexture(indexed->variants[i].texture);
                    }
                    indexed->variant_bytes-=indexed->variants[i].bytes;
                    mv_palette_release(indexed->variants[i].palette);
                    memset(&indexed->variants[i],0,sizeof(indexed->variants[i]));
                }
            }
            return MV_OK;
        }
    }
    if (!acquire) return MV_OK;
    size_t slot=INDEXED_VARIANT_SLOTS;
    for (size_t i=0;i<INDEXED_VARIANT_SLOTS;++i)
        if (!indexed->variants[i].palette) { slot=i; break; }
    size_t bytes=indexed->pixel_count*4;
    if (slot==INDEXED_VARIANT_SLOTS || bytes>INDEXED_VARIANT_BYTE_LIMIT ||
        bytes>INDEXED_VARIANT_BYTE_LIMIT-indexed->variant_bytes)
        return MV_OUT_OF_MEMORY;
    MvResult result=mv_palette_retain(palette);
    if (result!=MV_OK) return result;
    MvColor colors[256];
    Texture2D texture;
    result = mv_palette_copy(palette, colors, count);
    if (result == MV_OK) result = load_indexed_texture(image, colors, &texture);
    if (result != MV_OK) {
        mv_palette_release(palette);
        return result;
    }
    indexed->variants[slot].palette=palette;
    indexed->variants[slot].texture=texture;
    memcpy(indexed->variants[slot].snapshot, colors, count * sizeof(*colors));
    indexed->variants[slot].leases=1;
    indexed->variants[slot].bytes=bytes;
    indexed->variant_bytes+=bytes;
    return MV_OK;
}

int
mv_image_retain(MvImage *image)
{
    if (!image || image->references == SIZE_MAX) return 0;
    ++image->references;
    return 1;
}

void
mv_image_destroy(MvImage *image)
{
    if (!image)
        return;
    if (--image->references) return;
    if (image->path) {
        MvImage **link = &image_sources;
        while (*link && *link != image) link = &(*link)->next;
        if (*link) *link = image->next;
        free(image->path);
    }
    if (image->indexed) {
        MvImage **live_link = &live_image_list;
        while (*live_link && *live_link != image) live_link = &(*live_link)->next_live;
        if (*live_link) *live_link = image->next_live;
        if (IsWindowReady()) mv_window_flush();
        for (size_t i=0;i<INDEXED_VARIANT_SLOTS;++i) {
            if (IsTextureValid(image->indexed->variants[i].texture)) UnloadTexture(image->indexed->variants[i].texture);
            if (image->indexed->variants[i].palette) mv_palette_release(image->indexed->variants[i].palette);
        }
        mv_palette_release(image->indexed->source_palette);
        free(image->indexed->indices);
        free(image->indexed->mask);
        free(image->indexed);
    }
    UnloadTexture(image->texture);
    RL_FREE(image->pixels);
    free(image);
    if (live_images) --live_images;
}

int
mv_image_width(const MvImage *image)
{
    return image ? image->texture.width : 0;
}

int
mv_image_height(const MvImage *image)
{
    return image ? image->texture.height : 0;
}

static Image
rgba8_image(uint8_t *pixels, int width, int height)
{
    return (Image){.data = pixels, .width = width, .height = height, .mipmaps = 1,
                   .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}

/* Return the largest texture side of the device. raylib does not check it. */
static int
device_texture_side(void)
{
    int side = 0;
#ifdef MV_VISUAL_TEST_HOOKS
    if (test_texture_limit) return test_texture_limit;
#endif
#if defined(MV_DESKTOP_GLFW) || defined(__ANDROID__)
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &side);
#endif
    return side > 0 ? side : INT_MAX;
}

/* The engine limit is an input error. A smaller device limit is a backend error. */
static MvResult
check_new_image_size(int width, int height)
{
    if (!malvado_pixels_size(width, height)) return MV_INVALID_ARGUMENT;
    int side = device_texture_side();
    return width > side || height > side ? MV_IO_ERROR : MV_OK;
}

void
malvado_image_reload_complex(MvImage *image, int acquire)
{
    if (!image) return;
    if (acquire) {
        if (image->reload_complex != SIZE_MAX) ++image->reload_complex;
    } else if (image->reload_complex) {
        --image->reload_complex;
    }
}

int
malvado_image_reload_source(MvImage *image, const char *path)
{
    if (!malvado_image_reload_tracking_enabled() || image->path) return 1;
    char *resolved = image_resolve_path(path);
    if (!resolved) return 0;
    image_register_source(image, resolved);
    return 1;
}

int
malvado_image_reload(MvContext *ctx, const char *path, const char **diagnostic)
{
    static const char *failure;
    if (diagnostic) *diagnostic = NULL;
    if (!ctx || !path || !IsWindowReady()) {
        failure = "live image reload requires a graphical game context";
        goto rejected;
    }
    MvImage *image = NULL;
    for (MvImage *entry = image_sources; entry; entry = entry->next) {
        if (!image_path_equal(entry->path, path)) continue;
        if (entry->reload_complex || entry->indexed || entry->pixels) {
            failure = "metadata-dependent, indexed, or mutable image consumers are not supported";
            goto rejected;
        }
        image = entry;
    }
    /* A watched file without a live cached consumer needs no GPU work. */
    if (!image) return 2;
    FILE *file = fopen(path, "rb");
    if (!file) {
        failure = "cannot open the replacement PNG; keeping the previous image";
        goto rejected;
    }
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); failure = "cannot inspect the replacement PNG"; goto rejected; }
    long measured = ftell(file);
    if (measured < 0 || (unsigned long)measured > 64u * 1024u * 1024u ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        failure = "replacement PNG exceeds the 64 MiB input limit";
        goto rejected;
    }
    size_t length = (size_t)measured;
    uint8_t *bytes = malloc(length ? length : 1);
    if (!bytes) { fclose(file); failure = "out of memory reading the replacement PNG"; goto rejected; }
    size_t count = length ? fread(bytes, 1, length, file) : 0;
    int extra = fgetc(file);
    int failed = ferror(file);
    int close_failed = fclose(file) != 0;
    if (count != length || extra != EOF || failed || close_failed) {
        free(bytes);
        failure = "replacement PNG changed or could not be read completely";
        goto rejected;
    }
    size_t pixels;
    const char *invalid = png_pixel_count(bytes, length, &pixels);
    (void)pixels;
    if (!invalid) {
        Image source = LoadImageFromMemory(".png", bytes, (int)length);
        if (!IsImageValid(source)) invalid = "replacement PNG decode failed";
        else {
            int width = source.width, height = source.height;
            if (check_new_image_size(width, height) != MV_OK)
                invalid = "replacement PNG exceeds the graphics device texture limit";
            else {
                if (!prepare_png_upload(&source)) invalid = "replacement PNG decode failed";
                else {
                    Texture2D texture = LoadTextureFromImage(source);
                    if (!IsTextureValid(texture)) invalid = "cannot create the replacement GPU texture";
                    else {
                        const char *consumer = malvado_image_consumers_reload(ctx, image,
                            image->texture.width, image->texture.height, width, height, 0);
                        if (consumer) {
                            UnloadTexture(texture);
                            invalid = consumer;
                        } else {
                            /* Publish only after the candidate texture and every
                             * consumer have passed validation. */
                            Texture2D old = image->texture;
                            image->texture = texture;
                            (void)malvado_image_consumers_reload(ctx, image,
                                old.width, old.height, width, height, 1);
                            mv_window_flush();
                            UnloadTexture(old);
                            UnloadImage(source);
                            free(bytes);
                            return 1;
                        }
                    }
                }
            }
        }
        UnloadImage(source);
    }
    free(bytes);
    failure = invalid ? invalid : "invalid replacement PNG";
rejected:
    if (diagnostic) *diagnostic = failure;
    return 0;
}

/* Take the RL_MALLOC pixels in all cases, and free them on failure. */
static MvResult
image_from_owned_pixels(int width, int height, uint8_t *pixels, MvImage **out)
{
    MvImage *image = calloc(1, sizeof(*image));
    if (!image) { RL_FREE(pixels); return MV_OUT_OF_MEMORY; }
    image->texture = LoadTextureFromImage(rgba8_image(pixels, width, height));
    if (!IsTextureValid(image->texture)) {
        free(image);
        RL_FREE(pixels);
        return MV_IO_ERROR;
    }
    image->pixels = pixels;
    image->references = 1;
    diagnostic_increment(&live_images);
    *out = image;
    return MV_OK;
}

/* Borrow the pixels of a mutable image, or allocate a copy in *owned. The caller
 * frees the copy with RL_FREE. */
static MvResult
image_source_pixels(const MvImage *image, const uint8_t **pixels, uint8_t **owned)
{
    *owned = NULL;
    if (image->pixels) {
        *pixels = image->pixels;
        return MV_OK;
    }
    if (image->indexed) {
        const IndexedImage *indexed = image->indexed;
        MvColor colors[256];
        MvResult result = mv_palette_copy(indexed->source_palette, colors, 256);
        if (result != MV_OK) return result;
        *owned = RL_MALLOC(indexed->pixel_count * 4);
        if (!*owned) return MV_OUT_OF_MEMORY;
        malvado_indexed_rgba_expand(indexed->indices, indexed->mask, indexed->pixel_count, colors, *owned);
    } else {
        if (drawing_active) return MV_BUSY;
        Image source = LoadImageFromTexture(image->texture);
        if (!source.data) return MV_IO_ERROR;
        if (!image_to_rgba8(&source)) return MV_OUT_OF_MEMORY;
        *owned = source.data;
    }
    *pixels = *owned;
    return MV_OK;
}

static MvImageRegion
full_region(const MvImage *image)
{
    return (MvImageRegion){0, 0, mv_image_width(image), mv_image_height(image)};
}

static int
image_has_region(const MvImage *image, MvImageRegion region)
{
    return image && malvado_pixels_region_valid(mv_image_width(image), mv_image_height(image), region);
}

/* Check an edit completely before it changes a pixel. */
static MvResult
check_edit(const MvImage *image, MvImageRegion region)
{
    if (!image_has_region(image, region) || !image->pixels) return MV_INVALID_ARGUMENT;
    return drawing_active ? MV_BUSY : MV_OK;
}

MvResult
mv_image_create(int width, int height, MvColor color, MvImage **out)
{
    if (!out || !IsWindowReady()) return MV_INVALID_ARGUMENT;
    MvResult result = check_new_image_size(width, height);
    if (result != MV_OK) return result;
    uint8_t *pixels = RL_MALLOC(malvado_pixels_size(width, height));
    if (!pixels) return MV_OUT_OF_MEMORY;
    malvado_pixels_fill(pixels, width, (MvImageRegion){0, 0, width, height}, color);
    return image_from_owned_pixels(width, height, pixels, out);
}

MvResult
mv_image_mutable_from_png(const uint8_t *data, size_t length, MvImage **out)
{
    size_t count;
    if (!out || !IsWindowReady() || png_pixel_count(data, length, &count)) return MV_INVALID_ARGUMENT;
    Image source = LoadImageFromMemory(".png", data, (int)length);
    if (!source.data) return MV_INVALID_ARGUMENT;
    MvResult result = check_new_image_size(source.width, source.height);
    if (result != MV_OK) { UnloadImage(source); return result; }
    if (!image_to_rgba8(&source)) return MV_OUT_OF_MEMORY;
    return image_from_owned_pixels(source.width, source.height, source.data, out);
}

MvResult
mv_image_crop(const MvImage *image, MvImageRegion region, MvImage **out)
{
    if (!out || !image_has_region(image, region)) return MV_INVALID_ARGUMENT;
    MvResult result = check_new_image_size(region.width, region.height);
    if (result != MV_OK) return result;
    const uint8_t *source;
    uint8_t *owned;
    result = image_source_pixels(image, &source, &owned);
    if (result != MV_OK) return result;
    uint8_t *pixels = RL_MALLOC(malvado_pixels_size(region.width, region.height));
    if (pixels) malvado_pixels_read(source, mv_image_width(image), region, pixels);
    RL_FREE(owned);
    if (!pixels) return MV_OUT_OF_MEMORY;
    return image_from_owned_pixels(region.width, region.height, pixels, out);
}

MvResult
mv_image_clone(const MvImage *image, MvImage **out)
{
    return mv_image_crop(image, full_region(image), out);
}

int
mv_image_is_mutable(const MvImage *image)
{
    return image && image->pixels;
}

MvResult
mv_image_get_pixel(const MvImage *image, int x, int y, MvColor *color)
{
    uint8_t rgba[4];
    if (!color) return MV_INVALID_ARGUMENT;
    MvResult result = mv_image_get_pixels(image, (MvImageRegion){x, y, 1, 1}, rgba, sizeof(rgba));
    if (result == MV_OK) *color = (MvColor){rgba[0], rgba[1], rgba[2], rgba[3]};
    return result;
}

MvResult
mv_image_set_pixel(MvImage *image, int x, int y, MvColor color)
{
    return mv_image_fill(image, (MvImageRegion){x, y, 1, 1}, color);
}

MvResult
mv_image_clear(MvImage *image, MvColor color)
{
    return mv_image_fill(image, full_region(image), color);
}

MvResult
mv_image_fill(MvImage *image, MvImageRegion region, MvColor color)
{
    MvResult result = check_edit(image, region);
    if (result != MV_OK) return result;
    malvado_pixels_fill(image->pixels, mv_image_width(image), region, color);
    image->dirty = 1;
    return MV_OK;
}

MvResult
mv_image_get_pixels(const MvImage *image, MvImageRegion region, uint8_t *out, size_t capacity)
{
    if (!out || !image_has_region(image, region) || !image->pixels) return MV_INVALID_ARGUMENT;
    if (capacity < malvado_pixels_size(region.width, region.height)) return MV_BUFFER_TOO_SMALL;
    malvado_pixels_read(image->pixels, mv_image_width(image), region, out);
    return MV_OK;
}

MvResult
mv_image_set_pixels(MvImage *image, MvImageRegion region, const uint8_t *pixels, size_t length)
{
    if (!pixels || !image_has_region(image, region) ||
        length != malvado_pixels_size(region.width, region.height)) return MV_INVALID_ARGUMENT;
    MvResult result = check_edit(image, region);
    if (result != MV_OK) return result;
    malvado_pixels_write(image->pixels, mv_image_width(image), region, pixels);
    image->dirty = 1;
    return MV_OK;
}

MvResult
mv_image_blit(MvImage *destination, const MvImage *source, const MvImageBlit *options)
{
    MvImageBlit blit = options ? *options : (MvImageBlit){0};
    MvImageRegion region = blit.source;
    if (!region.x && !region.y && !region.width && !region.height) region = full_region(source);
    if (!image_has_region(source, region) ||
        (blit.mode != MV_IMAGE_BLIT_ALPHA && blit.mode != MV_IMAGE_BLIT_REPLACE))
        return MV_INVALID_ARGUMENT;
    MvResult result = check_edit(destination, full_region(destination));
    if (result != MV_OK) return result;
    if (!malvado_pixels_blit_visible(mv_image_width(destination), mv_image_height(destination),
                                     region, blit.x, blit.y)) return MV_OK;
    const uint8_t *pixels;
    uint8_t *owned;
    result = image_source_pixels(source, &pixels, &owned);
    if (result != MV_OK) return result;
    malvado_pixels_blit(destination->pixels, mv_image_width(destination), mv_image_height(destination),
        pixels, mv_image_width(source), region, blit.x, blit.y, blit.mode == MV_IMAGE_BLIT_REPLACE);
    RL_FREE(owned);
    destination->dirty = 1;
    return MV_OK;
}

MvResult
mv_image_encode(const MvImage *image, MvImageFormat format, uint8_t **bytes, size_t *length)
{
    if (!image || !bytes || !length || format != MV_IMAGE_FORMAT_PNG) return MV_INVALID_ARGUMENT;
    const uint8_t *pixels;
    uint8_t *owned;
    MvResult result = image_source_pixels(image, &pixels, &owned);
    if (result != MV_OK) return result;
    int size = 0;
    uint8_t *encoded = ExportImageToMemory(
        rgba8_image((uint8_t *)pixels, mv_image_width(image), mv_image_height(image)), ".png", &size);
    RL_FREE(owned);
    if (!encoded || size <= 0) { RL_FREE(encoded); return MV_IO_ERROR; }
    *bytes = encoded;
    *length = (size_t)size;
    return MV_OK;
}

void
mv_image_bytes_free(uint8_t *bytes)
{
    RL_FREE(bytes);
}

static int
has_png_extension(const char *path)
{
    size_t length = strlen(path);
    if (length < 4) return 0;
    const char *end = path + length - 4;
    return end[0] == '.' && (end[1] == 'p' || end[1] == 'P') &&
           (end[2] == 'n' || end[2] == 'N') && (end[3] == 'g' || end[3] == 'G');
}

static MvResult
image_write_result(MvStorageStatus status, const char **text)
{
    switch (status) {
    case MV_STORAGE_OK: return MV_OK;
    case MV_STORAGE_MISSING: *text = "the folder does not exist"; return MV_NOT_FOUND;
    case MV_STORAGE_INVALID_ARGUMENT:
    case MV_STORAGE_INVALID_PATH: *text = "the path is not valid"; return MV_INVALID_ARGUMENT;
    case MV_STORAGE_WRONG_KIND:
        *text = "the path names a folder, a link, or a file with more than one hard link";
        return MV_INVALID_ARGUMENT;
    case MV_STORAGE_OUT_OF_MEMORY: *text = "out of memory"; return MV_OUT_OF_MEMORY;
    case MV_STORAGE_PERMISSION: *text = "permission denied"; return MV_IO_ERROR;
    case MV_STORAGE_LIMIT: *text = "the path is too long or the file is too large"; return MV_IO_ERROR;
    case MV_STORAGE_POST_COMMIT:
        *text = "the folder sync failed, but the new file is already in place";
        return MV_IO_ERROR;
    default: *text = "the file system could not write the file"; return MV_IO_ERROR;
    }
}

static const char *
image_encode_error(MvResult result)
{
    if (result == MV_BUSY) return "a frame is open and the image is not mutable";
    if (result == MV_OUT_OF_MEMORY) return "out of memory";
    return "the image could not be read or encoded as PNG";
}

MvResult
mv_image_save(const MvImage *image, const char *path, const char **diagnostic)
{
    const char *text = NULL;
    MvResult result = MV_INVALID_ARGUMENT;
    uint8_t *bytes;
    size_t length;
    if (!image) text = "the image is missing";
    else if (!path || !*path) text = "the path is empty";
    else if (!has_png_extension(path)) text = "the file name must end in .png";
    else {
        result = mv_image_encode(image, MV_IMAGE_FORMAT_PNG, &bytes, &length);
        if (result == MV_OK) {
            result = image_write_result(malvado_write_file_atomic(path, bytes, length), &text);
            mv_image_bytes_free(bytes);
        } else text = image_encode_error(result);
    }
    if (result != MV_OK && diagnostic) *diagnostic = text;
    return result;
}

#ifdef MV_VISUAL_TEST_HOOKS
unsigned
malvado_test_image_uploads(void)
{
    return test_image_upload_count;
}

/* Replace the device texture limit, or restore it with 0. Return the limit. */
int
malvado_test_texture_limit(int limit)
{
    test_texture_limit = limit;
    return device_texture_side();
}
#endif

static Texture2D
image_palette_texture(MvImage *image, MvPalette *palette)
{
    IndexedImage *indexed=image->indexed;
    if (image->pixels && image->dirty) {
        /* Draw queued uses of the old pixels before the texture changes. */
        mv_window_flush();
        UpdateTexture(image->texture, image->pixels);
        image->dirty = 0;
#ifdef MV_VISUAL_TEST_HOOKS
        ++test_image_upload_count;
#endif
    }
    if (!indexed) return palette ? (Texture2D){0} : image->texture;
    int is_default=palette==NULL || palette==indexed->source_palette;
    if (is_default) palette=indexed->source_palette;
    size_t slot=INDEXED_VARIANT_SLOTS;
    if (!is_default) for (size_t i=0;i<INDEXED_VARIANT_SLOTS;++i)
        if (indexed->variants[i].palette==palette) { slot=i; break; }
    if (!is_default && slot==INDEXED_VARIANT_SLOTS) return (Texture2D){0};
    MvColor colors[256];
    if (mv_palette_copy(palette,colors,indexed->palette_count)!=MV_OK) return (Texture2D){0};
    MvColor *snapshot=is_default ? indexed->default_snapshot : indexed->variants[slot].snapshot;
    Texture2D old_texture=is_default ? image->texture : indexed->variants[slot].texture;
    uint64_t *failure_frame = is_default ? &indexed->default_failure_frame :
        &indexed->variants[slot].failure_frame;
    int *failure_logged = is_default ? &indexed->default_failure_logged :
        &indexed->variants[slot].failure_logged;
    if (IsTextureValid(old_texture) && !memcmp(colors,snapshot,indexed->palette_count*sizeof(MvColor)))
        return old_texture;
    if (*failure_frame == image_render_frame) return old_texture;
    Texture2D texture;
    if (load_indexed_texture(image, colors, &texture) != MV_OK) {
        *failure_frame = image_render_frame;
        if (!*failure_logged) {
            static const char message[] = "indexed image palette texture refresh failed; keeping previous texture";
            backend_emit(MV_DIAG_WARN, "raylib: ", message, sizeof(message) - 1,
#ifdef __ANDROID__
                         ANDROID_LOG_WARN
#else
                         0
#endif
            );
            *failure_logged = 1;
#ifdef MV_VISUAL_TEST_HOOKS
            ++test_indexed_texture_warnings;
#endif
        }
        return old_texture;
    }
    if (IsTextureValid(old_texture)) {
        mv_window_flush();
        UnloadTexture(old_texture);
    }
    if (is_default) image->texture=texture;
    else indexed->variants[slot].texture=texture;
    memcpy(snapshot,colors,indexed->palette_count*sizeof(MvColor));
    *failure_frame = 0;
    *failure_logged = 0;
    return texture;
}

void
mv_image_draw(const MvImage *image, int x, int y)
{
    if (image) {
        Vector2 position = {(float)x, (float)y};
        if (process_view_rebase_active) {
            double local_x, local_y;
            if (!process_view_local(x, y, &local_x, &local_y) ||
                !view_coordinate_valid(local_x, active_process_view.zoom, active_process_view.x) ||
                !view_coordinate_valid(local_y, active_process_view.zoom, active_process_view.y) ||
                !view_coordinate_valid(local_x + mv_image_width(image), active_process_view.zoom,
                                       active_process_view.x) ||
                !view_coordinate_valid(local_y + mv_image_height(image), active_process_view.zoom,
                                       active_process_view.y))
                return;
            position = (Vector2){(float)local_x, (float)local_y};
        }
        Texture2D texture=image_palette_texture((MvImage *)image,NULL);
        if (IsTextureValid(texture)) {
            if (process_view_rebase_active) DrawTextureV(texture, position, WHITE);
            else DrawTexture(texture,x,y,WHITE);
        }
    }
}

int
mv_image_draw_region(const MvImage *image, MvImageRegion region, MvImageTransform transform)
{
    return image_draw_region_palette(image, NULL, region, transform, 0);
}

static int
image_draw_region_palette(const MvImage *image, MvPalette *palette, MvImageRegion region,
                          MvImageTransform transform, int rebased)
{
    if (!mv_image_region_valid(image, region, transform)) return 0;
    /* Public positions are doubles, but raylib's direct and unity-view
     * destinations are floats. Reject values that cannot be represented
     * safely instead of narrowing DBL_MAX to infinity. */
    if (!process_view_rebase_active &&
        (fabs(transform.x) > FLT_MAX / 16 || fabs(transform.y) > FLT_MAX / 16))
        return 0;
    if (process_view_rebase_active) {
        if (!rebased) {
            double local_x = (double)transform.x - active_process_view.origin_x;
            double local_y = (double)transform.y - active_process_view.origin_y;
            if (!isfinite(local_x) || !isfinite(local_y) ||
                fabs(local_x) > FLT_MAX / 16 || fabs(local_y) > FLT_MAX / 16)
                return 0;
            transform.x = (float)local_x;
            transform.y = (float)local_y;
        }
        double width = region.width, height = region.height;
        MvCollisionShape shape = {.kind = MV_COLLISION_RECT, .width = width, .height = height,
            .offset_x = width / 2 - transform.pivot_x,
            .offset_y = height / 2 - transform.pivot_y};
        MvCollisionTransform geometry = {transform.x, transform.y, transform.rotation, transform.scale};
        if (!view_geometry_valid(shape, geometry, active_process_view)) return 0;
    }
    Texture2D texture=image_palette_texture((MvImage *)image,palette);
    if (!IsTextureValid(texture)) return 0;
    Rectangle source={(float)region.x,(float)region.y,(float)region.width,(float)region.height};
    Rectangle destination={transform.x,transform.y,region.width*transform.scale,region.height*transform.scale};
    Vector2 pivot={transform.pivot_x*transform.scale,transform.pivot_y*transform.scale};
    MvColor tint=process_tint_color((MvColor){255,255,255,255});
    DrawTexturePro(texture,source,destination,pivot,transform.rotation,
        (Color){tint.r,tint.g,tint.b,tint.a});
    return 1;
}
void mv_window_flush(void) { rlDrawRenderBatchActive(); }
void
malvado_window_present(void)
{
#ifdef MV_DESKTOP_GLFW
    if (!drawing_active || !game_target_active || game_target_presented ||
        clip_active || scroll_active) return;
    {
        EndTextureMode();
        int fw = 0, fh = 0;
        if (owned_window) glfwGetFramebufferSize(owned_window, &fw, &fh);
        MvPresentationRect rect;
        if (fw > 0 && fh > 0 &&
            mv_presentation_rect(&configured_game, fw, fh, &rect)) {
            GLint viewport[4];
            glGetIntegerv(GL_VIEWPORT, viewport);
            Matrix projection = rlGetMatrixProjection();
            Matrix modelview = rlGetMatrixModelview();
            rlViewport(0, 0, fw, fh);
            rlSetFramebufferWidth(fw);
            rlSetFramebufferHeight(fh);
            rlMatrixMode(RL_PROJECTION);
            rlLoadIdentity();
            rlOrtho(0, fw, fh, 0, 0.0, 1.0);
            rlMatrixMode(RL_MODELVIEW);
            rlLoadIdentity();
            rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD);
            rlSetBlendMode(BLEND_CUSTOM);
            DrawTexturePro(game_target.texture,
                           (Rectangle){0, 0, (float)configured_game.width,
                                       -(float)configured_game.height},
                           (Rectangle){rect.x, rect.y, rect.width, rect.height},
                           (Vector2){0, 0}, 0, WHITE);
            mv_window_flush();
            rlSetBlendMode(BLEND_ALPHA);
            rlSetBlendFactors(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD);
            rlSetMatrixProjection(projection);
            rlSetMatrixModelview(modelview);
            rlViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            rlSetFramebufferWidth(game_framebuffer_width);
            rlSetFramebufferHeight(game_framebuffer_height);
        }
        game_target_presented = 1;
    }
#endif
}

void mv_window_end(void)
{
    if (scroll_active) (void)mv_window_scroll_end();
    if (clip_active) (void)mv_window_clip_end();
#ifdef MV_DESKTOP_GLFW
    changed_pad_slots = 0;
#endif
    malvado_window_present();
    EndDrawing();
    if (drawing_active) diagnostic_increment(&window_end_calls);
    drawing_active = 0;
    capture_text_input();
    capture_keyboard();
#ifndef __ANDROID__
    capture_mouse();
#endif
    capture_pads();
    int resize_width = 0, resize_height = 0;
    if (mv_window_size(&resize_width, &resize_height))
        mv_window_resize_sample(resize_width, resize_height);
}

MvResult
mv_platform_diagnostic_snapshot(MvPlatformDiagnosticSnapshot *out)
{
    if (!out || out->size != sizeof(*out) || out->version != 1)
        return MV_INVALID_ARGUMENT;
    MvPlatformDiagnosticSnapshot snapshot = {0};
    snapshot.size = sizeof(snapshot);
    snapshot.version = 1;
    if (sdk_window_session) {
        snapshot.availability |= MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE;
        snapshot.window_end_calls = window_end_calls;
        snapshot.textures = live_images;
        snapshot.fonts = live_fonts;
    }
    if (sdk_audio_session) {
        snapshot.availability |= MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE;
        snapshot.decoded_sound_samples = live_sound_samples;
        snapshot.music_streams = live_music_streams;
        snapshot.sound_instances = live_sound_instances;
    }
    *out = snapshot;
    return MV_OK;
}
