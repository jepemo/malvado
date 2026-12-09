/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \\
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_|\_\___|\_| \_/\__,_|\__,_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#ifndef MALVADO_GAME_INFO_PACKET_H
#define MALVADO_GAME_INFO_PACKET_H

#include <stdint.h>
#include <string.h>

#ifndef MALVADO_GAME_INFO_FIELD_MAX
#define MALVADO_GAME_INFO_FIELD_MAX 4096u
#endif
#ifndef MALVADO_GAME_INFO_PACKET_MAX
#define MALVADO_GAME_INFO_PACKET_MAX 16384u
#endif

typedef struct {
    const char *name;
    const char *version;
    const char *id;
} MalvadoDecodedGameInfo;

static inline int
malvado_packet_text_valid(const char *text, size_t length)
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
        if (codepoint <= 0x1f || (codepoint >= 0x7f && codepoint <= 0x9f)) return 0;
    }
    return 1;
}

/* Decode the private native metadata packet into caller-owned storage.
 * The input is length-delimited. Output pointers refer to storage. */
static inline int
malvado_game_info_packet_decode(const char *packet, size_t packet_length,
                                MalvadoDecodedGameInfo *info, char *storage,
                                size_t storage_capacity)
{
    if (!packet || !info || !storage || packet_length < 2 ||
        packet_length > MALVADO_GAME_INFO_PACKET_MAX ||
        packet[0] != 'v' || packet[1] != '1' ||
        (packet_length > 2 && packet[2] != ';') ||
        (packet_length > 2 && packet[packet_length - 1] == ';')) return 0;
    info->name = info->version = info->id = NULL;
    if (packet_length == 2) return 1;

    size_t cursor = 3, used = 0, decoded_total = 0;
    unsigned seen = 0;
    const char **targets[3] = {&info->name, &info->version, &info->id};
    while (cursor < packet_length) {
        size_t end = cursor;
        while (end < packet_length && packet[end] != ';') ++end;
        if (end == cursor || end == packet_length - 1) return 0;
        if (end - cursor < 4 || packet[cursor + 1] != '=') return 0;
        unsigned index = packet[cursor] == 'n' ? 0u :
                         packet[cursor] == 'v' ? 1u :
                         packet[cursor] == 'i' ? 2u : 3u;
        if (index > 2 || (seen & (1u << index))) return 0;
        seen |= 1u << index;
        size_t hex_length = end - cursor - 2;
        if (!hex_length || (hex_length & 1) || hex_length > MALVADO_GAME_INFO_FIELD_MAX * 2)
            return 0;
        size_t decoded_length = hex_length / 2;
        if (decoded_length > MALVADO_GAME_INFO_FIELD_MAX ||
            decoded_total + decoded_length > MALVADO_GAME_INFO_PACKET_MAX / 2 ||
            used + decoded_length + 1 > storage_capacity) return 0;
        char *destination = storage + used;
        for (size_t i = 0; i < hex_length; i += 2) {
            char high = packet[cursor + 2 + i], low = packet[cursor + 3 + i];
            int a = high >= '0' && high <= '9' ? high - '0' :
                    high >= 'a' && high <= 'f' ? high - 'a' + 10 : -1;
            int b = low >= '0' && low <= '9' ? low - '0' :
                    low >= 'a' && low <= 'f' ? low - 'a' + 10 : -1;
            if (a < 0 || b < 0) return 0;
            destination[i / 2] = (char)((a << 4) | b);
        }
        if (!malvado_packet_text_valid(destination, decoded_length)) return 0;
        destination[decoded_length] = '\0';
        *targets[index] = destination;
        used += decoded_length + 1;
        decoded_total += decoded_length;
        cursor = end + 1;
    }
    return 1;
}

#endif
