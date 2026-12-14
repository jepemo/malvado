/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/color.h"
#include <math.h>
#include <stdint.h>

static unsigned char
byte_round(double value)
{
    double whole = floor(value);
    double fraction = value - whole;
    return (unsigned char)(whole + (fraction >= 0.5));
}

static int
valid_unit(double value)
{
    return isfinite(value) && value >= 0.0 && value <= 1.0;
}

static double
wrap_hue(double hue)
{
    double wrapped = fmod(hue, 360.0);
    return wrapped < 0.0 ? wrapped + 360.0 : wrapped;
}

MvResult
mv_color_rgb(uint32_t red, uint32_t green, uint32_t blue, MvColor *out)
{
    return mv_color_rgba(red, green, blue, 255, out);
}

MvResult
mv_color_rgba(uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha, MvColor *out)
{
    if (!out || red > 255 || green > 255 || blue > 255 || alpha > 255) {
        return MV_INVALID_ARGUMENT;
    }
    *out = (MvColor){(unsigned char)red, (unsigned char)green,
                     (unsigned char)blue, (unsigned char)alpha};
    return MV_OK;
}

static void
hsv_rgb(double hue, double saturation, double value, unsigned char alpha, MvColor *out)
{
    double chroma = value * saturation;
    double x = chroma * (1.0 - fabs(fmod(hue / 60.0, 2.0) - 1.0));
    double offset = value - chroma;
    double red = 0.0;
    double green = 0.0;
    double blue = 0.0;
    if (hue < 60.0) { red = chroma; green = x; }
    else if (hue < 120.0) { red = x; green = chroma; }
    else if (hue < 180.0) { green = chroma; blue = x; }
    else if (hue < 240.0) { green = x; blue = chroma; }
    else if (hue < 300.0) { red = x; blue = chroma; }
    else { red = chroma; blue = x; }
    *out = (MvColor){byte_round((red + offset) * 255),
                     byte_round((green + offset) * 255),
                     byte_round((blue + offset) * 255), alpha};
}

MvResult
mv_color_hsv(double hue, double saturation, double value, uint32_t alpha, MvColor *out)
{
    if (!out || !isfinite(hue) || !valid_unit(saturation) ||
        !valid_unit(value) || alpha > 255) {
        return MV_INVALID_ARGUMENT;
    }
    MvColor color;
    hsv_rgb(wrap_hue(hue), saturation, value, (unsigned char)alpha, &color);
    *out = color;
    return MV_OK;
}

MvResult
mv_color_hsl(double hue, double saturation, double lightness, uint32_t alpha, MvColor *out)
{
    if (!out || !isfinite(hue) || !valid_unit(saturation) ||
        !valid_unit(lightness) || alpha > 255) {
        return MV_INVALID_ARGUMENT;
    }
    double value = lightness + saturation * fmin(lightness, 1.0 - lightness);
    double value_saturation = value == 0.0 ? 0.0 : 2.0 * (1.0 - lightness / value);
    MvColor color;
    hsv_rgb(wrap_hue(hue), value_saturation, value, (unsigned char)alpha, &color);
    *out = color;
    return MV_OK;
}

static MvResult
to_hsv(MvColor color, double *hue, double *saturation, double *value,
       unsigned char *alpha, int hsl)
{
    if (!hue || !saturation || !value || !alpha ||
        (void *)hue == (void *)saturation || (void *)hue == (void *)value ||
        (void *)hue == (void *)alpha || (void *)saturation == (void *)value ||
        (void *)saturation == (void *)alpha || (void *)value == (void *)alpha) {
        return MV_INVALID_ARGUMENT;
    }
    double red = color.r / 255.0;
    double green = color.g / 255.0;
    double blue = color.b / 255.0;
    double maximum = fmax(red, fmax(green, blue));
    double minimum = fmin(red, fmin(green, blue));
    double delta = maximum - minimum;
    double out_hue = 0.0;
    double out_saturation = 0.0;
    double out_value = maximum;
    if (delta != 0.0) {
        if (maximum == red) out_hue = 60.0 * fmod((green - blue) / delta, 6.0);
        else if (maximum == green) out_hue = 60.0 * ((blue - red) / delta + 2.0);
        else out_hue = 60.0 * ((red - green) / delta + 4.0);
        if (out_hue < 0.0) out_hue += 360.0;
        if (out_hue >= 360.0) out_hue = 0.0;
    }
    if (hsl) {
        out_value = (maximum + minimum) / 2.0;
        out_saturation = delta == 0.0 ? 0.0 :
            delta / (maximum + minimum <= 1.0 ? maximum + minimum : 2.0 - maximum - minimum);
    } else {
        out_saturation = maximum == 0.0 ? 0.0 : delta / maximum;
    }
    *hue = out_hue;
    *saturation = out_saturation;
    *value = out_value;
    *alpha = color.a;
    return MV_OK;
}

MvResult
mv_color_to_hsv(MvColor color, double *hue, double *saturation, double *value, unsigned char *alpha)
{
    return to_hsv(color, hue, saturation, value, alpha, 0);
}

MvResult
mv_color_to_hsl(MvColor color, double *hue, double *saturation, double *lightness, unsigned char *alpha)
{
    return to_hsv(color, hue, saturation, lightness, alpha, 1);
}

MvResult
mv_color_from_hex(const char *text, size_t length, MvColor *out)
{
    if (!text || !out || (length != 7 && length != 9) || text[0] != '#') {
        return MV_INVALID_ARGUMENT;
    }
    unsigned char channels[4] = {0, 0, 0, 255};
    for (size_t i = 1; i < length; i += 2) {
        int digits[2];
        for (int j = 0; j < 2; ++j) {
            unsigned char character = (unsigned char)text[i + (size_t)j];
            if (character >= '0' && character <= '9') digits[j] = character - '0';
            else if (character >= 'A' && character <= 'F') digits[j] = character - 'A' + 10;
            else if (character >= 'a' && character <= 'f') digits[j] = character - 'a' + 10;
            else return MV_INVALID_ARGUMENT;
        }
        channels[(i - 1) / 2] = (unsigned char)(digits[0] * 16 + digits[1]);
    }
    *out = (MvColor){channels[0], channels[1], channels[2], channels[3]};
    return MV_OK;
}

MvResult
mv_color_to_hex(MvColor color, char *out, size_t capacity)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t length = color.a == 255 ? 7 : 9;
    if (!out) return MV_INVALID_ARGUMENT;
    if (capacity < length + 1) return MV_BUFFER_TOO_SMALL;
    unsigned char channels[] = {color.r, color.g, color.b, color.a};
    out[0] = '#';
    size_t position = 1;
    for (size_t i = 0; i < (length == 7 ? 3u : 4u); ++i) {
        out[position++] = hex[channels[i] >> 4];
        out[position++] = hex[channels[i] & 15];
    }
    out[position] = '\0';
    return MV_OK;
}

static MvResult
blend(MvColor from, MvColor to, double amount, MvColor *out)
{
    if (!out || !isfinite(amount) || amount < 0.0 || amount > 1.0) {
        return MV_INVALID_ARGUMENT;
    }
    MvColor result = {
        byte_round(from.r + (to.r - from.r) * amount),
        byte_round(from.g + (to.g - from.g) * amount),
        byte_round(from.b + (to.b - from.b) * amount),
        byte_round(from.a + (to.a - from.a) * amount),
    };
    *out = result;
    return MV_OK;
}

MvResult
mv_color_lerp(MvColor from, MvColor to, double amount, MvColor *out)
{
    return blend(from, to, amount, out);
}

MvResult
mv_color_lighten(MvColor color, double amount, MvColor *out)
{
    return blend(color, (MvColor){255, 255, 255, color.a}, amount, out);
}

MvResult
mv_color_darken(MvColor color, double amount, MvColor *out)
{
    return blend(color, (MvColor){0, 0, 0, color.a}, amount, out);
}

MvColor
mv_color_grayscale(MvColor color)
{
    unsigned char gray = byte_round((2126.0 * color.r + 7152.0 * color.g +
                                     722.0 * color.b) / 10000.0);
    return (MvColor){gray, gray, gray, color.a};
}

MvResult
mv_color_with_alpha(MvColor color, uint32_t alpha, MvColor *out)
{
    if (!out || alpha > 255) return MV_INVALID_ARGUMENT;
    color.a = (unsigned char)alpha;
    *out = color;
    return MV_OK;
}
