/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_GAME_INFO_TEXT_H
#define MALVADO_GAME_INFO_TEXT_H

#include <stddef.h>
#include <stdint.h>

#ifndef MALVADO_GAME_INFO_FIELD_MAX
#define MALVADO_GAME_INFO_FIELD_MAX 4096u
#endif

/* Validate one length-delimited UTF-8 field and reject Unicode Cc characters
 * (U+0000..001F and U+007F..009F). */
static inline int
malvado_game_info_text_valid(const char *text, size_t length)
{
    if (!text || !length || length > MALVADO_GAME_INFO_FIELD_MAX) return 0;
    size_t i = 0;
    while (i < length) {
        unsigned char first = (unsigned char)text[i++];
        uint32_t codepoint;
        unsigned remaining;
        if (first < 0x80) {
            codepoint = first;
            remaining = 0;
        } else if (first >= 0xc2 && first <= 0xdf) {
            codepoint = first & 0x1f;
            remaining = 1;
        } else if (first >= 0xe0 && first <= 0xef) {
            codepoint = first & 0x0f;
            remaining = 2;
        } else if (first >= 0xf0 && first <= 0xf4) {
            codepoint = first & 0x07;
            remaining = 3;
        } else {
            return 0;
        }
        if (length - i < remaining) return 0;
        for (unsigned j = 0; j < remaining; ++j) {
            unsigned char next = (unsigned char)text[i++];
            if ((next & 0xc0) != 0x80) return 0;
            if (j == 0 && ((first == 0xe0 && next < 0xa0) ||
                           (first == 0xed && next >= 0xa0) ||
                           (first == 0xf0 && next < 0x90) ||
                           (first == 0xf4 && next >= 0x90))) return 0;
            codepoint = (codepoint << 6) | (next & 0x3f);
        }
        if (codepoint <= 0x1f || (codepoint >= 0x7f && codepoint <= 0x9f))
            return 0;
    }
    return 1;
}

#endif
