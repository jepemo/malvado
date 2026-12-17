# Unreleased

- C, Lua and Rust add persistent file storage for scores, settings, and other
  game data. Set a stable `app_id`; a trusted host can override the directory.
  Writes replace files atomically. See
  [persistent storage](../api/storage.md) and its [roadmap](../roadmap/persistence.md).
  An unavailable implicit default does not prevent game startup. Rust windowed
  games can pass startup options before opening a window.
  POSIX storage now syncs newly created parent-directory entries. If a failure
  occurs while creating nested parents, some directories can remain; retry the
  operation to continue.
  On Android, a host override can use a directory below ancestors that allow
  traversal but cannot be listed.
  On POSIX, reading a save no longer reports a file-type error when another
  writer replaces the save during the lookup.

- Rust games created by the native CLI now inherit its project directory and
  project identity when startup options omit them. Explicit options still take
  priority. Rust processes can use the context-owned storage service. Lua
  startup `app_id` now configures that same context-owned service instead of a
  separate service.

- C, Lua and Rust games can read the executed game clock, suspend a process
  for a logical duration, and use one-shot countdowns for cooldowns and timed
  challenges. Lua can reset a timer with `nil` to reuse its duration. See
  [Game timing](../api/timing.md).

- C, Lua and Rust support point containment, finite raycasts and process area
  queries. Rectangular worlds can list, update and remove obstacles without
  changing the IDs of other obstacles.
  World list queries report invalid arguments separately from allocation failure.

- C and Lua graphics bindings can load indexed PNGs against a source palette
  and apply a mutable palette override to a process image graph. Shared palette
  changes update all processes that use that palette; setting the override to
  `nil` restores the source colors. See the runnable Lua indexed-palettes
  example, which uses the existing Lua atlas and animation APIs.
- `palette` is now a reserved Lua process property. If a game uses `palette`
  as a custom process field, rename that field in its defaults, spawn options,
  and process code.
- Rust graphics bindings can decode indexed PNGs against a source palette and
  apply a graph-scoped palette override to indexed images. The override works
  with image sprites and sprite animations; passing `None` restores the source
  palette.
- Indexed PNGs now reject images above 4 Mi pixels before decoding and create
  their initial texture from one RGBA conversion. The palette cache limit is
  temporary capacity: an unused graph releases its alternate texture lease.
