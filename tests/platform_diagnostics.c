/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/platform.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>

int
main(void)
{
    MvPlatformDiagnosticSnapshot snapshot = {
        .size = sizeof(snapshot), .version = 1
    };
    assert(mv_platform_diagnostic_snapshot(&snapshot) == MV_OK);
    assert(snapshot.size == sizeof(snapshot));
    assert(snapshot.version == 1);
    assert((snapshot.availability & ~(MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE |
                                      MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE)) == 0);
    if (!(snapshot.availability & MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE)) {
        assert(snapshot.window_end_calls == 0);
        assert(snapshot.textures == 0 && snapshot.fonts == 0);
    }
    if (!(snapshot.availability & MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE)) {
        assert(snapshot.decoded_sound_samples == 0);
        assert(snapshot.music_streams == 0 && snapshot.sound_instances == 0);
    }

    MvPlatformDiagnosticSnapshot unchanged = snapshot;
    MvPlatformDiagnosticSnapshot bad = snapshot;
    bad.version = 2;
    unchanged = bad;
    assert(mv_platform_diagnostic_snapshot(&bad) == MV_INVALID_ARGUMENT);
    assert(memcmp(&bad, &unchanged, sizeof(bad)) == 0);
    assert(mv_platform_diagnostic_snapshot(NULL) == MV_INVALID_ARGUMENT);
    bad = snapshot;
    bad.size--;
    unchanged = bad;
    assert(mv_platform_diagnostic_snapshot(&bad) == MV_INVALID_ARGUMENT);
    assert(memcmp(&bad, &unchanged, sizeof(bad)) == 0);
    return 0;
}
