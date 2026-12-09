# Room and checkpoint arguments

This small game reads a room name and checkpoint from the command line with
`mv.game.args()`. It selects the starting room and prints both values.

Run it from the repository root:

```sh
malvado run --headless examples/room-arguments/main.lua -- forest bridge
```

The first exact `--` ends CLI option parsing. The game receives `forest` and
`bridge` and prints `Room: forest, checkpoint: bridge`. Omit the arguments to
start at `start` with checkpoint `entrance`, or pass only `forest` to use its
default checkpoint, `trail`. The room and checkpoint names belong to this game.
