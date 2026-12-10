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
#include <stdio.h>
#include <string.h>

int main(void)
{
    if (mv_abi_version() != EXPECTED_ABI_VERSION) {
        fputs("incompatible Malvado native ABI revision\n", stderr);
        return 1;
    }
    if (strcmp(mv_version_string(), EXPECTED_VERSION)) {
        fputs("incompatible Malvado native release\n", stderr);
        return 1;
    }
    return 0;
}
