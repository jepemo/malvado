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

/* Private retained-window host for the installed graphical watch companion. */
#include "runner/watch_host.h"
#include "runner/runtime.h"
#include "platform/render_internal.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

/* The supervisor and host exchange bounded records, never stdio or signals.
 * H/A: connected/authorized after containment; R: request/acknowledge retirement;
 * C: teardown and containment are complete; S/B: ready with fresh arguments;
 * G: execute that ready generation. No Lua runs before A or G. */
#define WATCH_ARG_LIMIT 1024u
#define WATCH_ARGS_BYTES (16u * 1024u * 1024u)
#define WATCH_START_TIMEOUT_MS 5000u
#define WATCH_PATH_BYTES 4096u

static int reload_requested;
static char *watch_asset_root;
static int transport_failed;
static int retained_before_close;

#ifdef _WIN32
static HANDLE channel;

static uint64_t
watch_milliseconds(void)
{
    return GetTickCount64();
}

static int
watch_wait_readable(uint32_t timeout_ms)
{
    uint64_t deadline = watch_milliseconds() + timeout_ms;
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(channel, NULL, 0, NULL, &available, NULL)) {
            transport_failed = 1;
            return 1;
        }
        if (available) return 1;
        uint64_t now = watch_milliseconds();
        if (now >= deadline) return 0;
        DWORD slice = (DWORD)((deadline - now) > 20 ? 20 : deadline - now);
        Sleep(slice);
    }
}

static int
watch_write(const void *data, size_t length)
{
    const unsigned char *cursor = data;
    while (length) {
        DWORD written = 0;
        DWORD chunk = length > 0x40000000u ? 0x40000000u : (DWORD)length;
        if (!WriteFile(channel, cursor, chunk, &written, NULL) || !written) return 0;
        cursor += written;
        length -= written;
    }
    return 1;
}

static int
watch_read_exact(void *data, size_t length)
{
    unsigned char *cursor = data;
    uint64_t deadline = watch_milliseconds() + WATCH_START_TIMEOUT_MS;
    while (length) {
        uint64_t now = watch_milliseconds();
        if (now >= deadline || !watch_wait_readable((DWORD)(deadline - now))) return 0;
        DWORD read = 0;
        DWORD chunk = length > 0x40000000u ? 0x40000000u : (DWORD)length;
        if (!ReadFile(channel, cursor, chunk, &read, NULL) || !read) return 0;
        cursor += read;
        length -= read;
    }
    return 1;
}

static int
watch_connect(const char *name)
{
    wchar_t path[512];
    size_t length = strlen(name);
    if (length >= sizeof(path) / sizeof(path[0])) return 0;
    for (size_t i = 0; i <= length; ++i) {
        unsigned char byte = (unsigned char)name[i];
        if (byte >= 0x80) return 0;
        path[i] = (wchar_t)byte;
    }
    uint64_t deadline = watch_milliseconds() + WATCH_START_TIMEOUT_MS;
    for (;;) {
        channel = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (channel != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_PIPE_BUSY || watch_milliseconds() >= deadline ||
            !WaitNamedPipeW(path, 20)) return 0;
    }
    /* No control handle is inheritable by Lua-launched descendants. */
    return SetHandleInformation(channel, HANDLE_FLAG_INHERIT, 0) != 0;
}

static void
watch_close(void)
{
    if (channel && channel != INVALID_HANDLE_VALUE) CloseHandle(channel);
    channel = NULL;
}

static int
watch_shelter(void)
{
    /* The Windows supervisor retains this host in its Job and selectively
     * removes other members before it acknowledges the next generation. */
    return 1;
}

static int
watch_new_generation(void)
{
    return 1;
}
#else
static int request_fd = -1, reply_fd = -1;
static pid_t shelter_group = -1;

static int
watch_wait_readable(uint32_t timeout_ms)
{
    struct pollfd descriptor = {request_fd, POLLIN, 0};
    int result;
    do {
        result = poll(&descriptor, 1, (int)timeout_ms);
    } while (result < 0 && errno == EINTR);
    return result == 1 && (descriptor.revents & (POLLIN | POLLHUP | POLLERR));
}

static int
watch_write(const void *data, size_t length)
{
    const unsigned char *cursor = data;
    while (length) {
        ssize_t written = write(reply_fd, cursor, length);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return 0;
        cursor += (size_t)written;
        length -= (size_t)written;
    }
    return 1;
}

static int
watch_read_exact(void *data, size_t length)
{
    unsigned char *cursor = data;
    while (length) {
        if (!watch_wait_readable(WATCH_START_TIMEOUT_MS)) return 0;
        ssize_t count = read(request_fd, cursor, length);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return 0;
        cursor += (size_t)count;
        length -= (size_t)count;
    }
    return 1;
}

static int
watch_connect(const char *name)
{
    char *end = NULL;
    errno = 0;
    long request = strtol(name, &end, 10);
    if (errno || end == name || *end != ',' || request < 0 || request > INT32_MAX) return 0;
    const char *reply_text = end + 1;
    errno = 0;
    long reply = strtol(reply_text, &end, 10);
    if (errno || end == reply_text || *end || reply < 0 || reply > INT32_MAX) return 0;
    request_fd = (int)request;
    reply_fd = (int)reply;
    shelter_group = getpgid(getppid());
    if (shelter_group < 0) return 0;
    /* Keep the private endpoints in this host, never in game descendants. */
    return fcntl(request_fd, F_SETFD, FD_CLOEXEC) == 0 &&
           fcntl(reply_fd, F_SETFD, FD_CLOEXEC) == 0;
}

static void
watch_close(void)
{
    if (request_fd >= 0) close(request_fd);
    if (reply_fd >= 0) close(reply_fd);
    request_fd = reply_fd = -1;
}

static int
watch_shelter(void)
{
    /* The live host PID reserves the retired PGID until group signaling ends. */
    return setpgid(0, shelter_group) == 0;
}

static int
watch_new_generation(void)
{
    return setpgid(0, 0) == 0;
}
#endif

static int
watch_expect(unsigned char expected)
{
    unsigned char actual;
    return watch_read_exact(&actual, 1) && actual == expected;
}

static int watch_u32(uint32_t *value);

static int
watch_path_separator(char byte)
{
#ifdef _WIN32
    return byte == '/' || byte == '\\';
#else
    return byte == '/';
#endif
}

static int
watch_relative_image(char **out)
{
    uint32_t length;
    if (!watch_u32(&length) || !length || length > WATCH_PATH_BYTES || !watch_asset_root)
        return 0;
    char relative[WATCH_PATH_BYTES + 1];
    if (!watch_read_exact(relative, length)) return 0;
    relative[length] = '\0';
    if (watch_path_separator(relative[0]) || memchr(relative, '\0', length)) return 0;
#ifdef _WIN32
    if (strchr(relative, ':')) return 0;
#endif
    const char *cursor = relative;
    while (*cursor) {
        const char *end = cursor;
        while (*end && !watch_path_separator(*end)) ++end;
        if ((end - cursor == 2 && !memcmp(cursor, "..", 2)) || !*cursor) return 0;
        cursor = *end ? end + 1 : end;
    }
    size_t root_length = strlen(watch_asset_root);
    int separator = root_length && !watch_path_separator(watch_asset_root[root_length - 1]);
    char *path = malloc(root_length + (size_t)separator + length + 1);
    if (!path) return 0;
    memcpy(path, watch_asset_root, root_length);
    if (separator) path[root_length] = '/';
    memcpy(path + root_length + separator, relative, length + 1);
    *out = path;
    return 1;
}

static int
watch_frame(void *user)
{
    (void)user;
    unsigned char request;
    if (!watch_wait_readable(0)) return 0;
    if (!watch_read_exact(&request, 1)) {
        transport_failed = 1;
        return 1;
    }
    if (request == 'I') {
        char *path = NULL;
        if (!watch_relative_image(&path)) {
            transport_failed = 1;
            return 1;
        }
        const char *diagnostic = NULL;
        int accepted = malvado_image_reload(malvado_debug_context(), path, &diagnostic);
        const char *result = accepted == 2 ? "no live consumer" :
            accepted ? "accepted" : "rejected";
        fprintf(stderr, "[watch] Image reload %s: %s%s%s\n", result,
            path, diagnostic ? ": " : "", diagnostic ? diagnostic : "");
        fflush(stderr);
        free(path);
        unsigned char response = accepted == 2 ? 'U' : accepted ? 'I' : 'N';
        if (!watch_write(&response, 1)) transport_failed = 1;
        return transport_failed;
    }
    if (request != 'R') {
        transport_failed = 1;
        return 1;
    }
    reload_requested = 1;
    malvado_watch_window_retain();
    if (!watch_write("R", 1)) transport_failed = 1;
    return 1;
}

static int
watch_u32(uint32_t *value)
{
    unsigned char bytes[4];
    if (!watch_read_exact(bytes, sizeof(bytes))) return 0;
    *value = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
             (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    return 1;
}

static char **
watch_start_arguments(int *argc, unsigned char marker)
{
    uint32_t count, total = 0;
    if (marker != 'S' || !watch_u32(&count) ||
        count > WATCH_ARG_LIMIT) return NULL;
    char **arguments = calloc((size_t)count + 2, sizeof(*arguments));
    if (!arguments) return NULL;
    /* argv[0] remains the companion path; the packet contains argv[1..]. */
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t length;
        if (!watch_u32(&length) || length > WATCH_ARGS_BYTES - total) goto fail;
        total += length;
        arguments[i + 1] = malloc((size_t)length + 1);
        if (!arguments[i + 1]) goto fail;
        if (length && !watch_read_exact(arguments[i + 1], length)) goto fail;
        arguments[i + 1][length] = '\0';
    }
    *argc = (int)count + 1;
    return arguments;
fail:
    for (uint32_t i = 0; i < count; ++i) free(arguments[i + 1]);
    free(arguments);
    return NULL;
}

static void
watch_free_arguments(char **arguments, int argc)
{
    if (!arguments) return;
    for (int i = 1; i < argc; ++i) free(arguments[i]);
    free(arguments);
}

static void
watch_generation_close(int failed, void *user)
{
    (void)user;
    /* Select retention before the Lua runtime closes its session window. */
    if (failed && (retained_before_close || reload_requested))
        malvado_watch_window_retain();
}

static int
watch_retire(int result, int retain)
{
    if (!watch_shelter()) return 0;
    unsigned char retired[3] = {'C', (unsigned char)(result & 0xff), (unsigned char)retain};
    return watch_write(retired, sizeof(retired));
}

static void
watch_take_asset_root(int *argc, char **argv, int owned)
{
    static const char prefix[] = "--watch-assets-root=";
    for (int i = 1; i < *argc; ++i) {
        if (strcmp(argv[i], "--") == 0) break;
        if (strncmp(argv[i], prefix, sizeof(prefix) - 1)) continue;
        const char *value = argv[i] + sizeof(prefix) - 1;
        char *copy = malloc(strlen(value) + 1);
        if (!copy) continue;
        strcpy(copy, value);
        free(watch_asset_root);
        watch_asset_root = copy;
        if (owned) free(argv[i]);
        memmove(&argv[i], &argv[i + 1], (size_t)(*argc - i) * sizeof(*argv));
        --*argc;
        --i;
    }
}

int
malvado_watch_host_run(int argc, char **argv, const char *endpoint)
{
    if (!watch_connect(endpoint)) {
        fprintf(stderr, "malvado: cannot open private watch transport\n");
        return 1;
    }
    /* The supervisor assigns containment before authorizing any game code. */
    if (!watch_write("H", 1) || !watch_expect('A')) {
        fprintf(stderr, "malvado: watch startup authorization failed\n");
        watch_close();
        return 1;
    }
    int status = 0;
    int retained = 0;
    char *program = argv[0];
    char **owned_arguments = NULL;
    int owned_argc = 0;
    for (;;) {
        watch_take_asset_root(&argc, argv, argv == owned_arguments);
        if (argv == owned_arguments) owned_argc = argc;
        reload_requested = 0;
        retained_before_close = retained;
        malvado_image_reload_tracking(watch_asset_root != NULL);
        malvado_watch_set_frame_hook(watch_frame, NULL);
        malvado_watch_set_close_hook(watch_generation_close, NULL);
        int result = malvado_run(argc, argv);
        malvado_watch_set_close_hook(NULL, NULL);
        malvado_watch_set_frame_hook(NULL, NULL);
        malvado_image_reload_tracking(0);
        /* A failed replacement keeps the retained window responsive and neutral.
         * Natural close/completion and supervisor loss close it permanently. */
        retained = (reload_requested || (retained && result != 0)) && !transport_failed;
        malvado_watch_window_finish(retained);
        if (transport_failed || !watch_retire(result, retained)) {
            status = result ? result : 1;
            break;
        }
        char **next = NULL;
        for (;;) {
            if (retained && !malvado_watch_window_idle()) retained = 0;
            if (!watch_wait_readable(30)) {
                if (transport_failed) break;
                continue;
            }
            unsigned char marker;
            if (!watch_read_exact(&marker, 1)) {
                transport_failed = 1;
                break;
            }
            /* R can arrive after the previous generation has already retired.
             * Consume it here, then return to the window/event loop. Do not
             * block the owner thread waiting for an S that validation may defer. */
            if (marker == 'R') continue;
            next = watch_start_arguments(&argc, marker);
            break;
        }
        if (!next) {
            status = 1;
            break;
        }
        watch_free_arguments(owned_arguments, owned_argc);
        owned_arguments = NULL;
        next[0] = program;
        if (argc >= 3 && next[1] && strcmp(next[1], "--sdk-version") == 0) {
            free(next[1]);
            free(next[2]);
            memmove(&next[1], &next[3], (size_t)(argc - 2) * sizeof(*next));
            argc -= 2;
        }
        argv = next;
        owned_arguments = next;
        owned_argc = argc;
        if (!watch_new_generation() || !watch_write("B", 1) || !watch_expect('G')) {
            status = 1;
            break;
        }
    }
    malvado_watch_set_close_hook(NULL, NULL);
    malvado_watch_set_frame_hook(NULL, NULL);
    malvado_watch_window_finish(0);
    watch_free_arguments(owned_arguments, owned_argc);
    free(watch_asset_root);
    watch_asset_root = NULL;
    watch_close();
    return status;
}
