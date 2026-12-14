/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | (_| | |_| |
 * |_||_||_||\_||_| \_/ \_||_|\____|\___/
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
#include <stddef.h>
#include <stdlib.h>
#include "malvado/palette.h"

static int fail_allocation;
static size_t releases;

void *test_palette_malloc(size_t size)
{
    return fail_allocation ? NULL : malloc(size);
}

void test_palette_free(void *pointer)
{
    if (pointer) ++releases;
    free(pointer);
}

int main(void)
{
    MvColor colors[] = {{1, 2, 3, 4}};
    MvPalette *palette = NULL, *clone = NULL;

    fail_allocation = 1;
    assert(mv_palette_create(colors, 1, &palette) == MV_OUT_OF_MEMORY);
    assert(palette == NULL && releases == 0);

    fail_allocation = 0;
    assert(mv_palette_create(colors, 1, &palette) == MV_OK);
    fail_allocation = 1;
    assert(mv_palette_clone(palette, &clone) == MV_OUT_OF_MEMORY);
    assert(clone == NULL && releases == 0);
    fail_allocation = 0;
    assert(mv_palette_clone(palette, &clone) == MV_OK);
    assert(mv_palette_release(palette) == MV_OK && releases == 1);
    assert(mv_palette_release(clone) == MV_OK && releases == 2);
    return 0;
}
