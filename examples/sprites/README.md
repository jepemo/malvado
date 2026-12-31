# Sprites

This example animates a cat from six PNG images. The process assigns one loaded image to `self.graph` and changes it 15 times per second. Press **Escape** to exit.

Build Malvado, then run this command from the repository root:

```sh
./build/malvado run examples/sprites/main.lua
```

The installed CLI also runs the example with `malvado run .` from this
directory or with `malvado run /path/to/main.lua` from any directory.

During development, start `malvado run --watch .` in this directory. Edit and
save one of the files in `cat/` to restart the game with that image. To keep a
manual position or color change, edit the corresponding values in
`main.lua` and save them in your editor; watch mode does not save runtime
changes back to source. Each restart starts a fresh game. A Lua syntax error
keeps the previous game running until you fix and save the file. Press
**Ctrl+C** in the terminal to stop the game and watcher. The image directory is
inside this project, so it is included in the watched scope; external assets
are not watched. See the [CLI reference](../../docs/development/cli.md#command-name)
for exclusions and headless behavior.

For simple file-backed PNG edits, use `malvado run --watch=assets .` instead.
This example cycles between six separate whole-image handles held by the Lua
frame table. Editing one PNG updates the shared image handle without restarting
the game. A frame that is not active still has a live consumer through that
table, so its replacement appears the next time the animation uses it.

The frames in `cat/` are from **Shepardskin**’s
[Cat Sprites](https://lpc.opengameart.org/content/cat-sprites) and use
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The PNG frames
include extra background padding. See the [image guide](../../docs/api/images.md)
for spritesheets and atlases.
