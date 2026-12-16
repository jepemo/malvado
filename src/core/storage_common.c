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
#include "storage_internal.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

int
mv_storage_utf8_valid(const unsigned char *s)
{
    while (*s) {
        uint32_t cp;
        unsigned need;
        if (*s < 0x80) { s++; continue; }
        if (*s >= 0xc2 && *s <= 0xdf) { cp = *s++ & 0x1f; need = 1; }
        else if (*s >= 0xe0 && *s <= 0xef) { cp = *s++ & 0x0f; need = 2; }
        else if (*s >= 0xf0 && *s <= 0xf4) { cp = *s++ & 7; need = 3; }
        else return 0;
        for (unsigned i = 0; i < need; i++) {
            if ((s[i] & 0xc0) != 0x80) return 0;
            cp = (cp << 6) | (s[i] & 0x3f);
        }
        if ((need == 2 && cp < 0x800) || (need == 3 && cp < 0x10000) ||
            (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return 0;
        s += need;
    }
    return 1;
}

static int reserved_component(const char *s, size_t n);

MvStorageStatus
mv_storage_validate_app_id(const char *id)
{
    if (!id || !*id || strlen(id) > 200) return MV_STORAGE_INVALID_IDENTITY;
    const char *start = id;
    for (const char *p = id;; ++p) {
        if (*p == '.' || !*p) {
            if (reserved_component(start, (size_t)(p - start))) return MV_STORAGE_INVALID_IDENTITY;
            if (!*p) return MV_STORAGE_OK;
            start = p + 1;
        } else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') ||
                     ((*p == '_' || *p == '-') && p != start && p[1] && p[1] != '.'))) {
            return MV_STORAGE_INVALID_IDENTITY;
        }
    }
}

static int
reserved_component(const char *s, size_t n)
{
    if (!n || s[n - 1] == '.' || s[n - 1] == ' ') return 1;
    size_t base = 0;
    while (base < n && s[base] != '.') base++;
    while (base && s[base - 1] == ' ') --base;
    if (base > 7) return 0;
    char name[8];
    for (size_t i = 0; i < base; i++) name[i] = (char)toupper((unsigned char)s[i]);
    name[base] = 0;
    if (!strcmp(name, "CON") || !strcmp(name, "PRN") || !strcmp(name, "AUX") || !strcmp(name, "NUL") ||
        !strcmp(name, "CONIN$") || !strcmp(name, "CONOUT$")) return 1;
    if (base == 4 && (!memcmp(name, "COM", 3) || !memcmp(name, "LPT", 3)) && name[3] >= '1' && name[3] <= '9') return 1;
    return base == 5 && (!memcmp(name, "COM", 3) || !memcmp(name, "LPT", 3)) &&
        (unsigned char)s[3] == 0xc2 && ((unsigned char)s[4] == 0xb9 || (unsigned char)s[4] == 0xb2 || (unsigned char)s[4] == 0xb3);
}

MvStorageStatus
mv_storage_validate_path(const char *path)
{
    if (!path || !*path || strlen(path) > 1024 || !mv_storage_utf8_valid((const unsigned char *)path)) return MV_STORAGE_INVALID_PATH;
    const char *start = path;
    for (const char *p = path;; p++) {
        if (*p == '/' || *p == 0) {
            size_t n = (size_t)(p - start);
            if (!n || n > 255 || reserved_component(start, n) ||
                (n >= 7 && start[0] == '.' && (start[1] == 'm' || start[1] == 'M') &&
                 (start[2] == 'v' || start[2] == 'V') && (start[3] == 't' || start[3] == 'T') &&
                 (start[4] == 'm' || start[4] == 'M') && (start[5] == 'p' || start[5] == 'P') && start[6] == '-'))
                return MV_STORAGE_INVALID_PATH;
            if (!*p) break;
            start = p + 1;
        } else if ((unsigned char)*p < 0x20 || *p == 0x7f || strchr("\\:<>\"|?*", *p) ||
                   ((unsigned char)*p == 0xc2 && (unsigned char)p[1] >= 0x80 &&
                    (unsigned char)p[1] <= 0x9f)) return MV_STORAGE_INVALID_PATH;
    }
    return MV_STORAGE_OK;
}

int
mv_storage_compare_entries(const void *left, const void *right)
{
    const MvStorageEntry *a = left, *b = right;
    return strcmp(a->name, b->name);
}

const char *
mv_storage_status_message(MvStorageStatus status)
{
    static const char *const messages[] = {
        "Success", "Invalid storage argument", "The requested item does not exist", "Invalid application identity",
        "Storage is not configured", "Invalid storage path", "The item has the wrong type",
        "Storage operation is not supported", "Storage limit exceeded", "Not enough memory",
        "Storage permission denied", "Storage I/O failed", "The operation committed but a later sync or close failed"
    };
    return (unsigned)status < sizeof(messages) / sizeof(messages[0]) ? messages[status] : "Unknown storage error";
}

void mv_storage_free(void *memory) { free(memory); }

void
mv_storage_list_free(MvStorageEntry *entries, size_t count)
{
    if (!entries) return;
    for (size_t i = 0; i < count; i++) free(entries[i].name);
    free(entries);
}
