# Developer release smoke

Run from this directory in a graphical session:

```sh
malvado run -- room 3
malvado run --windowed --debug -- room 3
malvado run --watch --windowed --debug -- room 3
```

Arrow keys move the player around the static world obstacle. Enemies move
toward the center. Press 1, 2, or 3 to select windowed, borderless, or
fullscreen mode; press Escape to exit. The text on screen shows manifest
metadata and the current mode. Startup arguments are taken from `mv.game.args()`.
Run with `room 1` for a horizontal obstacle instead of the vertical one in room 3.

Edit `main.lua`, `enemies.lua`, or `assets/marker.txt` to see watch mode restart.
Temporarily break Lua syntax: the watcher reports the syntax error and leaves
the current game running. Restore valid syntax to restart. Change the project
name or window mode in `malvado.toml`; an invalid manifest is reported without
stopping the current game, and correcting it allows a restart. After each
restart, check the `SMOKE` line for the same room and windowed override, and
the new version or asset marker. Run `malvado export` in a second terminal;
its default `dist/` output must not trigger a restart. Press Ctrl+C in the
first terminal to stop the watcher and game.

For a finite headless check, copy the example and change `[window].mode` to
`"windowed"` in the copy. Then run:

```sh
malvado run --headless . -- probe 3
```

It prints a `SMOKE probe` line with the received room and project metadata.
Headless mode does not test controls, graphics, or window modes.

Export and relocate a standalone copy:

```sh
malvado export ../release-smoke-export
mv ../release-smoke-export /tmp/release-smoke-export
/tmp/release-smoke-export/game room 3
```

On Windows, run `game.exe room 3` from the relocated directory. The exported
launcher accepts game arguments directly, without a CLI `--` separator.
Check that it runs without the authoring manifest or SDK and uses the authored
window mode and metadata. CLI diagnostic overrides do not persist in exports.
