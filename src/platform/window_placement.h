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

#ifndef MALVADO_WINDOW_PLACEMENT_H
#define MALVADO_WINDOW_PLACEMENT_H

#include <stdint.h>

typedef struct {
    int x, y, width, height;
} MvWindowRect;

typedef struct {
    int attached, previous, primary, first;
    int best_previous, best_primary, best_any;
    int64_t best_area;
} MvWindowMonitorChoice;

static inline int64_t
mv_window_intersection_area(MvWindowRect a, MvWindowRect b)
{
    if (a.width <= 0 || a.height <= 0 || b.width <= 0 || b.height <= 0) return 0;
    int64_t left = a.x > b.x ? a.x : b.x;
    int64_t top = a.y > b.y ? a.y : b.y;
    int64_t right_a = (int64_t)a.x + a.width;
    int64_t right_b = (int64_t)b.x + b.width;
    int64_t bottom_a = (int64_t)a.y + a.height;
    int64_t bottom_b = (int64_t)b.y + b.height;
    int64_t right = right_a < right_b ? right_a : right_b;
    int64_t bottom = bottom_a < bottom_b ? bottom_a : bottom_b;
    return right > left && bottom > top ? (right - left) * (bottom - top) : 0;
}

static inline void
mv_window_monitor_choice_init(MvWindowMonitorChoice *choice)
{
    *choice = (MvWindowMonitorChoice){-1, -1, -1, -1, -1, -1, -1, 0};
}

static inline void
mv_window_monitor_choice_consider(MvWindowMonitorChoice *choice, MvWindowRect window,
                                  MvWindowRect bounds, int index, int valid,
                                  int attached, int previous, int primary)
{
    if (attached) choice->attached = index;
    if (!valid) return;
    if (choice->first < 0) choice->first = index;
    if (previous) choice->previous = index;
    if (primary) choice->primary = index;
    int64_t area = mv_window_intersection_area(window, bounds);
    if (area <= 0) return;
    if (area > choice->best_area) {
        choice->best_area = area;
        choice->best_previous = previous ? index : -1;
        choice->best_primary = primary ? index : -1;
        choice->best_any = index;
    } else if (area == choice->best_area) {
        if (previous) choice->best_previous = index;
        if (primary) choice->best_primary = index;
    }
}

static inline int
mv_window_monitor_choice_result(const MvWindowMonitorChoice *choice)
{
    if (choice->attached >= 0) return choice->attached;
    if (choice->best_area > 0) {
        if (choice->best_previous >= 0) return choice->best_previous;
        if (choice->best_primary >= 0) return choice->best_primary;
        return choice->best_any;
    }
    if (choice->previous >= 0) return choice->previous;
    if (choice->primary >= 0) return choice->primary;
    return choice->first;
}

static inline int
mv_window_title_reachable(MvWindowRect window, int frame_top, MvWindowRect area)
{
    if (window.width <= 0 || window.height <= 0) return 0;
    int title_y = frame_top > 0 ? frame_top / 2 + 1 : 0;
    int64_t y = (int64_t)window.y - title_y;
    if (y < area.y || y >= (int64_t)area.y + area.height) return 0;
    MvWindowRect title = {window.x, (int)y, window.width, 1};
    int width_needed = window.width < 64 ? window.width : 64;
    return mv_window_intersection_area(title, area) >= width_needed;
}

static inline int
mv_window_fit_to_workarea(MvWindowRect *window, MvWindowRect area)
{
    if (!window || window->width <= 0 || window->height <= 0 ||
        area.width <= 0 || area.height <= 0) return 0;
    if (window->width > area.width) window->width = area.width;
    if (window->height > area.height) window->height = area.height;
    int64_t right = (int64_t)window->x + window->width;
    int64_t bottom = (int64_t)window->y + window->height;
    int64_t area_right = (int64_t)area.x + area.width;
    int64_t area_bottom = (int64_t)area.y + area.height;
    if (window->x < area.x) window->x = area.x;
    else if (right > area_right) window->x = (int)(area_right - window->width);
    if (window->y < area.y) window->y = area.y;
    else if (bottom > area_bottom) window->y = (int)(area_bottom - window->height);
    return 1;
}

#endif
