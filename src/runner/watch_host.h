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

#ifndef MALVADO_WATCH_HOST_H
#define MALVADO_WATCH_HOST_H

/* Private entry point used only by the installed development companion. */
int malvado_watch_host_run(int argc, char **argv, const char *endpoint);
void malvado_watch_window_retain(void);
void malvado_watch_window_finish(int retain);
int malvado_watch_window_idle(void);

#endif
