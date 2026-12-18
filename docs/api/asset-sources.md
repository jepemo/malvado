# Asset sources and content routing

## Read game asset bytes and JSON

Game hosts can read custom files from their configured asset directory without
loading an image or creating a resource. This is the core byte-reading API;
format detection and metadata parsing below remain optional asset-library
features.

```lua
local bytes = mv.asset_read("levels/forest.json")
local room = mv.asset_read("levels/forest.json", "json")
```

`asset_read` is also available as a global after `import_globals()`. Omit the
second argument or pass `nil` to get one Lua string containing the exact file bytes, including
embedded zero bytes. Pass the exact string `"json"` to decode JSON instead.
Only that format value is supported. It returns Lua tables, strings, booleans,
 numbers, or the JSON null sentinel for a JSON null root. Objects use string keys. Arrays use
 consecutive indices starting at 1 and retain their array identity. Empty
 objects and arrays remain distinguishable. Duplicate object keys are errors.
 JSON null values use `mv.json.null`; null array and object members are preserved.
Integers must fit Lua's signed integer range. Decimal and exponent numbers use
finite binary64 values with normal floating-point rounding. Values outside the
finite range are errors. Objects and arrays can nest up to 64 levels
and contain at most 4096 members each. JSON input is limited to 4 MiB. Byte reads
are limited to 64 MiB.

Lua requires a string path and accepts only `nil` or `"json"` as the format. Paths and format
strings must not contain zero bytes. Missing files, invalid paths, I/O errors,
oversized files, invalid JSON, and unsupported formats raise Lua errors. Paths
resolve against the current game asset directory; there is no fallback to the
process working directory. Supported absolute paths are used directly. This
read-only API does not write or create files.

In C, include `malvado/malvado.h` and call:

```c
char *bytes = NULL;
size_t length = 0;
MvResult result = mv_asset_read(context, "levels/forest.json", &bytes, &length);
if (result == MV_OK) {
    /* Use bytes[0..length); the data is not a JSON-decoded value. */
    mv_asset_bytes_free(bytes);
}
```

The output pointers are required and are changed only on success. A null context,
path, or output is `MV_INVALID_ARGUMENT`. Missing files return `MV_NOT_FOUND`,
files over 64 MiB return `MV_OVERFLOW`, allocation failures return
`MV_OUT_OF_MEMORY`, and other read failures return `MV_IO_ERROR`. The returned
buffer is owned by the caller and must be released with `mv_asset_bytes_free`.
The length excludes the extra terminating zero byte; file bytes can contain
zero bytes. The function reads regular, seekable files.

Rust provides `Game::asset_read(&self, path: impl AsRef<Path>) -> Result<Vec<u8>, Error>`.
It returns owned bytes, resolves relative paths against the game's asset
directory, and has the same 64 MiB limit. Missing files return `Error::NotFound`,
oversized files return `Error::Overflow`, and other filesystem failures return
`Error::Io`. Invalid native paths return `Error::InvalidArgument`; allocation
failure returns `Error::OutOfMemory`. Rust does not decode JSON here.

```rust
# use malvado::Game;
# let game = Game::with_game_dir(".")?;
let bytes: Vec<u8> = game.asset_read("characters.json")?;
assert_eq!(bytes, std::fs::read("characters.json")?);
# Ok::<(), Box<dyn std::error::Error>>(())
```

If your game needs to decode JSON, it can use a parser such as `serde_json`.
Malvado returns the file bytes without decoding them.

The core byte reader works without Lua or the optional asset metadata library.
Lua JSON decoding is a convenience on top of those bytes. The native source
service below detects optional image/library formats; it does not change the
semantics of `asset_read`.

Use an asset source to read a bounded file before choosing an importer. This
service is in the optional native assets library. It needs no context, Lua,
window or graphics backend. Lua `load_asset` uses it when asset support is built.

```c
#include "malvado/asset.h"

const char *error = NULL;
MvAssetSource *source = mv_asset_source_open("sheet.json", &error);
if (source) {
    size_t length;
    const char *bytes = mv_asset_source_data(source, &length);
    MvAssetFormat format = mv_asset_source_format(source);
    /* Choose the matching native importer. bytes and length are borrowed. */
    (void)bytes;
    (void)format;
    mv_asset_source_destroy(source);
}
```

Opening copies the input path and complete file into owned memory. The limit
is 64 MiB, inclusive. Files must support seeking. Empty files are valid sources.
The file is closed before detection and before the call returns. Source bytes
remain stable after the original file changes or is removed. An extra NUL
terminates the native buffer; it is not included in the reported length. Binary
source bytes can contain NUL. NULL destruction is allowed.

Opening returns NULL for invalid/empty paths, I/O errors and snapshot allocation
failure. The optional error receives a static diagnostic, or NULL on success.
No source or open FILE survives a failed call. Getters borrow storage until
source destruction. Invalid data/path getters return NULL; data errors preserve
the length output. Destruction releases the copied path and bytes once.

Detection uses content, never a filename suffix:

| Content hint | Format |
| --- | --- |
| PNG signature | `MV_ASSET_PNG` |
| FPG magic | `MV_ASSET_FPG` |
| JSON `kind: "graphics-library"` without Aseprite keys | `MV_ASSET_ATLAS` |
| JSON `kind: "malvado-fpg-8"` without Aseprite keys | `MV_ASSET_FPG_MANIFEST` |
| JSON with `meta` and `frames`, and no `kind` | `MV_ASSET_ASEPRITE` |
| Other, mixed or undetected content | `MV_ASSET_UNKNOWN` |

JSON routing is limited to 16 MiB, inclusive, and rejects embedded NUL. A failed
JSON routing parse, including allocation failure inside cJSON, gives Unknown;
the owned file snapshot remains usable. Detection is not full format validation.
Short magic-only files can have a recognized hint but fail their importer.
Native atlas, Aseprite and FPG parsers and image loaders still validate the
complete input. Explicit Lua format options continue to override the hint.

`mv_asset_source_dimensions` copies advisory Aseprite `meta.size` values. As in
the previous Lua routing, numeric values in 1..INT_MAX are truncated to integers.
Complete importer validation still rejects invalid schema values. Missing hints,
NULL outputs and aliased outputs return 0 without changing output values.

Image-path size/copy helpers join a referenced image to the source directory.
Absolute image paths pass through. Relative source paths stay relative; `..`
is preserved. These helpers do not canonicalize, check files or load images.
The size includes NUL. NULL/empty image references return 0. Invalid or small
output buffers are unchanged. Output must not overlap source or image storage.
Windows separator rules apply on Windows. Native callers must serialize this
service with other cJSON imports.

Lua guards each source with private GC userdata before later Lua allocations.
Import errors can release the source without leaking an open file or copied
buffer. Atlas and manifest image paths use the same native helper. Builds
without asset support retain their existing PNG-only path; JSON/FPG routing
requires the assets component. Unified resource creation, per-process asset
graph ownership and automatic animation are separate alpha.7 work.

`asset_source` checks content hints, advisory dimensions, invalid arguments,
output preservation, path joining, source removal and the exact 16/64 MiB
boundaries. `asset_source_allocation` injects snapshot and JSON allocation
failures and checks that all allocations are released. Existing Lua headless
and visual asset-loader fixtures verify importer, explicit-format, image-path
and retained-result behavior. Installed probes check every signature and the
format enum representation/values. The inventory checks cover the new header.

## Safe Rust sources

Enable the `assets` feature and use `malvado::asset::{Source, Format}`. The safe
wrapper calls the same native service; it does not reimplement file reading,
content detection or path joining.

```rust
use malvado::asset::{Source, Format};
let path = std::env::temp_dir().join(format!("malvado-source-doc-{}.json", std::process::id()));
std::fs::write(&path, r#"{"kind":"graphics-library"}"#)?;
let source = Source::open(&path)?;
std::fs::remove_file(&path)?;
assert_eq!(source.format(), Format::Atlas);
assert_eq!(source.bytes(), br#"{"kind":"graphics-library"}"#);
# Ok::<(), Box<dyn std::error::Error>>(())
```

Source owns the native snapshot. `bytes()` and `path()` borrow it; Drop releases
its native memory once. `format()` returns a typed hint, `dimensions()` returns
optional advisory dimensions, and `image_path(reference)` returns an owned
PathBuf from native path joining. Empty or NUL-containing image references
return `InvalidArgument`. Output allocation failure returns `OutOfMemory`.
Source-open errors return a static `Asset` diagnostic; a NUL-containing input
path returns `InvalidArgument`. Opening takes the existing Rust JSON parser
lock, so concurrent safe imports do not race cJSON's global error record.

Sources stay on their creating thread and need no Game, scheduler or window.
Paths retain their Unix bytes without forced UTF-8 conversion; actual filenames
must also meet host filesystem rules. `Format::Unknown` is a usable snapshot,
including for unsupported or ambiguous content. Feed the copied bytes to the
appropriate delivered native-backed importer for complete validation. This API
does not create image resources, register process graphs or advance animation.

Rust tests check all source formats with real fixtures, copied bytes, path
lifetimes and references, invalid arguments, ambiguous and binary content, and
existing native atlas parsing. Byte-only image names are checked on macOS/Linux;
non-UTF-8 on-disk filenames are additionally checked on Linux. Runnable and
owner-thread compile-fail doctests pass. The relocated offline assets consumer
uses every Source method without source-tree dependencies. Native ASan/UBSan
integration covers native allocation and destruction; Rust itself is not
sanitizer-instrumented.

For validated atlas/Aseprite/FPG/manifest data, use the
[unified metadata dispatcher](asset-library-metadata.md) after source reading.
Source detection remains available independently.

## Game asset paths

The runner selects a game directory before the game starts. Relative asset
paths use that directory by default. If a Lua game has `main.lua` and
`player.png` in the same directory, load the image with
`load_asset("player.png")`. This works with the CLI and `malvado-run`.

Use `set_assets_dir("assets")` to use a separate asset directory. For a
declarative Lua game, set `assets_dir = "assets"` in the returned game table.
The field takes precedence over earlier setter calls and takes effect before
`init`.

```lua
local mv = require("malvado")

return {
    assets_dir = "assets",
    init = function()
        local player = mv.load_asset("sprites/player.png")
        -- Use player in the processes started here.
    end,
}
```

A relative override always starts at the game directory. An absolute override
uses that path directly. Call `set_assets_dir()` or pass `"."` to reset.
`get_assets_dir()` returns the effective absolute path. Both functions are
available on `mv` and through `import_globals()`. The setter rejects
empty strings and strings containing NUL. It accepts directories that do not
yet exist. A failed setter preserves the previous value.

Relative filenames in game-facing image, sound, music, font and library
loads use the current asset directory. An absolute filename uses that path
directly. The engine checks the resolved file and does not search the caller’s
working directory for assets. Once a library opens, relative references
inside it start at the directory that contains its source file. Changes to
the asset directory apply to subsequent loads. The setter does not change
the working directory, Lua module search, save files or existing resources.

### C and Rust hosts

Each context has its own asset directory. By default, a standalone native game
uses the executable directory. A managed or exported game uses the content
directory selected by its launcher. On Windows, game paths use UTF-8. Native
host executables that load non-ASCII file paths through raylib must enable
the UTF-8 process code page. The CLI and bundled
launchers enable it. Use `mv_context_create_with_game_dir` or
Rust `Game::with_game_dir` to select an explicit host directory.

In C, use `mv_set_assets_dir` and `mv_get_assets_dir` to configure the context.
Use `mv_asset_source_open_for_game` for metadata and
`mv_image_load_for_game`, `mv_font_load_for_game`,
`mv_font_load_codepoints_for_game`, `mv_sound_load_for_game` and
`mv_music_load_for_game` for platform resources. `mv_resolve_asset_path`
also fills a caller-owned path buffer for custom loaders. C path strings are
NUL-terminated.

In Rust, use `Game::set_assets_dir`, `Game::assets_dir` and
`Game::reset_assets_dir`. Use the game’s `load_asset` for metadata and
`load_visual_asset` for an image, textured atlas or FPG. The game also has
`load_image`, `load_font`, `load_font_glyphs`, `load_sound` and
`load_music`. These adapters use the same window, audio and resource ownership
rules as their corresponding resource constructors.

For native C and Rust projects, `assets.directory` in `malvado.toml` sets the
initial asset directory when launched with `malvado run`. The path is relative
to the project root. Code can replace it with `mv_set_assets_dir` or
`Game::set_assets_dir`. Resetting with `mv_set_assets_dir(ctx, NULL)` or
`Game::reset_assets_dir()` restores the game directory; it does not restore the
manifest directory.

Context-free APIs such as `mv_asset_source_open` and Rust `Source::open`
use their explicit paths. Tooling can continue to use working-directory-relative
paths with those APIs.

### Migrating a game

For Lua assets previously relative to the checkout, remove the checkout prefix.
For example, an entry script at `examples/audio/main.lua` can load its local
tone with `load_sound("tone.wav")`. For C and Rust, switch gameplay code to the
context-aware loaders to opt into game-relative paths. Keep any files needed
by an export inside the project. A Lua file launched directly can use
`require` to find Lua modules beside the entry script before the standard
filesystem search.
