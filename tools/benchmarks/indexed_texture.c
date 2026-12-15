/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#include "raylib.h"
#include "rlgl.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SPRITE_W = 32, SPRITE_H = 32, COLORS = 4, VARIANTS = 4 };
static const int actor_counts[] = {64, 256, 1024};
static const Color source_colors[COLORS] = {
    {230, 40, 35, 255}, {40, 190, 65, 255}, {45, 80, 230, 255}, {245, 205, 40, 255}
};
static const Color palette_colors[VARIANTS][COLORS] = {
    {{230,40,35,255},{40,190,65,255},{45,80,230,255},{245,205,40,255}},
    {{245,130,35,255},{230,55,125,255},{70,210,210,255},{230,230,230,255}},
    {{155,75,210,255},{65,180,100,255},{230,180,70,255},{55,75,115,255}},
    {{250,210,160,255},{130,75,40,255},{35,140,130,255},{185,45,45,255}}
};

static const char *const fragment_shader =
    "#version 330\n"
    "in vec2 fragTexCoord; in vec4 fragColor;\n"
    "uniform sampler2D texture0; uniform vec4 palette[4];\n"
    "out vec4 finalColor;\n"
    "void main() { vec2 sample = texture(texture0, fragTexCoord).rg;\n"
    " int i = int(sample.r * 255.0 + 0.5);\n"
    " vec4 c = palette[i]; c.a *= sample.g; finalColor = c * fragColor; }\n";

typedef struct {
    Texture2D texture[VARIANTS];
    unsigned char *rgba[VARIANTS];
    unsigned char *index_alpha;
    Texture2D indexed;
    Shader shader;
    int palette_location;
    size_t png_bytes;
    size_t rgba_bytes;
    size_t indexed_bytes;
} Assets;

static void
palette_floats(int variant, float values[COLORS * 4])
{
    for (int i = 0; i < COLORS; ++i) {
        Color c = palette_colors[variant][i];
        values[i * 4] = c.r / 255.0f;
        values[i * 4 + 1] = c.g / 255.0f;
        values[i * 4 + 2] = c.b / 255.0f;
        values[i * 4 + 3] = c.a / 255.0f;
    }
}

static int
assets_create(Assets *assets)
{
    Image generated = GenImageColor(SPRITE_W, SPRITE_H, BLANK);
    Color *pixels = (Color *)generated.data;
    for (int y = 0; y < SPRITE_H; ++y) {
        for (int x = 0; x < SPRITE_W; ++x) {
            int i = (x / 8 + y / 8) % COLORS;
            Color c = source_colors[i];
            if ((x + y) % 13 == 0) c.a = 0;
            else if ((x * 3 + y) % 11 == 0) c.a = 128;
            pixels[y * SPRITE_W + x] = c;
        }
    }
    int png_length = 0;
    unsigned char *png = ExportImageToMemory(generated, ".png", &png_length);
    UnloadImage(generated);
    if (!png || png_length <= 0) return 0;

    /* Decode the PNG through raylib's normal image decoder before making either path. */
    Image decoded = LoadImageFromMemory(".png", png, png_length);
    if (!IsImageValid(decoded) || decoded.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        UnloadImage(decoded);
        MemFree(png);
        return 0;
    }
    assets->png_bytes = (size_t)png_length;
    assets->rgba_bytes = SPRITE_W * SPRITE_H * 4u * VARIANTS;
    assets->indexed_bytes = SPRITE_W * SPRITE_H * 2u + COLORS * 4u;
    assets->index_alpha = MemAlloc(SPRITE_W * SPRITE_H * 2u);
    if (!assets->index_alpha) {
        UnloadImage(decoded);
        MemFree(png);
        return 0;
    }
    const unsigned char *rgba = decoded.data;
    for (int p = 0; p < SPRITE_W * SPRITE_H; ++p) {
        int match = -1;
        for (int i = 0; i < COLORS; ++i) {
            if (rgba[p * 4] == source_colors[i].r && rgba[p * 4 + 1] == source_colors[i].g &&
                rgba[p * 4 + 2] == source_colors[i].b) { match = i; break; }
        }
        if (match < 0) {
            UnloadImage(decoded);
            MemFree(png);
            return 0;
        }
        assets->index_alpha[p * 2] = (unsigned char)match;
        assets->index_alpha[p * 2 + 1] = rgba[p * 4 + 3];
    }
    UnloadImage(decoded);
    MemFree(png);

    for (int v = 0; v < VARIANTS; ++v) {
        assets->rgba[v] = MemAlloc(SPRITE_W * SPRITE_H * 4u);
        if (!assets->rgba[v]) return 0;
    }
    /* Fill expanded images after allocating all variants. */
    for (int p = 0; p < SPRITE_W * SPRITE_H; ++p) {
        int i = assets->index_alpha[p * 2];
        for (int v = 0; v < VARIANTS; ++v) {
            Color c = palette_colors[v][i];
            c.a = assets->index_alpha[p * 2 + 1];
            memcpy(&assets->rgba[v][p * 4], &c, sizeof(c));
        }
    }
    for (int v = 0; v < VARIANTS; ++v) {
        Image expanded = {assets->rgba[v], SPRITE_W, SPRITE_H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        assets->texture[v] = LoadTextureFromImage(expanded);
        SetTextureFilter(assets->texture[v], TEXTURE_FILTER_POINT);
        if (!IsTextureValid(assets->texture[v])) return 0;
    }
    Image ia = {assets->index_alpha, SPRITE_W, SPRITE_H, 1, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA};
    assets->indexed = LoadTextureFromImage(ia);
    SetTextureFilter(assets->indexed, TEXTURE_FILTER_POINT);
    assets->shader = LoadShaderFromMemory(NULL, fragment_shader);
    if (!IsTextureValid(assets->indexed) || !IsShaderValid(assets->shader)) return 0;
    assets->palette_location = GetShaderLocation(assets->shader, "palette");
    return assets->palette_location >= 0;
}

static void
assets_destroy(Assets *assets)
{
    for (int v = 0; v < VARIANTS; ++v) {
        if (assets->texture[v].id) UnloadTexture(assets->texture[v]);
        MemFree(assets->rgba[v]);
    }
    if (assets->indexed.id) UnloadTexture(assets->indexed);
    if (assets->shader.id) UnloadShader(assets->shader);
    MemFree(assets->index_alpha);
}

static double
percentile(double *values, int count, double p)
{
    for (int i = 0; i < count; ++i)
        for (int j = i + 1; j < count; ++j)
            if (values[j] < values[i]) { double t = values[i]; values[i] = values[j]; values[j] = t; }
    return values[(int)((count - 1) * p)];
}

static void
run_case(Assets *assets, int indexed, int actors, int variants, int dynamic, int frames)
{
    double *submit_ms = MemAlloc((size_t)frames * sizeof(*submit_ms));
    double *frame_ms = MemAlloc((size_t)frames * sizeof(*frame_ms));
    double *update_ms = MemAlloc((size_t)frames * sizeof(*update_ms));
    if (!submit_ms || !frame_ms || !update_ms) {
        MemFree(submit_ms); MemFree(frame_ms); MemFree(update_ms); return;
    }
    float uniforms[COLORS * 4];
    if (indexed && !dynamic) {
        palette_floats(0, uniforms);
        SetShaderValueV(assets->shader, assets->palette_location, uniforms,
                        SHADER_UNIFORM_VEC4, COLORS);
    }
    for (int frame = 0; frame < frames && !WindowShouldClose(); ++frame) {
        double update_start = GetTime();
        int palette = dynamic ? frame % VARIANTS : 0;
        if (indexed && dynamic) {
            palette_floats(palette, uniforms);
            SetShaderValueV(assets->shader, assets->palette_location, uniforms,
                            SHADER_UNIFORM_VEC4, COLORS);
        } else if (dynamic) {
            for (int v = 0; v < variants; ++v) {
                for (int p = 0; p < SPRITE_W * SPRITE_H; ++p) {
                    int i = assets->index_alpha[p * 2];
                    Color c = palette_colors[(v + palette) % VARIANTS][i];
                    c.a = assets->index_alpha[p * 2 + 1];
                    memcpy(&assets->rgba[v][p * 4], &c, sizeof(c));
                }
                UpdateTexture(assets->texture[v], assets->rgba[v]);
            }
        }
        update_ms[frame] = (GetTime() - update_start) * 1000.0;
        BeginDrawing();
        ClearBackground((Color){22, 24, 30, 255});
        double start = GetTime();
        if (indexed) BeginShaderMode(assets->shader);
        for (int i = 0; i < actors; ++i) {
            int v = variants == 1 ? 0 : i % variants;
            if (indexed && variants > 1) {
                /* Uniform changes require a flush; this makes palette switches explicit. */
                if (i > 0) rlDrawRenderBatchActive();
                palette_floats((v + palette) % VARIANTS, uniforms);
                SetShaderValueV(assets->shader, assets->palette_location, uniforms,
                                SHADER_UNIFORM_VEC4, COLORS);
            }
            Texture2D texture = indexed ? assets->indexed : assets->texture[v];
            DrawTextureEx(texture, (Vector2){(float)((i * 37) % (GetScreenWidth() - 40)),
                                             (float)((i * 53) % (GetScreenHeight() - 40))},
                          0, 1, WHITE);
        }
        if (indexed) EndShaderMode();
        submit_ms[frame] = (GetTime() - start) * 1000.0;
        EndDrawing();
        frame_ms[frame] = (GetTime() - start) * 1000.0;
    }
    int measured = frames > 5 ? frames - 5 : frames;
    printf("path=%s actors=%d palettes=%d palette_update=%s frames=%d update_p50_ms=%.3f submit_p50_ms=%.3f frame_p50_ms=%.3f frame_p95_ms=%.3f\n",
           indexed ? "gpu-indexed" : "cpu-expanded", actors, variants,
           dynamic ? "every-frame" : "static", measured,
           percentile(update_ms + frames - measured, measured, 0.50),
           percentile(submit_ms + frames - measured, measured, 0.50),
           percentile(frame_ms + frames - measured, measured, 0.50),
           percentile(frame_ms + frames - measured, measured, 0.95));
    printf("  palette_update_bytes_per_frame~=%zu variant_uniform_bytes_per_frame~=%zu batch_state_changes_per_frame~=%d\n",
           dynamic ? (indexed ? COLORS * 4u * sizeof(float) :
                     (size_t)variants * SPRITE_W * SPRITE_H * 4u) : 0,
           indexed && variants > 1 ? (size_t)actors * COLORS * 4u * sizeof(float) : 0,
           indexed ? (variants > 1 ? actors - 1 : 0) :
                     (variants > 1 ? actors - 1 : 0));
    MemFree(submit_ms);
    MemFree(frame_ms);
    MemFree(update_ms);
}

int
main(int argc, char **argv)
{
    int frames = 120;
    if (argc == 3 && strcmp(argv[1], "--frames") == 0) frames = atoi(argv[2]);
    if (argc > 1 && (argc != 3 || strcmp(argv[1], "--frames") != 0)) {
        fprintf(stderr, "usage: %s [--frames count]\n", argv[0]);
        return 2;
    }
    if (frames < 10 || frames > 10000) return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    SetTraceLogLevel(LOG_INFO);
    InitWindow(1280, 800, "Indexed texture benchmark");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(0);
    Assets assets = {0};
    if (!assets_create(&assets)) {
        fprintf(stderr, "failed to create decoded PNG textures or GLSL shader\n");
        assets_destroy(&assets);
        CloseWindow();
        return 1;
    }
    SetTraceLogLevel(LOG_INFO);
    printf("raylib=%s backend=OpenGL profile=%d platform=desktop png_bytes=%zu source_rgba_bytes=%d cpu_rgba_textures_bytes=%zu gpu_index_alpha_bytes=%d palette_bytes=%d actors=64,256,1024 palettes=1,4\n",
           RAYLIB_VERSION, rlGetVersion(), assets.png_bytes,
           SPRITE_W * SPRITE_H * 4, assets.rgba_bytes, SPRITE_W * SPRITE_H * 2,
           COLORS * 4 * (int)sizeof(Color));
    printf("note: submit_p50 measures CPU draw submission only; frame_p50/p95 includes raylib EndDrawing and driver/present effects; no GPU timer query is used\n");
    for (size_t a = 0; a < sizeof(actor_counts) / sizeof(actor_counts[0]); ++a) {
        const int palette_counts[] = {1, VARIANTS};
        for (size_t v = 0; v < sizeof(palette_counts) / sizeof(palette_counts[0]); ++v) {
            int variants = palette_counts[v];
            for (int dynamic = 0; dynamic <= 1; ++dynamic) {
                run_case(&assets, 0, actor_counts[a], variants, dynamic, frames);
                run_case(&assets, 1, actor_counts[a], variants, dynamic, frames);
            }
        }
    }
    assets_destroy(&assets);
    CloseWindow();
    return 0;
}
