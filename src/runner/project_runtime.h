/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_|\_|\___|\_| \_/\__,_|\__,_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */

#ifndef MALVADO_PROJECT_RUNTIME_H
#define MALVADO_PROJECT_RUNTIME_H

#include <errno.h>
#include <stdio.h>
#include <string.h>

#define MALVADO_RUNTIME_ENTRY_CAPACITY 4096
#define MALVADO_RUNTIME_PACKET_CAPACITY 16385

static int
malvado_runtime_entry_valid(const char *entry)
{
    if (!entry || !*entry || *entry == '/' || strchr(entry, '\\')) return 0;
    for (const unsigned char *c = (const unsigned char *)entry; *c; ++c)
        if (*c < 32 || *c == 127) return 0;
    for (const char *component = entry; *component;) {
        const char *slash = strchr(component, '/');
        size_t length = slash ? (size_t)(slash - component) : strlen(component);
        if (!length || (length == 1 && component[0] == '.') ||
            (length == 2 && component[0] == '.' && component[1] == '.') ||
            (slash && !slash[1])) return 0;
        component = slash ? slash + 1 : component + length;
    }
    return 1;
}

typedef struct {
    char entry[MALVADO_RUNTIME_ENTRY_CAPACITY];
    char packet[MALVADO_RUNTIME_PACKET_CAPACITY];
    int present;
} MalvadoProjectRuntime;

/* Return 1 when the generated file exists, 0 when absent, and -1 when invalid. */
static int
malvado_read_project_runtime(MalvadoProjectRuntime *runtime)
{
    FILE *file;
    int value;
    size_t entry_length, packet_length;
    memset(runtime, 0, sizeof(*runtime));
    strcpy(runtime->entry, "main.lua");
    strcpy(runtime->packet, "v1");
    file = fopen(".malvado-runtime", "rb");
    if (!file) return errno == ENOENT ? 0 : -1;
    entry_length = 0;
    while ((value = fgetc(file)) != EOF && value != '\n' &&
           entry_length + 1 < sizeof(runtime->entry))
        if (value != 0 && value != '\r')
        runtime->entry[entry_length++] = (char)value;
        else goto invalid;
    if (value != '\n' || entry_length == 0) goto invalid;
    runtime->entry[entry_length] = '\0';
    packet_length = 0;
    while ((value = fgetc(file)) != EOF && value != '\n' &&
           packet_length + 1 < sizeof(runtime->packet))
        if ((value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') ||
            value == ';' || value == '=' || value == ',')
        runtime->packet[packet_length++] = (char)value;
        else goto invalid;
    if (value != '\n' || packet_length == 0) goto invalid;
    runtime->packet[packet_length] = '\0';
    if (fgetc(file) != EOF || !malvado_runtime_entry_valid(runtime->entry) ||
        strncmp(runtime->packet, "v1", 2) != 0 ||
        (runtime->packet[2] && runtime->packet[2] != ';')) goto invalid;
    if (fclose(file) != 0) return -1;
    runtime->present = 1;
    return 1;
invalid:
    fclose(file);
    return -1;
}

#endif
