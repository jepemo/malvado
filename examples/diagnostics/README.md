# Runtime diagnostics examples

These Lua examples show runtime logs, copied counters, and native resource
lifetime. Build Malvado first. Run the commands below from the repository root.

```sh
./build/malvado run examples/diagnostics/logging.lua
./build/malvado run examples/diagnostics/dashboard.lua
./build/malvado run --headless examples/diagnostics/dashboard.lua
./build/malvado run examples/diagnostics/resources.lua
./build/malvado run --headless examples/diagnostics/resources.lua
```

The logging example emits trace, debug, info, warning, and error records. It
changes the threshold while running and shows that `off` filters log records;
`pcall(error, ...)` catches a Lua error instead. Logs go to stderr.

The dashboard creates running, sleeping, and frozen processes. It leaves one
message queued and draws retained text at 5 FPS. On a window, the text remains
visible between updates. Headless mode prints counters instead of drawing.

The resource example loads the shared red PNG as a native image. A Lua table
keeps the handle alive, and the draw command also retains it. The example runs
full Lua collection before loading and after dropping both references. Window
resource counts are omitted in headless mode because there is no window adapter.
The image is original Malvado artwork and is licensed under Apache 2.0.
