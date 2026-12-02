/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ _ \
 * | || || ( ( | | | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#else
#include <windows.h>
#endif
#include "context_internal.h"
#include "process_manager.h"
#include <stdio.h>
#include <string.h>

enum { MAX_INPUT = 4096, RECORD_CAPACITY = MAX_INPUT * 4 + 512 };
static const char *const level_names[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "OFF"};
static const char *const origin_names[] = {"host", "game.lua", "game.rust", "binding", "engine", "backend"};

int
malvado_monotonic_time_ms(uint64_t *milliseconds)
{
    if (!milliseconds) return 0;
#ifdef _WIN32
    LARGE_INTEGER counter, frequency;
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&counter) || counter.QuadPart < 0) return 0;
    uint64_t ticks = (uint64_t)counter.QuadPart;
    uint64_t rate = (uint64_t)frequency.QuadPart;
    uint64_t whole = ticks / rate;
    if (whole > UINT64_MAX / 1000) return 0;
    *milliseconds = whole * 1000 +
        (uint64_t)(((long double)(ticks % rate) * 1000.0L) / rate);
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0 || value.tv_sec < 0 ||
        (uint64_t)value.tv_sec > UINT64_MAX / 1000) return 0;
    uint64_t base = (uint64_t)value.tv_sec * 1000;
    uint64_t fraction = (uint64_t)value.tv_nsec / 1000000;
    if (UINT64_MAX - base < fraction) return 0;
    *milliseconds = base + fraction;
#endif
    return 1;
}

MvResult
mv_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level)
{
    if (!ctx || level < MV_DIAG_TRACE || level > MV_DIAG_OFF) return MV_INVALID_ARGUMENT;
    return malvado_context_diagnostic_set_level(ctx, level);
}

MvResult
mv_diagnostic_get_level(MvContext *ctx, MvDiagnosticLevel *out)
{
    if (!ctx || !out) return MV_INVALID_ARGUMENT;
    if (malvado_process_is_closing(ctx)) return MV_BUSY;
    *out = (MvDiagnosticLevel)malvado_context_diagnostic_level(ctx);
    return MV_OK;
}

MvResult
mv_diagnostic_log(MvContext *ctx, MvDiagnosticLevel level,
                  MvDiagnosticOrigin origin, const void *bytes, size_t length)
{
    if (level < MV_DIAG_TRACE || level >= MV_DIAG_OFF ||
        origin < MV_DIAG_ORIGIN_HOST || origin > MV_DIAG_ORIGIN_BACKEND ||
        (length && !bytes)) return MV_INVALID_ARGUMENT;
    if (ctx && malvado_process_is_closing(ctx)) return MV_BUSY;
    int threshold = malvado_context_diagnostic_level(ctx);
    if ((int)level < threshold || threshold == MV_DIAG_OFF) return MV_OK;

    int truncated = length > MAX_INPUT;
    if (truncated) length = MAX_INPUT;
    char record[RECORD_CAPACITY];
    int prefix = snprintf(record, sizeof(record), "[malvado][%s][%s]",
                          level_names[level], origin_names[origin]);
    size_t used = prefix > 0 && (size_t)prefix < sizeof(record) ? (size_t)prefix : 0;
    uint64_t milliseconds;
    if (malvado_monotonic_time_ms(&milliseconds) && used < sizeof(record)) {
        int count = snprintf(record + used, sizeof(record) - used, "[ms=%llu]",
                             (unsigned long long)milliseconds);
        if (count > 0 && (size_t)count < sizeof(record) - used) used += (size_t)count;
    }
    if (ctx && used < sizeof(record)) {
        MvRuntimeId runtime;
        if (mv_context_runtime_id(ctx, &runtime) == MV_OK) {
            int count = snprintf(record + used, sizeof(record) - used,
                "[ctx=%016llx%016llx:%llu][tick=%llu]",
                (unsigned long long)runtime.high, (unsigned long long)runtime.low,
                (unsigned long long)runtime.sequence,
                (unsigned long long)malvado_process_ticks(ctx));
            if (count > 0 && (size_t)count < sizeof(record) - used) used += (size_t)count;
        }
        MvProcessId process;
        if (malvado_diagnostic_callback_process(ctx, &process) && used < sizeof(record)) {
            int count = snprintf(record + used, sizeof(record) - used, "[process=%llu]",
                                 (unsigned long long)process);
            if (count > 0 && (size_t)count < sizeof(record) - used) used += (size_t)count;
        }
    }
    if (used < sizeof(record)) record[used++] = ' ';
    const unsigned char *data = bytes;
    for (size_t i = 0; i < length && used + 4 < sizeof(record); ++i) {
        unsigned char byte = data[i];
        if (byte >= 0x20 && byte <= 0x7e && byte != '\\') {
            record[used++] = (char)byte;
        } else {
            static const char hex[] = "0123456789ABCDEF";
            record[used++] = '\\'; record[used++] = 'x';
            record[used++] = hex[byte >> 4]; record[used++] = hex[byte & 15];
        }
    }
    if (truncated && used + 12 < sizeof(record)) {
        memcpy(record + used, "\\x2E\\x2E\\x2E", 12);
        used += 12;
    }
    if (used < sizeof(record)) record[used++] = '\n';
    (void)fwrite(record, 1, used, stderr);
    return MV_OK;
}
