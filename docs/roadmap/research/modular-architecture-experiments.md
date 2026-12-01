# MOD0 #92: Modular architecture experiments

This document records measured evidence from the issue branch at
`dc29da8ea3834839774d5ed46b6121601d8115e2`. It is an experiment report, not an
architecture proposal. All builds and temporary experiment outputs were kept
outside the repository.

## Host and method

- Host: macOS 26.6.2, Darwin 25.6.0, arm64 Apple M2 Pro.
- Compiler: AppleClang 21.0.0 (`clang-2100.1.1.101`); CMake 3.31.6;
  Python 3.11.16.
- CMake Release flags: `-O3 -DNDEBUG`. No explicit target architecture was
  set. Outputs are arm64 Mach-O.
- Build root: `/var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92`.
- All configure and build times below are wall-clock times from `/usr/bin/time
  -p`; parallel build times include the normal CMake target graph. They are
  single-run measurements, not benchmarks.

The reproducible baseline commands below run from the repository root. They
use fresh build directories. CMake downloads the pinned Lua, cJSON, and raylib
sources for configurations that need them.

## Fresh Release baselines

### C-only core

Configure and build:

```sh
cmake -S . -B /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/c-only \
  -DCMAKE_BUILD_TYPE=Release \
  -DMALVADO_BUILD_LUA=OFF -DMALVADO_BUILD_RAYLIB=OFF \
  -DMALVADO_BUILD_ASSETS=OFF -DMALVADO_BUILD_CLI=OFF \
  -DCMAKE_INSTALL_LIBDIR=lib
cmake --build /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/c-only \
  --config Release --parallel
ctest --test-dir /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/c-only \
  -C Release --output-on-failure
```

Results: configure 1.09 s; build 2.35 s; all 102 CTest tests passed in 25.72 s.
Options confirmed Lua, raylib, assets and CLI off. The build still includes the
headless platform target selected by CMake when raylib is off. The
`libmalvado_core.a` archive is 84,544 bytes. The message consumer executable is
110,320 bytes, Mach-O arm64, and `otool -L` lists only
`/usr/lib/libSystem.B.dylib`.

### Lua headless runtime

Configure and build:

```sh
cmake -S . -B /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/lua-headless \
  -DCMAKE_BUILD_TYPE=Release \
  -DMALVADO_BUILD_LUA=ON -DMALVADO_BUILD_RAYLIB=OFF \
  -DMALVADO_BUILD_CLI=OFF
cmake --build /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/lua-headless \
  --config Release --parallel
ctest --test-dir /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/lua-headless \
  -C Release --output-on-failure
```

Results: successful configure 3.34 s; build 4.40 s; all 233 CTest tests passed
in 32.49 s. Lua is enabled, raylib and CLI are disabled, and assets are enabled
by the existing default because Lua is enabled. `libmalvado_core.a` is 84,544
bytes, `libmalvado_assets.a` is 83,560 bytes,
`libmalvado_platform_headless.a` is 36,000 bytes,
`libmalvado_lua_binding.a` is 295,416 bytes, and `malvado-run` is 584,072
bytes. `otool -L malvado-run` lists only `libSystem`.

The first configure attempt used `-DFETCHCONTENT_FULLY_DISCONNECTED=ON` in a
new build directory. CMake reported missing cJSON and Lua sources and failed
generation. The successful configure above omits that option, so FetchContent
can obtain its declared dependencies. This is a setup correction, not a source
failure.

### Standard graphical runtime

Configure and build:

```sh
cmake -S . -B /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/graphical \
  -DCMAKE_BUILD_TYPE=Release -DMALVADO_BUILD_CLI=OFF \
  -DMALVADO_VISUAL_TESTS=ON -DMALVADO_TEST_NULL_AUDIO=ON
cmake --build /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/graphical \
  --config Release --parallel
ctest --test-dir /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/graphical \
  -C Release -R '^visual_' --output-on-failure
```

Results: configure 50.77 s; build 13.77 s. CLI was off to avoid the host Rust
CLI. Lua and assets were on, and raylib 6.2 was fetched and built. CMake
reported GLFW on Cocoa, `GRAPHICS_API_OPENGL_33`, and miniaudio as the audio
backend. The test option defines `MA_ENABLE_ONLY_SPECIFIC_BACKENDS` and
`MA_ENABLE_NULL`, selecting miniaudio's null audio backend for this test build;
this is not the distribution audio configuration. At runtime raylib reported
the Cocoa/GLFW desktop backend and an Apple M2 Pro OpenGL 4.1 Metal driver.

The graphical visual CTest selection ran 65 tests: 63 passed, 2 failed.
`visual_sleep_freeze` timed out at its 15-second test limit, including on an
individual rerun. `visual_image` segfaulted, including on an individual rerun.
The other visual tests passed, including C game/window, Lua graphics, image
animation and C example coverage. Both failures also ran in the Debug
cross-check below.

Archive and executable sizes: `libmalvado_core.a` 84,544 bytes,
`libmalvado_platform_raylib.a` 64,808 bytes, raylib's static library 2,442,120
bytes, and `example-c-catch` 1,598,592 bytes. `otool -L example-c-catch` listed
libSystem and the expected Apple graphics/window frameworks (OpenGL, Cocoa,
IOKit, QuartzCore, CoreFoundation, AppKit, CoreGraphics, CoreServices,
Foundation and libobjc). These are dynamically linked system frameworks; the
engine and raylib archives are linked statically.

## Runtime and lifecycle checks

### Debug cross-check

Release uses `-DNDEBUG`. Some C fixtures place required actions inside
`assert()`, so Release results alone do not verify their behavior. For example,
`tests/visual_host.c` issues signals inside assertions and `tests/image_visual.c`
opens the window inside an assertion. Those calls are omitted in Release,
consistent with the timeout and crash. Neither fixture was changed.

Using the same host and dependency sources, Debug passed **102/102 C**,
**233/233 Lua headless**, and **65/65 visual** tests, including both fixtures
that failed in Release. The Debug visual run took 58.65 s. Commands:

```sh
# p is the build root above; reuse sources from the graphical Release build.
d="$p/graphical/_deps"
cmake -S . -B "$p/c-only-debug" -DCMAKE_BUILD_TYPE=Debug \
  -DMALVADO_BUILD_LUA=OFF -DMALVADO_BUILD_RAYLIB=OFF \
  -DMALVADO_BUILD_ASSETS=OFF -DMALVADO_BUILD_CLI=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake -S . -B "$p/lua-headless-debug" -DCMAKE_BUILD_TYPE=Debug \
  -DMALVADO_BUILD_RAYLIB=OFF -DMALVADO_BUILD_CLI=OFF \
  -DFETCHCONTENT_SOURCE_DIR_LUA="$d/lua-src" -DFETCHCONTENT_SOURCE_DIR_CJSON="$d/cjson-src"
cmake -S . -B "$p/graphical-debug" -DCMAKE_BUILD_TYPE=Debug \
  -DMALVADO_BUILD_CLI=OFF -DMALVADO_VISUAL_TESTS=ON -DMALVADO_TEST_NULL_AUDIO=ON \
  -DFETCHCONTENT_SOURCE_DIR_RAYLIB="$d/raylib-src" \
  -DFETCHCONTENT_SOURCE_DIR_LUA="$d/lua-src" -DFETCHCONTENT_SOURCE_DIR_CJSON="$d/cjson-src"
for profile in c-only-debug lua-headless-debug; do
  cmake --build "$p/$profile" --parallel
  ctest --test-dir "$p/$profile" -C Debug --output-on-failure --quiet
done
cmake --build "$p/graphical-debug" --config Debug --parallel
ctest --test-dir "$p/graphical-debug" -C Debug -R '^visual_' --output-on-failure
```

### Examples and ownership

The C-only full suite includes `c_messages_example`, `c_process`,
`c_process_handle`, `c_termination_reason`, `c_query_allocation`, and
`c_alpha7_lifecycle`; all passed. A direct run of the existing C messages
consumer completed with exit status 0 and printed:

```text
Received ping
```

The example's code creates a context, spawns the receiver, sends a copied
`ping` payload, checks queue count, steps one tick, checks receipt, and destroys
the context. Thus it demonstrates spawn, send, step, receive and termination
without a new harness.

The Lua headless full suite passed its lifecycle and failure-path tests,
including `process_lifecycle` (retained Lua handle behavior),
`lua_handle_shutdown`, `lua_native_handle_shutdown`,
`lua_start_failure_cleanup`, and the `close_failure*` tests. The graphical
suite also passed its host and visual app startup tests, except for the two
failures reported above. No owner-thread race or cross-thread claim was tested
by these runs.

I also started the C `Catch!` example as a real graphical process, let it run
for three seconds, then sent SIGTERM. Raylib reported successful display and
GL initialization at 640 x 360; the process stayed alive until the deliberate
termination. This bounds a real launch and render-loop startup but does not
verify score, controls, or a full game session. The visual tests cover the
available automated rendered behavior.

## Link and source-boundary experiment

No production target or source was changed. The experiment extracts the
existing `src/core/animation.c` as a standalone static archive and links the
existing unit test directly against it:

```sh
mkdir -p /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split
clang -std=c11 -O3 -Isrc/include -c src/core/animation.c \
  -o /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/animation.o
ar rcs /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/libmalvado_animation.a \
  /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/animation.o
clang -std=c11 -O3 -Isrc/include tests/animation.c \
  /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/libmalvado_animation.a \
  -o /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/animation-test
/var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/animation-test
nm -u /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92/animation-split/animation.o
```

Results: the animation unit test exited 0; the archive is 2,144 bytes, and the
test executable is 34,960 bytes. `nm -u` shows only `_free`, `_malloc`, and
`_memcpy` as animation object dependencies. `otool -L` on the test executable
shows only libSystem. This demonstrates that animation logic can be built and
tested without linking the engine core. It does not show that the animation
archive would reduce a normal game executable by the size of the archive; the
baseline and standalone executables have different link inputs.

The current CMake target lists animation, process scheduling, collision,
camera, graphic and context code as members of one `malvado_core` static
archive. Symbol inspection gives a concrete coupling boundary:

- `process.c.o` has unresolved references to animation functions, collision
  queries and movement, camera operations, graphic constructors, text
  operations, scheduler sorting, random bytes, and allocator/string functions.
  These are all referenced from the same translation unit as process/scheduler
  APIs. For example, `nm -u .../CMakeFiles/malvado_core.dir/src/core/process.c.o`
  includes `_mv_animation_sample`, `_mv_collision_overlap`, `_mv_camera_clip`,
  `_mv_graphic_rect`, `_mv_text_create`, and `_malvado_schedule_sort`.
- `context.c.o` references `_malvado_path_absolute`,
  `_malvado_path_executable_directory`, and `_malvado_path_join`, as well as
  clock and process-manager functions. The current context therefore owns path
  resolution in its implementation dependencies.

The source inspection agrees with the link evidence: a useful scheduler-only
target cannot be obtained just by moving `process.c` to another archive. Its
object still pulls these referenced implementations. Running
`nm "$p/c-only/example-c-messages"` found definitions for `_mv_animation_sample`,
`_mv_collision_overlap`, `_mv_camera_clip`, `_mv_graphic_rect`, and
`_mv_text_create` in the final consumer. The experiment does not
prove that all those APIs must remain in one translation unit; it identifies
the existing object-level coupling. Animation is the one representative pure
unit tested independently here.

## Storage observation and limits

No data layout or production code changed, so the storage delta for this
experiment is zero by construction. A C compiler record-layout dump measured
`sizeof(Process)` as 464 bytes on this arm64 host, using:

```sh
clang -std=c11 -I src/include -I src/core \
  -Xclang -fdump-record-layouts -fsyntax-only src/core/process.c
```

This is a compiler-layout observation, not a heap or scheduler benchmark. It
does not quantify allocation overhead, cache behavior, or a hypothetical
layout change. No performance or scheduler-efficiency claim follows from it.

## Smallest useful next experiment

Use the current symbol findings to build a disposable CMake prototype with a
small scheduler-only consumer. Move only the APIs and helper dependencies that
the consumer demonstrably needs behind a separate archive boundary, then
compare its link map and executable dependencies with this baseline. Keep
process storage unchanged for that first experiment, and run the existing
process lifecycle, stale-handle, failure-cleanup, and message-consumer tests
against both links. This report does not select or recommend a production
architecture.

## Cleanup and verification notes

Temporary artifacts remain under
`/var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92`. They are
not repository files. They can be removed with:

```sh
rm -rf /var/folders/6z/cq3n4gfj07s0th8p4z8pr4qm0000gn/T/opencode/mod0-92
```

`mise run clean-builds` does not remove these external experiment artifacts.

## Follow-up #109: Corrected visual baseline

On `main` at `8091805`, the Release visual suite still passed only 63 of 65
tests. A focused rerun confirmed that `visual_sleep_freeze` reached its
15-second limit and `visual_image` ended with a segmentation fault. Source
inspection showed that `assert()` enclosed the snapshot and process signals in
the first fixture, and the window open and draw calls in the second. Release
omitted these calls. The audit also found a capture check in the C timing
fixture that Release omitted.

The two fixtures now run the required operations before checking their results.
The three fixtures use a test-only check that reports the file, line, and
failed condition in both build types. The compiler command database confirmed
that Release still used `-DNDEBUG` and Debug did not. As a negative check, both
fixtures reported the argument error when run without a Lua script. The timing
fixture reported a capture error when given a path in a missing directory.
These checks failed as expected in both build types.

Host: macOS 26.6.2 arm64 (Apple M2 Pro), AppleClang 21.0.0, CMake 3.31.6,
raylib 6.2 with GLFW/Cocoa, and miniaudio's null backend for visual tests.

| Profile | Debug | Release |
| --- | ---: | ---: |
| Visual (`^visual_`) | 65/65 | 65/65 |
| C-only (full profile) | 102/102 | 102/102 |
| Lua headless (full profile) | 233/233 | 233/233 |

These runs cover macOS only. The CLI was off to match the MOD0 baseline, so
the counts do not include CLI-dependent tests. The visual suite did not test a
physical audio device.

Commands from the repository root, reusing the dependency sources from MOD0:

```sh
p="$TMPDIR/opencode/issue-109"
d="$TMPDIR/opencode/mod0-92/graphical/_deps"
for config in Release Debug; do
  cmake -S . -B "$p/visual-$config" -DCMAKE_BUILD_TYPE="$config" \
    -DMALVADO_BUILD_CLI=OFF -DMALVADO_VISUAL_TESTS=ON -DMALVADO_TEST_NULL_AUDIO=ON \
    -DFETCHCONTENT_SOURCE_DIR_RAYLIB="$d/raylib-src" \
    -DFETCHCONTENT_SOURCE_DIR_LUA="$d/lua-src" -DFETCHCONTENT_SOURCE_DIR_CJSON="$d/cjson-src" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  cmake --build "$p/visual-$config" --config "$config" --parallel
  ctest --test-dir "$p/visual-$config" -C "$config" -R '^visual_' --output-on-failure

  cmake -S . -B "$p/c-only-$config" -DCMAKE_BUILD_TYPE="$config" \
    -DMALVADO_BUILD_LUA=OFF -DMALVADO_BUILD_RAYLIB=OFF -DMALVADO_BUILD_ASSETS=OFF \
    -DMALVADO_BUILD_CLI=OFF -DCMAKE_INSTALL_LIBDIR=lib
  cmake -S . -B "$p/lua-headless-$config" -DCMAKE_BUILD_TYPE="$config" \
    -DMALVADO_BUILD_LUA=ON -DMALVADO_BUILD_RAYLIB=OFF -DMALVADO_BUILD_CLI=OFF \
    -DFETCHCONTENT_SOURCE_DIR_LUA="$d/lua-src" -DFETCHCONTENT_SOURCE_DIR_CJSON="$d/cjson-src"
  for profile in c-only lua-headless; do
    cmake --build "$p/$profile-$config" --config "$config" --parallel
    ctest --test-dir "$p/$profile-$config" -C "$config" --output-on-failure
  done
done
mise run clean-builds
```

For the reproduction on `main`, use the same visual Release configure and
build commands, then run the full visual selection with `--quiet`. The focused
rerun used:

```sh
ctest --test-dir "$p/visual-Release" -C Release \
  -R '^visual_(sleep_freeze|image)$' --output-on-failure
```
