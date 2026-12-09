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

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include "../src/platform/window_placement.h"

int
main(void)
{
    const MvWindowRect left = {-1920, 0, 1920, 1080};
    const MvWindowRect primary = {0, 0, 2560, 1440};
    const MvWindowRect upper = {2560, -900, 1600, 900};
    assert(mv_window_intersection_area((MvWindowRect){-20, 10, 40, 30}, left) == 600);
    assert(mv_window_intersection_area((MvWindowRect){400, 300, 1800, 1000}, primary) ==
           1800 * 1000);

    MvWindowMonitorChoice choice;
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){100, 100, 300, 200},
                                      left, 0, 1, 0, 1, 0);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){100, 100, 300, 200},
                                      primary, 1, 1, 0, 0, 1);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){100, 100, 300, 200},
                                      upper, 2, 1, 1, 0, 0);
    assert(mv_window_monitor_choice_result(&choice) == 2); /* attached fullscreen */

    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){-100, 100, 200, 200},
                                      left, 0, 1, 0, 1, 0);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){-100, 100, 200, 200},
                                      primary, 1, 1, 0, 0, 1);
    assert(mv_window_monitor_choice_result(&choice) == 0); /* previous wins tie */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){-100, 100, 200, 200},
                                      left, 0, 1, 0, 0, 0);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){-100, 100, 200, 200},
                                      primary, 1, 1, 0, 0, 1);
    assert(mv_window_monitor_choice_result(&choice) == 1); /* primary wins tie */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){2500, -800, 400, 300},
                                      primary, 0, 1, 0, 0, 1);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){2500, -800, 400, 300},
                                      upper, 1, 1, 0, 0, 0);
    assert(mv_window_monitor_choice_result(&choice) == 1); /* largest intersection */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      left, 0, 1, 0, 1, 0);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      primary, 1, 1, 0, 0, 1);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      upper, 2, 1, 0, 0, 0);
    assert(mv_window_monitor_choice_result(&choice) == 0); /* previous fallback */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      left, 0, 1, 0, 0, 0);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      primary, 1, 1, 0, 0, 1);
    assert(mv_window_monitor_choice_result(&choice) == 1); /* primary fallback */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){9000, 9000, 200, 200},
                                      upper, 0, 1, 0, 0, 0);
    assert(mv_window_monitor_choice_result(&choice) == 0); /* enumeration fallback */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){0, 0, 100, 100},
                                      upper, 3, 0, 1, 0, 0);
    assert(mv_window_monitor_choice_result(&choice) == 3); /* attached remains first */
    mv_window_monitor_choice_init(&choice);
    mv_window_monitor_choice_consider(&choice, (MvWindowRect){0, 0, 100, 100},
                                      upper, 0, 0, 0, 1, 0);
    assert(mv_window_monitor_choice_result(&choice) == -1); /* no valid candidate */

    MvWindowRect restored = {-2500, -200, 2800, 1200};
    assert(mv_window_fit_to_workarea(&restored, (MvWindowRect){-1920, -40, 1920, 1040}));
    assert(restored.x == -1920 && restored.y == -40 && restored.width == 1920 &&
           restored.height == 1040);
    restored = (MvWindowRect){4000, 2000, 320, 240};
    assert(mv_window_fit_to_workarea(&restored, upper));
    assert(restored.x == 3840 && restored.y == -240);
    assert(!mv_window_fit_to_workarea(&restored, (MvWindowRect){0, 0, 0, 100}));
    assert(!mv_window_title_reachable((MvWindowRect){100, -190, 300, 200}, 24, primary));
    assert(mv_window_title_reachable((MvWindowRect){2450, 50, 300, 200}, 24, primary));
    return 0;
}
