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

#ifndef MALVADO_COLOR_H
#define MALVADO_COLOR_H
#include "malvado/malvado.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Channels are bytes in the existing MvColor layout. Constructors reject
 * channels above 255. Conversion output pointers must be distinct. All errors
 * preserve outputs. HSV/HSL hue is in degrees and wraps to [0,360); saturation,
 * value and lightness are in [0,1]. Quantization uses nearest byte, ties upward. */
MvResult mv_color_rgb(uint32_t r, uint32_t g, uint32_t b, MvColor *out);
MvResult mv_color_rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a, MvColor *out);
MvResult mv_color_hsv(double hue, double saturation, double value, uint32_t alpha, MvColor *out);
MvResult mv_color_hsl(double hue, double saturation, double lightness, uint32_t alpha, MvColor *out);
MvResult mv_color_to_hsv(MvColor color, double *hue, double *saturation, double *value, unsigned char *alpha);
MvResult mv_color_to_hsl(MvColor color, double *hue, double *saturation, double *lightness, unsigned char *alpha);
/* Hex input is exactly #RRGGBB or #RRGGBBAA, ASCII only, with no embedded NUL.
 * Output is uppercase, drops alpha when it is 255, and requires capacity for
 * the full string and NUL. NULL/short output returns MV_BUFFER_TOO_SMALL or
 * MV_INVALID_ARGUMENT without writing. */
MvResult mv_color_from_hex(const char *text, size_t length, MvColor *out);
MvResult mv_color_to_hex(MvColor color, char *out, size_t capacity);
MvResult mv_color_lerp(MvColor from, MvColor to, double amount, MvColor *out);
MvResult mv_color_lighten(MvColor color, double amount, MvColor *out);
MvResult mv_color_darken(MvColor color, double amount, MvColor *out);
MvColor mv_color_grayscale(MvColor color);
MvResult mv_color_with_alpha(MvColor color, uint32_t alpha, MvColor *out);
#ifdef __cplusplus
}
#endif
#endif
