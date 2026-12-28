# Persistent storage

Persistent storage holds small game-owned files outside the installed game directory. It is separate from bundled assets and is available through the standard context. Storage tests passed on macOS and Linux, and a Lua APK test verified persistence on an Android API 34 emulator. On Windows Server 2022 x64, CI passed the native storage test and five Lua storage tests. The native test checks symlink rejection only if it can create a symlink.

## Identity and root

Choose a stable `app_id`, such as `org.example.mygame`. Use 1–200 bytes of lowercase ASCII. Separate components with dots. Each component starts and ends with a letter or digit and may contain `-` and `_` inside. Windows device names are invalid. An explicit ID takes priority over a portable project ID. Legacy or missing IDs leave storage unavailable unless you configure an explicit ID. If an implicit platform root cannot be resolved, context startup continues with storage unavailable; the C `storage_status` output reports the root error. Explicit host storage configuration still fails startup when it cannot be created. Games that do not use storage can omit it. Changing a title, version, or asset directory does not move saved files.

The host resolves the root once. It is `$XDG_DATA_HOME/<app_id>` on Linux when XDG gives an absolute path, or `$HOME/.local/share/<app_id>` otherwise; `~/Library/Application Support/<app_id>` on macOS; LocalAppData on Windows; and `malvado-storage/<app_id>` under the app's private internal data on Android. Android package identity and `app_id` are separate. Normal staging cleanup does not target private saves. Clearing app data or uninstalling can remove them. Browser storage is deferred.

A trusted host can set a final absolute directory with `MvStorageConfig.directory`, Rust `StorageOptions::directory`, or the direct Lua runner's `--storage-dir` startup argument. The authoring CLI does not expose that runner argument as an option. On POSIX, the configured path must have no symlink components. `storage_dir()` returns the absolute path even if it does not exist. Only writing and `mkdir` create directories.

On Android, existing parent directories of a host override can allow traversal without allowing directory listing.

Paths use relative UTF-8 with `/` separators, up to 1024 bytes total and 255 bytes per component. Empty components, `.` and `..`, controls, `\`, `:`, `<`, `>`, `"`, `|`, `?`, `*`, Windows device names, trailing dots/spaces, and `.mvtmp-` prefixes (ignoring ASCII case) are invalid. Case matching follows the filesystem. File contents are binary, up to 64 MiB.

## C

Include `malvado/storage.h`. `mv_storage_create(config, &storage)` creates an independently owned service, and `mv_storage_destroy` releases it. `mv_context_create_with_storage` composes storage into a standard context; `mv_context_storage` borrows that service until context destruction and can return NULL when unavailable. The context owns the service. Reads return caller-owned bytes freed by `mv_storage_free`; listings return copied entries released by `mv_storage_list_free`.

`mv_storage_read` returns `MV_STORAGE_MISSING` for a missing file. Status values distinguish invalid arguments/identity/path, unconfigured service, missing data, wrong kind, unsupported operations, limits, allocation, permission, I/O, and post-commit errors. Check the returned status; do not treat a failed write as success. `exists`, `delete`, `list`, and `mkdir` use the same path rules. Listing returns immediate children; invalid or unsupported entries are skipped.

```c
MvStorage *store = mv_context_storage(ctx);
uint8_t *bytes = NULL;
size_t length = 0;
MvStorageStatus status = mv_storage_read(store, "scores.txt", &bytes, &length);
if (status == MV_STORAGE_OK) {
    /* Parse bytes as application data. */
    mv_storage_free(bytes);
} else if (status != MV_STORAGE_MISSING) {
    /* Report the failure; do not overwrite unknown data automatically. */
}
```

## Lua

Set `app_id` in a returned game table or in `start(init, options)`. It is checked before `init`. Use `mv.storage.read`, `mv.storage_read`, or `storage_read` after `import_globals()`. Reads and writes accept the optional format `"json"`; omit it or pass `nil` for raw bytes. See the [Lua JSON guide](lua-json.md) for value types and limits.

| Function on `mv.storage` | Result |
| --- | --- |
| `dir()` | Absolute root path. |
| `read(path, format?)` | Byte string (including `""`) or `nil` if absent; with `"json"`, decoded JSON and explicit null values. |
| `write(path, data, format?)` | `true` after replacing the file; creates missing parent directories. For `"json"`, encoding completes before any file is changed. |
| `exists(path)` | `true` for a supported regular file; `false` for a directory or missing path. |
| `delete(path)` | `true` when removed, `false` if absent. |
| `list(path?)` | Immediate `{name, kind}` entries in UTF-8 byte order, `{}` if empty, or `nil` if absent. Omit the path to list the root. |
| `mkdir(path)` | `true` when the directory already exists or was created, including parents. |

Failures raise Lua errors. Use `pcall` when the game can recover. Listings skip invalid names and unsupported entries. Listing limits are 4,096 returned entries and 16,384 scanned entries.

```lua
storage_mkdir("profile")
storage_write("profile/highscores.txt", "Ada 1200\n")
local scores = storage_read("profile/highscores.txt")
if scores ~= nil then print(scores) end
storage_delete("profile/highscores.txt")
```

To store a drawing, encode the image first. `image_encode` returns PNG bytes and
does not write a file. `image_save` is different. It writes to a normal file
system path and does not use this storage. See
[mutable images](images.md#save-or-encode-an-image).

```lua
storage_write("drawing.png", image_encode(canvas, "png"))
```

## Rust

`Game::storage()` and `ProcessContext::storage()` return optional borrowed views of context-owned storage. `StorageOptions` configures an explicit `app_id` and optional absolute directory. Use `Game::with_options` for a headless context or `Game::windowed_with_options` to set storage before opening the managed window. `Game::windowed` remains the default-options wrapper. `Storage::new` creates an owned standalone service. `read` returns `Ok(None)` when missing and `Ok(Some(bytes))` otherwise. Other failures use `StorageError`. Values and list results are Rust-owned; dropping a standalone service closes it, while a context view does not own its service. A retained context view checks the game context on each operation and returns `StorageError::Closed` after shutdown.

## File safety and current limits

POSIX access uses directory descriptors and does not follow symbolic links. The Windows adapter uses relative handles and rejects reparse points. Operations reject files with multiple hard links. On POSIX, the API protects against symlink traversal, but it does not provide isolation from another process that concurrently changes the storage tree or its mounts. Such mutation can make an operation fail or observe a different entry; do not let untrusted programs change the tree while the game is using it. This API is not a Lua sandbox; `io` and `os` are still available.

Writes are synchronous and can block the calling thread. Save small files at useful points, not each frame. The replacement is the commit point: concurrent readers using this API should see the complete old or new file when using the same stable directory tree. File data is flushed before replacement. Windows also closes the writer before commit and reports a post-commit error if closing the committed handle fails. Windows replacement requires the filesystem to support the native POSIX-style rename operation; it does not fall back to the older rename behavior. On POSIX, the service syncs newly created directory entries and the destination directory after replacement. A failed operation can leave some newly created parent directories in place; retry the operation to continue. A post-commit error means the file or a parent directory may already have changed. These syncs do not guarantee recovery after power loss, and do not provide a transaction over several files. Concurrent mutation by other processes is outside the API's synchronization guarantees. Interrupted writes may leave hidden `.mvtmp-*` files. Recovery is offline-only after every process using the root has stopped. See the C header for the matching rules.

See [storage roadmap](../roadmap/persistence.md) for proposed later phases. Storage is not an asset or scene format; see [asset formats](../roadmap/assets/asset-formats.md) and [scenes and prefabs](../roadmap/assets/scenes-and-prefabs.md).
