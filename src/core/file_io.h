/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifndef MALVADO_CORE_FILE_IO_H
#define MALVADO_CORE_FILE_IO_H

#include <stddef.h>

/* Read a regular file into an owned, NUL-terminated buffer.
 * Returns 1 on success, -1 on seek failure, -2 on allocation failure,
 * -3 on read/close failure, -4 when missing, -5 on open/type failure,
 * and -6 when larger than maximum. Outputs are unchanged on failure. */
int mv_read_file_bytes(const char *path, size_t maximum, char **bytes, size_t *length);

#endif
