# MOD2.1 native profile verification

## Link and runtime measurements

Measurements used macOS arm64, Apple Clang 21 and Release builds. The MOD1
base was `72125fa`. `ar -t` and Apple linker maps (`cc -Wl,-map,<path>`)
showed one scheduler per executable. The process-only fixture linked the
scheduler and path helpers. The selected fixture added graphic, animation,
collision, process graphics and its context constructor. Neither selective
fixture linked presentation, assets or raylib.

| Release archive | MOD1 bytes | MOD2.1 bytes |
| --- | ---: | ---: |
| Standard core | 94,424 | 99,456 |
| Process-only | 37,200 (private) | 38,240 (installed) |
| Process graphics | — | 33,664 |

The two extra installed archives add 71,904 bytes before compression, on top
of the 5,032-byte increase in the standard archive. These are archive sizes,
not SDK package or executable sizes. Before the final plan validation checks,
the scheduler fixture linked against standard core measured 113,280 bytes on
MOD1 and 114,080 bytes with MOD2.1. The same fixture using the selective process
constructor measured 73,280 bytes. The selected collision fixture measured
94,272 bytes; it runs different work and is not a direct size comparison.

The paired draw benchmark compared the standard profile before the final plan
validation checks. Six workloads did the same work on both builds. Median
candidate minus baseline time per frame ranged from −3.90 to +3.85 microseconds.
This sample does not establish a speed change. The allocation probe recorded
one more allocation, 50 more requested bytes and 48 more peak usable bytes
per context in each workload. Both builds had zero tracked live bytes after
destruction. The standard profile allocates a separate presentation block;
this is not a per-process cost.

```sh
python3 tools/benchmarks/process-draw/run.py --build-dir "$TMPDIR/opencode/mod2-112-benchtime" --baseline 72125fa --rounds 6
python3 tools/benchmarks/process-draw/run.py --build-dir "$TMPDIR/opencode/mod2-112-bench" --baseline 72125fa --rounds 6 --allocation-probe
```

## Checks and limits

- `mise run test-c`: 107/107. `mise run test-headless`: 246/246. The installed
  C test checks the selective SDK before and after relocation. It runs both
  native profiles and rejects linking the selected profile with standard core.
- `mise run test-rust` (Debug and Release) and `mise run test-rust-cli` passed,
  including the relocated SDK, ABI checks and desktop exports.
- All 71 Debug visual tests passed, with the resize test run separately on
  the external display in the final check. The same graphical options
  (`-DMALVADO_VISUAL_TESTS=ON -DMALVADO_TEST_NULL_AUDIO=ON`) with
  `-DCMAKE_BUILD_TYPE=Release` passed 75 CTest checks plus the separate
  resize test:

  ```sh
  cmake --build build-visual-release --config Release --parallel
  ctest --test-dir build-visual-release -C Release -R '^visual_|^installed_core_sdk$|^c_composition$|^c_process_(only|graphics_profile|boundary)$' -E '^visual_window_resize$' --output-on-failure
  build-visual-release/window-resize-visual-test "$PWD/tests/window_resize_visual.lua"
  ```

  `visual_window_resize` also failed on the built-in Retina display.
  A debugger reproduced it on both `72125fa` and MOD2.1: the test compares
  a 200×140 logical window with a 400×280 framebuffer and misses the first
  resize. The isolated Debug test passed 10/10 on both builds on a 2560×1440
  external display. The focused SDK, composition and renderer checks passed
  after review fixes.
- Android: NDK `27.2.12479018`, `-DANDROID_ABI=arm64-v8a`,
  `-DANDROID_PLATFORM=android-28`, `-DCMAKE_BUILD_TYPE=Release`,
  `-DMALVADO_BUILD_CLI=OFF`. Built `malvado-android-game`,
  `malvado_process_core` and `malvado_process_graphics`. Installed the
  `AndroidRuntime` component, including Malvado, Lua, raylib and cJSON notices.
  The installed host CLI produced a Release Lua APK, verified with
  `tools/test_android_export.py --cli <installed-cli> --runtime-sdk <runtime> --android-sdk <sdk> --work <work> --package-only --release`.
  No Android runtime execution or native C/Rust APK export was verified here.
- Linux and Windows were not run locally.
