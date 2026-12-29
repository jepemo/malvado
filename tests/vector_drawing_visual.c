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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "malvado/camera.h"
#include "malvado/platform.h"
#include "raylib.h"
#include "rlgl.h"
#include "external/glad.h"

enum { SIDE = 200 };
static MvContext *ctx;
static MvProcessRef process;
static int canvas; /* The window has a virtual canvas. */
static int use_stored; /* Record shapes in the process, then draw it. */
static MvColor background = {0, 0, 0, 255};

static MvStepResult
idle(MvContext *context, MvProcessId id, void *user)
{
    (void)context; (void)id; (void)user;
    return MV_STEP_YIELD;
}

/* Read the current target. A window on a dense display has more pixels. */
static Image
capture(void)
{
    mv_window_flush();
    int width = canvas ? SIDE : GetRenderWidth(), height = canvas ? SIDE : GetRenderHeight();
    unsigned char *pixels = rlReadScreenPixels(width, height);
    assert(pixels);
    return (Image){pixels, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}

/* Draw one frame and return its pixels. */
static Image
frame(void (*draw)(MvColor), MvColor color)
{
    mv_window_begin(background);
    draw(color);
    Image result = capture();
    mv_window_end();
    assert(mv_process_draw_clear(ctx, process) == MV_OK);
    return result;
}

static void
expect_equal(Image actual, Image expected, const char *name)
{
    assert(actual.width == expected.width && actual.height == expected.height);
    size_t size = (size_t)actual.width * actual.height * 4;
    if (memcmp(actual.data, expected.data, size)) {
        fprintf(stderr, "%s: pixels differ\n", name);
        assert(!"wrong pixels");
    }
    UnloadImage(actual);
    UnloadImage(expected);
}

static void
stored(void)
{
    assert(mv_window_draw_process_commands(ctx, process));
}

/* Draw one shape with the selected path. */
#define SHAPE(name, ...) do { \
    if (use_stored) { \
        assert(mv_process_draw_##name(ctx, process, __VA_ARGS__) == MV_OK); \
        stored(); \
        assert(mv_process_draw_clear(ctx, process) == MV_OK); \
    } else { \
        assert(mv_window_draw_##name(__VA_ARGS__)); \
    } \
} while (0)

static Color
native(MvColor color)
{
    return (Color){color.r, color.g, color.b, color.a};
}

/* The original shapes, as the raylib calls that always painted them. */
static void
reference_shapes(MvColor color)
{
    Color c = native(color);
    DrawRectangle(5, 5, 30, 20, c);
    DrawRectangleLines(40, 5, 30, 20, c);
    DrawRectangle(75, 5, 1, 20, c);
    DrawRectangle(80, 5, 20, 1, c);
    DrawCircle(30, 60, 17, c);
    DrawCircleLines(80, 60, 17, c);
}

static void
reference_lines(MvColor color)
{
    Color c = native(color);
    DrawLineEx((Vector2){10.5f, 100.5f}, (Vector2){60.5f, 100.5f}, 1, c);
    DrawLineEx((Vector2){70.5f, 90.5f}, (Vector2){120.5f, 130.5f}, 6.5f, c);
    DrawRectangleRec((Rectangle){148.5f, 98.5f, 4, 4}, c);
}

static void
direct_shapes(MvColor color)
{
    assert(mv_window_draw_box(5, 5, 30, 20, 1, color));
    assert(mv_window_draw_box(40, 5, 30, 20, 0, color));
    assert(mv_window_draw_box(75, 5, 1, 20, 0, color));
    assert(mv_window_draw_box(80, 5, 20, 1, 0, color));
    assert(mv_window_draw_circle(30, 60, 17, 1, color));
    assert(mv_window_draw_circle(80, 60, 17, 0, color));
}

static void
stored_shapes(MvColor color)
{
    assert(mv_process_draw_box(ctx, process, 5, 5, 30, 20, 1, color) == MV_OK);
    assert(mv_process_draw_box(ctx, process, 40, 5, 30, 20, 0, color) == MV_OK);
    assert(mv_process_draw_box(ctx, process, 75, 5, 1, 20, 0, color) == MV_OK);
    assert(mv_process_draw_box(ctx, process, 80, 5, 20, 1, 0, color) == MV_OK);
    assert(mv_process_draw_circle(ctx, process, 30, 60, 17, 1, color) == MV_OK);
    assert(mv_process_draw_circle(ctx, process, 80, 60, 17, 0, color) == MV_OK);
    stored();
}

static void
stored_lines(MvColor color)
{
    assert(mv_process_draw_line(ctx, process, 10, 100, 60, 100, 1, color) == MV_OK);
    assert(mv_process_draw_line(ctx, process, 70, 90, 120, 130, 6.5, color) == MV_OK);
    assert(mv_process_draw_line(ctx, process, 150, 100, 150, 100, 4, color) == MV_OK);
    stored();
}

static void new_original_shapes(MvColor color);
static void new_original_lines(MvColor color);

/* The original calls keep every pixel, opaque and see-through. */
static void
original_shapes(void)
{
    const MvColor colors[] = {{255, 0, 0, 255}, {255, 0, 0, 128}};
    for (int i = 0; i < 2; ++i) {
        expect_equal(frame(direct_shapes, colors[i]), frame(reference_shapes, colors[i]), "direct shapes");
        expect_equal(frame(stored_shapes, colors[i]), frame(reference_shapes, colors[i]), "stored shapes");
        expect_equal(frame(stored_lines, colors[i]), frame(reference_lines, colors[i]), "stored lines");
        for (use_stored = 0; use_stored < 2; ++use_stored) {
            expect_equal(frame(new_original_shapes, colors[i]), frame(reference_shapes, colors[i]), "new shapes");
            expect_equal(frame(new_original_lines, colors[i]), frame(reference_lines, colors[i]), "new lines");
        }
        use_stored = 0;
    }
}

/* The new functions give the original pixels for the original inputs. */
static void
new_original_shapes(MvColor color)
{
    SHAPE(rect, 5, 5, 30, 20, 0, 1, 9, color);
    SHAPE(rect, 40, 5, 30, 20, 0, 0, 1, color);
    SHAPE(rect, 75, 5, 1, 20, 0, 0, 1, color);
    SHAPE(rect, 80, 5, 20, 1, 0, 0, 1, color);
    SHAPE(circle_styled, 30, 60, 17, 1, 9, color);
    SHAPE(circle_styled, 80, 60, 17, 0, 1, color);
}

static void
new_original_lines(MvColor color)
{
    SHAPE(line, 10, 100, 60, 100, 1, color);
    SHAPE(line, 70, 90, 120, 130, 6.5, color);
    SHAPE(line, 150, 100, 150, 100, 4, color);
}

static const MvDrawPoint square[] = {{30, 30}, {160, 30}, {160, 160}, {30, 160}};
static const MvDrawPoint zigzag[] = {{20, 150}, {60, 30}, {100, 150}, {140, 30}, {180, 150}};
static const MvDrawPoint hairpin[] = {{30, 100}, {160, 100}, {40, 110}};
static const MvDrawPoint short_segments[] = {{30, 100}, {160, 100}, {160, 103}, {40, 120}};
static const MvDrawPoint crossing[] = {{30, 30}, {160, 160}, {160, 30}, {30, 160}};
static const MvDrawPoint curve[] = {{20, 100}, {70, 10}, {130, 190}, {180, 100}};
static const MvDrawPoint tight_curve[] = {{60, 150}, {190, 20}, {10, 20}, {140, 150}};
static const MvDrawPoint concave[] = {{20, 20}, {180, 20}, {180, 180}, {100, 60}, {20, 180}};
static MvDrawPoint random_points[MV_DRAW_MAX_POINTS];

static void square_1(MvColor c) { SHAPE(polyline, square, 4, 1, 1, c); }
static void square_9(MvColor c) { SHAPE(polyline, square, 4, 1, 9, c); }
static void zigzag_1(MvColor c) { SHAPE(polyline, zigzag, 5, 0, 1, c); }
static void zigzag_12(MvColor c) { SHAPE(polyline, zigzag, 5, 0, 12, c); }
static void hairpin_12(MvColor c) { SHAPE(polyline, hairpin, 3, 0, 12, c); }
static void short_12(MvColor c) { SHAPE(polyline, short_segments, 4, 0, 12, c); }
static void crossing_9(MvColor c) { SHAPE(polyline, crossing, 4, 0, 9, c); }
static void random_2(MvColor c) { SHAPE(polyline, random_points, MV_DRAW_MAX_POINTS, 0, 2, c); }
static void bezier_1(MvColor c) { SHAPE(bezier, curve, 4, 1, c); }
static void bezier_10(MvColor c) { SHAPE(bezier, curve, 4, 10, c); }
static void bezier_20(MvColor c) { SHAPE(bezier, tight_curve, 4, 20, c); }
static void quadratic_10(MvColor c) { SHAPE(bezier, curve, 3, 10, c); }
static void arc_4(MvColor c) { SHAPE(arc, 100, 100, 60, 350, 120, 4, c); }
static void arc_thick(MvColor c) { SHAPE(arc, 100, 100, 15, 0, 300, 40, c); }
static void arc_full(MvColor c) { SHAPE(arc, 100, 100, 60, 25, -360, 8, c); }
static void sector_fill(MvColor c) { SHAPE(sector, 100, 100, 60, 300, 200, 1, 1, c); }
static void sector_7(MvColor c) { SHAPE(sector, 100, 100, 60, 300, 200, 0, 7, c); }
static void circle_7(MvColor c) { SHAPE(circle_styled, 100, 100, 60, 0, 7, c); }
static void ellipse_fill(MvColor c) { SHAPE(ellipse, 100, 100, 80, 30, 30, 1, 1, c); }
static void ellipse_12(MvColor c) { SHAPE(ellipse, 100, 100, 80, 6, 30, 0, 12, c); }
static void rect_5(MvColor c) { SHAPE(rect, 50, 60, 100, 40, 0, 0, 5, c); }
static void rounded_fill(MvColor c) { SHAPE(rect, 50, 60, 100, 40, 12, 1, 1, c); }
static void rounded_5(MvColor c) { SHAPE(rect, 50, 60, 100, 40, 12, 0, 5, c); }
static void triangle_fill(MvColor c) { SHAPE(triangle, 100, 20, 180, 170, 20, 150, 1, 1, c); }
static void triangle_6(MvColor c) { SHAPE(triangle, 100, 20, 180, 170, 20, 150, 0, 6, c); }
static void polygon_fill(MvColor c) { SHAPE(polygon, concave, 5, 1, 1, c); }
static void polygon_6(MvColor c) { SHAPE(polygon, concave, 5, 0, 6, c); }
static void point(MvColor c) { SHAPE(point, 100, 100, c); }

typedef struct {
    const char *name;
    void (*draw)(MvColor);
    int inside[2], outside[2]; /* One painted and one empty pixel. */
} Shape;
static const Shape shapes[] = {
    {"square 1", square_1, {90, 30}, {90, 32}},
    {"square 9", square_9, {160, 90}, {150, 90}},
    {"zigzag 1", zigzag_1, {80, 90}, {60, 60}},
    {"zigzag 12", zigzag_12, {100, 145}, {100, 100}},
    {"hairpin 12", hairpin_12, {100, 103}, {100, 90}},
    {"short segments 12", short_12, {160, 101}, {100, 90}},
    {"crossing 9", crossing_9, {95, 95}, {95, 60}},
    {"random 2", random_2, {-1}, {2, 2}},
    {"bezier 1", bezier_1, {100, 100}, {70, 30}},
    {"bezier 10", bezier_10, {100, 100}, {70, 30}},
    {"bezier 20", bezier_20, {100, 118}, {100, 150}},
    {"quadratic 10", quadratic_10, {73, 77}, {70, 30}},
    {"arc 4", arc_4, {142, 142}, {58, 100}},
    {"arc thicker than its radius", arc_thick, {100, 120}, {100, 60}},
    {"full arc", arc_full, {154, 125}, {100, 100}},
    {"sector fill", sector_fill, {130, 100}, {60, 100}},
    {"sector 7", sector_7, {159, 100}, {130, 105}},
    {"circle 7", circle_7, {100, 41}, {100, 100}},
    {"ellipse fill", ellipse_fill, {160, 135}, {160, 65}},
    {"ellipse 12", ellipse_12, {166, 138}, {160, 65}},
    {"rect 5", rect_5, {48, 58}, {53, 63}},
    {"rounded fill", rounded_fill, {100, 80}, {51, 61}},
    {"rounded 5", rounded_5, {100, 58}, {48, 58}},
    {"triangle fill", triangle_fill, {100, 100}, {30, 30}},
    {"triangle 6", triangle_6, {100, 23}, {100, 100}},
    {"polygon fill", polygon_fill, {100, 40}, {100, 120}},
    {"polygon 6", polygon_6, {100, 20}, {100, 40}},
    {"point", point, {100, 100}, {101, 100}},
};
enum { SHAPES = sizeof(shapes) / sizeof(*shapes) };

static Color
pixel(Image image, int x, int y)
{
    return GetImageColor(image, x * image.width / SIDE, y * image.height / SIDE);
}

static int
near_color(Color a, Color b)
{
    return abs(a.r - b.r) <= 2 && abs(a.g - b.g) <= 2 && abs(a.b - b.b) <= 2;
}

/* Each pixel has the background or one other color. Two layers of one shape
 * would give a third color. Return the number of painted pixels. */
static int
uniform_pixels(Image image, Color expected, const char *name)
{
    int painted = 0;
    Color *colors = image.data;
    for (int i = 0; i < image.width * image.height; ++i) {
        if (near_color(colors[i], native(background))) continue;
        if (!near_color(colors[i], expected)) {
            fprintf(stderr, "%s: pixel (%d, %d) is %u,%u,%u, expected %u,%u,%u\n", name,
                    i % image.width, i / image.width, colors[i].r, colors[i].g, colors[i].b,
                    expected.r, expected.g, expected.b);
            assert(!"a shape painted a pixel twice");
        }
        ++painted;
    }
    assert(painted);
    return painted;
}

static void
uniform_shapes(void)
{
    for (int i = 0; i < SHAPES; ++i) {
        const Shape *shape = &shapes[i];
        Image half = frame(shape->draw, (MvColor){255, 0, 0, 128});
        Image solid = frame(shape->draw, (MvColor){255, 0, 0, 255});
        Image almost = frame(shape->draw, (MvColor){255, 0, 0, 254});
        int count = uniform_pixels(half, (Color){128, 0, 0, 255}, shape->name);
        /* A fade must not change the covered pixels. */
        assert(uniform_pixels(solid, (Color){255, 0, 0, 255}, shape->name) == count);
        assert(uniform_pixels(almost, (Color){254, 0, 0, 255}, shape->name) == count);
        for (int p = 0; p < half.width * half.height; ++p) {
            int covered = ((Color *)half.data)[p].r > 0;
            assert((((Color *)solid.data)[p].r > 0) == covered);
            assert((((Color *)almost.data)[p].r > 0) == covered);
        }
        const int *in = shape->inside, *out = shape->outside;
        if ((in[0] >= 0 && !pixel(half, in[0], in[1]).r) || pixel(half, out[0], out[1]).r) {
            fprintf(stderr, "%s: wrong position\n", shape->name);
            assert(!"wrong geometry");
        }
        UnloadImage(half);
        UnloadImage(solid);
        UnloadImage(almost);
    }
}

static void
equal_paths(void)
{
    for (int i = 0; i < SHAPES; ++i) {
        use_stored = 0;
        Image direct = frame(shapes[i].draw, (MvColor){90, 200, 40, 128});
        use_stored = 1;
        expect_equal(frame(shapes[i].draw, (MvColor){90, 200, 40, 128}), direct, shapes[i].name);
        use_stored = 0;
    }
}

static void two_squares(MvColor c) { square_9(c); square_9(c); }
static void two_curves(MvColor c) { bezier_20(c); bezier_20(c); }
static void two_circles(MvColor c) { circle_7(c); circle_7(c); }

/* Separate commands still blend with each other. */
static void
independent_shapes(void)
{
    void (*const pairs[])(MvColor) = {two_squares, two_curves, two_circles};
    for (int i = 0; i < 3; ++i) {
        Image image = frame(pairs[i], (MvColor){255, 0, 0, 128});
        (void)uniform_pixels(image, (Color){192, 0, 0, 255}, "two equal shapes");
        UnloadImage(image);
    }
}

/* Process alpha, tint and blend modes also paint one layer. */
static void
process_styles(void)
{
    use_stored = 1;
    void (*const draws[])(MvColor) = {crossing_9, random_2, bezier_20, arc_thick, zigzag_12};
    const MvColor red = {255, 0, 0, 255};
    background = (MvColor){100, 100, 100, 255};
    for (int i = 0; i < 5; ++i) {
        assert(mv_process_set_alpha(ctx, process, 0.5) == MV_OK);
        Image image = frame(draws[i], red);
        (void)uniform_pixels(image, (Color){178, 50, 50, 255}, "process alpha");
        UnloadImage(image);
        assert(mv_process_set_alpha(ctx, process, 1) == MV_OK);
        assert(mv_process_set_blend(ctx, process, MV_BLEND_ADD) == MV_OK);
        image = frame(draws[i], (MvColor){50, 0, 0, 255});
        (void)uniform_pixels(image, (Color){150, 100, 100, 255}, "add");
        UnloadImage(image);
        assert(mv_process_set_blend(ctx, process, MV_BLEND_MULTIPLY) == MV_OK);
        image = frame(draws[i], (MvColor){128, 255, 255, 255});
        (void)uniform_pixels(image, (Color){50, 100, 100, 255}, "multiply");
        UnloadImage(image);
        assert(mv_process_set_blend(ctx, process, MV_BLEND_ALPHA) == MV_OK);
    }
    background = (MvColor){0, 0, 0, 255};
    use_stored = 0;
}

static MvImage *sprite;

static void
sprite_at(float x, float y)
{
    MvImageTransform transform = {.x = x, .y = y, .scale = 20};
    assert(mv_image_draw_region(sprite, (MvImageRegion){0, 0, 1, 1}, transform));
}

/* Objects under and over a see-through stroke. The stroke is a wide line. */
static void
ordered_scene(MvColor color)
{
    const MvColor green = {0, 255, 0, 255};
    const MvDrawPoint stroke[] = {{0, 100}, {199, 100}, {0, 100}, {199, 100}};
    assert(mv_window_draw_box(10, 80, 20, 40, 1, green));
    sprite_at(40, 90);
    mv_window_draw_text("MMMM", 65, 90, 20, green);
    assert(mv_window_draw_polyline(stroke, 4, 0, 41, color));
    assert(mv_window_draw_box(130, 80, 20, 40, 1, green));
    sprite_at(155, 90);
    mv_window_draw_text("M", 180, 90, 20, green);
}

static void
draw_order(void)
{
    const uint8_t blue[] = {0, 0, 255, 255};
    sprite = mv_image_from_rgba(1, 1, blue, sizeof(blue));
    assert(sprite);
    Image image = frame(ordered_scene, (MvColor){255, 0, 0, 128});
    assert(near_color(pixel(image, 20, 100), (Color){128, 127, 0, 255}));
    assert(near_color(pixel(image, 50, 100), (Color){128, 0, 127, 255}));
    assert(near_color(pixel(image, 35, 100), (Color){128, 0, 0, 255}));
    assert(near_color(pixel(image, 140, 100), (Color){0, 255, 0, 255}));
    assert(near_color(pixel(image, 165, 100), (Color){0, 0, 255, 255}));
    int under = 0, over = 0;
    for (int y = 90; y < 110; ++y) for (int x = 65; x < 200; ++x) {
        if (x >= 127 && x < 180) continue;
        Color c = pixel(image, x, y);
        if (x < 127) {
            assert(c.r >= 126); /* The stroke covers all of this text. */
            under += c.g > 100;
        } else {
            over += near_color(c, (Color){0, 255, 0, 255});
        }
    }
    assert(under > 50 && over > 10);
    UnloadImage(image);
    mv_image_destroy(sprite);
}

typedef struct {
    GLint integers[24];
    GLboolean flags[12]; /* 9 are used. The size leaves no padding to compare. */
    GLfloat clear[4];
    Matrix modelview, projection;
} RenderState;

static RenderState
render_state(void)
{
    RenderState state;
    memset(&state, 0, sizeof(state));
    const GLenum names[] = {GL_DEPTH_FUNC, GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB, GL_BLEND_SRC_ALPHA,
        GL_BLEND_DST_ALPHA, GL_BLEND_EQUATION_RGB, GL_CURRENT_PROGRAM, GL_FRAMEBUFFER_BINDING,
        GL_TEXTURE_BINDING_2D, GL_VERTEX_ARRAY_BINDING};
    mv_window_flush();
    for (int i = 0; i < 10; ++i) glGetIntegerv(names[i], &state.integers[i]);
    glGetIntegerv(GL_VIEWPORT, &state.integers[10]);
    glGetIntegerv(GL_SCISSOR_BOX, &state.integers[14]);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &state.flags[0]);
    glGetBooleanv(GL_COLOR_WRITEMASK, &state.flags[1]);
    state.flags[5] = glIsEnabled(GL_DEPTH_TEST);
    state.flags[6] = glIsEnabled(GL_BLEND);
    state.flags[7] = glIsEnabled(GL_CULL_FACE);
    state.flags[8] = glIsEnabled(GL_SCISSOR_TEST);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, state.clear);
    state.modelview = rlGetMatrixModelview();
    state.projection = rlGetMatrixProjection();
    return state;
}

static void
expect_restored_state(void)
{
    /* 30 long strokes also cause a depth clear. */
    for (int i = 0; i < 30; ++i) {
        RenderState before = render_state();
        random_2((MvColor){255, 0, 0, 10});
        RenderState after = render_state();
        assert(!memcmp(&before, &after, sizeof(before)));
    }
}

static void
restored_state(void)
{
    mv_window_begin(background);
    expect_restored_state();
    assert(mv_window_clip_begin(20, 30, 100, 90));
    expect_restored_state();
    assert(mv_window_scroll_begin(3.25f, -2.75f));
    expect_restored_state();
    assert(mv_window_scroll_end() && mv_window_clip_end());
    expect_restored_state();
    assert(glGetError() == GL_NO_ERROR);
    mv_window_end();
}

static void
late_strokes(MvColor color)
{
    square_9(color);
    bezier_10(color);
}

/* Use most depth steps, and then run out of them inside a small clip. The depth
 * clear must also cover the pixels outside the clip. Only a few strokes follow
 * the clear, so the late strokes are still behind any depth that stays. */
static void
clipped_clear(MvColor color)
{
    for (int i = 0; i < 20; ++i) random_2((MvColor){255, 0, 0, 10});
    assert(mv_window_clip_begin(80, 80, 30, 30));
    for (int i = 0; i < 8; ++i) random_2((MvColor){255, 0, 0, 10});
    assert(mv_window_clip_end());
    late_strokes(color);
}

static void
depth_clear(void)
{
    const MvColor green = {0, 255, 0, 128};
    Image alone = frame(late_strokes, green), after = frame(clipped_clear, green);
    int lost = 0;
    for (int i = 0; i < alone.width * alone.height; ++i)
        lost += ((Color *)alone.data)[i].g > 100 && ((Color *)after.data)[i].g < 100;
    if (lost) fprintf(stderr, "a depth clear inside a clip lost %d pixels\n", lost);
    assert(!lost);
    UnloadImage(alone);
    UnloadImage(after);
}

static Image
process_frame(void)
{
    mv_window_begin(background);
    assert(mv_window_draw_process_graphics(ctx));
    Image result = capture();
    mv_window_end();
    return result;
}

static void
expect_color(int x, int y, Color expected)
{
    Image image = process_frame();
    Color actual = pixel(image, x, y);
    if (!near_color(actual, expected)) {
        fprintf(stderr, "process pixel (%d, %d) is %u,%u,%u, expected %u,%u,%u\n", x, y,
                actual.r, actual.g, actual.b, expected.r, expected.g, expected.b);
        assert(!"wrong process pixel");
    }
    UnloadImage(image);
}

/* Old and new commands in the normal process pass. */
static void
process_scene(void)
{
    const Color black = {0, 0, 0, 255}, layer = {128, 0, 0, 255}, green = {0, 255, 0, 255};
    const MvColor red = {255, 0, 0, 128}, solid_green = {0, 255, 0, 255}, blue = {0, 0, 255, 255};
    assert(mv_process_draw_box(ctx, process, 60, 30, 10, 10, 1, solid_green) == MV_OK);
    assert(mv_process_draw_polyline(ctx, process, crossing, 4, 0, 9, red) == MV_OK);
    assert(mv_process_draw_circle(ctx, process, 160, 160, 6, 1, solid_green) == MV_OK);
    assert(mv_process_draw_polygon(ctx, process, concave, 5, 0, 3, red) == MV_OK);
    assert(mv_process_graphic_set(ctx, process, (MvGraphic){
        .shape = {.kind = MV_COLLISION_RECT, .width = 8, .height = 8}, .color = blue}) == MV_OK);
    assert(mv_process_set_position(ctx, process, 95, 95) == MV_OK);
    /* The line crosses itself at (95, 95), over the graph of the process. */
    expect_color(95, 95, (Color){128, 0, 127, 255});
    expect_color(102, 102, layer);
    expect_color(65, 35, green);
    expect_color(160, 160, green);
    expect_color(100, 20, layer);

    /* Another process: z order selects which one is on top. */
    MvProcessId id;
    MvProcessRef other;
    assert(mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &other) == MV_OK);
    assert(mv_process_draw_sector(ctx, other, 95, 95, 20, 0, 360, 1, 1, solid_green) == MV_OK);
    assert(mv_process_set_z(ctx, other, -1) == MV_OK);
    expect_color(102, 102, (Color){128, 127, 0, 255});
    assert(mv_process_set_z(ctx, other, 1) == MV_OK);
    expect_color(102, 102, green);

    /* Frozen keeps its commands, sleeping hides them, and an ended process has none. */
    assert(mv_process_signal(ctx, other.id, MV_SIGNAL_FREEZE, 0) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    expect_color(102, 102, green);
    assert(mv_process_signal(ctx, other.id, MV_SIGNAL_SLEEP, 0) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    expect_color(102, 102, layer);
    assert(mv_process_signal(ctx, other.id, MV_SIGNAL_WAKEUP, 0) == MV_OK);
    assert(mv_process_tick(ctx) == MV_OK);
    expect_color(102, 102, green);
    int killed;
    assert(mv_process_kill(ctx, other, &killed) == MV_OK && killed);
    assert(mv_process_tick(ctx) == MV_OK);
    expect_color(102, 102, layer);

    /* A camera at (10, 20) and a scroll of (5, 0) move all points together. */
    MvCameraRef camera;
    MvCamera value;
    assert(mv_camera_main(ctx, &camera) == MV_OK && mv_camera_get(ctx, camera, &value) == MV_OK);
    MvCamera moved = value;
    moved.x = 10;
    moved.y = 20;
    assert(mv_camera_put(ctx, camera, moved) == MV_OK);
    assert(mv_process_scroll_set(ctx, process, 5, 0) == MV_OK);
    expect_color(102 - 15, 102 - 20, layer);
    expect_color(160 - 15, 160 - 20, green);
    /* A region clips on the screen. */
    const MvCameraViewport region = {60, 60, 60, 60};
    assert(mv_process_region_set(ctx, process, &region) == MV_OK);
    expect_color(102 - 15, 102 - 20, layer);
    expect_color(160 - 15, 160 - 20, black);
    assert(mv_process_region_set(ctx, process, NULL) == MV_OK);
    assert(mv_process_scroll_set(ctx, process, 0, 0) == MV_OK);

    /* Camera scale applies before host scroll. The host clip stays fixed and
     * the complete caller render state survives the transformed process pass. */
    assert(mv_camera_set_zoom(&moved, 2));
    assert(mv_camera_put(ctx, camera, moved) == MV_OK);
    expect_color(184, 164, layer);
    mv_window_begin(background);
    assert(mv_window_clip_begin(170, 150, 30, 30));
    assert(mv_window_scroll_begin(5, 7));
    RenderState before = render_state();
    assert(mv_window_draw_process_graphics(ctx));
    RenderState after = render_state();
    assert(!memcmp(&before, &after, sizeof(before)));
    assert(mv_window_scroll_end() && mv_window_clip_end());
    Image scoped = capture();
    mv_window_end();
    assert(near_color(pixel(scoped, 179, 157), layer));
    assert(near_color(pixel(scoped, 169, 157), black));
    assert(near_color(pixel(scoped, 165, 143), black));
    UnloadImage(scoped);

    assert(mv_camera_put(ctx, camera, value) == MV_OK);
    assert(mv_process_graphic_clear(ctx, process) == MV_OK);
    assert(mv_process_draw_clear(ctx, process) == MV_OK);
}

static void
direct_failures(void)
{
    const MvColor red = {255, 0, 0, 255};
    const MvDrawPoint bow_tie[] = {{0, 0}, {9, 9}, {9, 0}, {0, 9}};
    for (int active = 0; active < 2; ++active) {
        if (active) mv_window_begin(background);
        assert(mv_window_draw_point(1, 1, red) == active);
        assert(mv_window_draw_line(0, 0, 9, 9, 1, red) == active);
        assert(mv_window_draw_rect(0, 0, 9, 9, 3, 1, 1, red) == active);
        assert(mv_window_draw_circle_styled(9, 9, 5, 0, 2, red) == active);
        assert(mv_window_draw_triangle(0, 0, 9, 0, 0, 9, 1, 1, red) == active);
        assert(mv_window_draw_ellipse(9, 9, 5, 3, 0, 1, 1, red) == active);
        assert(mv_window_draw_polygon(bow_tie, 3, 1, 1, red) == active);
        assert(mv_window_draw_polyline(bow_tie, 4, 0, 1, red) == active);
        assert(mv_window_draw_arc(9, 9, 5, 0, 0, 1, red) == active);
        assert(mv_window_draw_sector(9, 9, 5, 0, 90, 1, 1, red) == active);
        assert(mv_window_draw_bezier(bow_tie, 4, 1, red) == active);
        assert(!mv_window_draw_polygon(bow_tie, 4, 1, 1, red));
        assert(!mv_window_draw_polyline(NULL, 2, 0, 1, red));
        assert(!mv_window_draw_line(0, 0, 9, 9, 0, red));
        assert(!mv_window_draw_arc(9, 9, 5, 0, 361, 1, red));
        if (active) mv_window_end();
    }
}

int
main(void)
{
    /* A fixed sequence gives a line that crosses itself many times. */
    unsigned seed = 1;
    for (int i = 0; i < MV_DRAW_MAX_POINTS * 2; ++i) {
        seed = seed * 1103515245u + 12345u;
        int value = (int)((seed >> 16) % 180) + 10;
        if (i % 2) random_points[i / 2].y = value;
        else random_points[i / 2].x = value;
    }
    ctx = mv_context_create(60, 4);
    MvProcessId id;
    assert(ctx && mv_process_spawn(ctx, 0, 0, idle, NULL, NULL, &id) == MV_OK);
    assert(mv_process_ref_create(ctx, id, &process) == MV_OK);
    const MvWindowOptions window = {.width = SIDE, .height = SIDE, .title = "Vector drawing"};
    const MvGameResolution game = {.width = SIDE, .height = SIDE};
    for (canvas = 0; canvas < 2; ++canvas) {
        assert(mv_window_open_game(&window, canvas ? &game : NULL));
        original_shapes();
        uniform_shapes();
        equal_paths();
        independent_shapes();
        process_styles();
        draw_order();
        restored_state();
        depth_clear();
        process_scene();
        direct_failures();
        mv_window_close();
    }
    mv_context_destroy(ctx);
    return 0;
}
