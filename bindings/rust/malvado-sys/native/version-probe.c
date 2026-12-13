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
#include "malvado/malvado.h"
#include "malvado/color.h"
#include "malvado/palette.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    MvColor color;
    MvPalette *palette = NULL;
    if (mv_abi_version() != EXPECTED_ABI_VERSION) {
        fputs("incompatible Malvado native ABI revision\n", stderr);
        return 1;
    }
    if (strcmp(mv_version_string(), EXPECTED_VERSION)) {
        fputs("incompatible Malvado native release\n", stderr);
        return 1;
    }
    if (mv_color_rgb(1, 2, 3, &color) != MV_OK || color.r != 1 ||
        color.g != 2 || color.b != 3 || color.a != 255 ||
        mv_palette_create(&color, 1, &palette) != MV_OK ||
        mv_palette_release(palette) != MV_OK) {
        fputs("installed Malvado color/palette symbols are unavailable\n", stderr);
        return 1;
    }
    return 0;
}
