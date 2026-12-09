/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_CONTEXT_INTERNAL_H
#define MALVADO_CONTEXT_INTERNAL_H
#include "malvado/malvado.h"

#ifndef MALVADO_GAME_INFO_FIELD_MAX
#define MALVADO_GAME_INFO_FIELD_MAX 4096u
#endif
#ifndef MALVADO_GAME_INFO_PACKET_MAX
#define MALVADO_GAME_INFO_PACKET_MAX 16384u
#endif

/* Shared with native startup decoders: validate one length-delimited UTF-8
 * field and reject Unicode Cc characters (U+0000..001F and U+007F..009F). */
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

static inline int
malvado_game_info_validate(const MvGameInfo *info, size_t lengths[3])
{
    const char *fields[3] = {info ? info->name : NULL,
                             info ? info->version : NULL,
                             info ? info->id : NULL};
    size_t total = 0;
    for (size_t i = 0; i < 3; ++i) {
        lengths[i] = 0;
        if (!fields[i]) continue;
        while (lengths[i] <= MALVADO_GAME_INFO_FIELD_MAX && fields[i][lengths[i]])
            ++lengths[i];
        if (!malvado_game_info_text_valid(fields[i], lengths[i])) return 0;
        total += lengths[i];
    }
    /* Each UTF-8 byte is represented by two bytes in the launcher packet. */
    return total <= MALVADO_GAME_INFO_PACKET_MAX / 2;
}

typedef struct MvContextComposition MvContextComposition;

typedef struct {
    /* After mailbox cleanup, before the user destructor (also on shutdown). */
    void (*retire_early)(MvContextComposition *, MvContext *, MvProcessId);
    /* After owned resources on tick retirement; shutdown uses teardown instead. */
    void (*retire_late)(MvContextComposition *, MvProcessId);
    /* After compaction, while the scheduler is busy. Non-OK overrides the step result. */
    MvResult (*end_tick)(MvContextComposition *, MvContext *, uint64_t tick);
    /* After all user destructors and generic resource cleanup. Releases composition. */
    void (*teardown)(MvContextComposition *);
    /* Optional presentation gauge. Returns 1 when the scope is available. */
    int (*retained_commands)(MvContext *, uint64_t *);
} MvContextLifecycle;

/* Hooks may be NULL or omitted. The table must outlive the context. On failure
 * the caller still owns composition; on success teardown is responsible for it. */
MvContext *malvado_context_create(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvContextLifecycle *lifecycle, MvContextComposition *composition);
MvContext *malvado_context_create_with_game_info(double ticks_per_second, unsigned max_steps,
    const char *directory, const MvGameInfo *game_info,
    const MvContextLifecycle *lifecycle, MvContextComposition *composition);
int malvado_game_info_from_environment(MvGameInfo *info, char **storage);
MvContextComposition *malvado_context_composition(MvContext *ctx);
int malvado_diagnostic_callback_process(MvContext *ctx, MvProcessId *process);
int malvado_context_diagnostic_level(const MvContext *ctx);
MvResult malvado_context_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level);
int malvado_monotonic_time_ms(uint64_t *milliseconds);
typedef void (*MvDiagnosticSink)(const char *record, size_t length, void *user);
void malvado_diagnostic_backend_emit(MvDiagnosticLevel level,
    const void *bytes, size_t length, MvDiagnosticSink sink, void *user);
int malvado_context_retained_commands(MvContext *ctx, uint64_t *out);
#endif
