# Lua runner startup and shutdown

`malvado_run(argc, argv)` accepts `RUNNER [--headless] SCRIPT [-- GAME_ARGS...]`.
Place `--` after the script to pass arguments to the game. The runner copies
the following strings into the Lua state before loading the script. It does
not take ownership of the caller's strings. The command-line runner and the
packaged Lua launcher use this function. A C host can call it again after it
returns, but must not call it while another runner is active.

The runner returns `0` when the script and any game run complete without a recorded failure. It returns `1` for context or Lua state creation failure, Lua initialization failure, an uncaught script or configuration error, window creation failure, initializer failure, process failure, or a reported process close failure. It returns `2` for invalid runner arguments or a nested runner call. Both headless and windowed runs use these status rules. Headless runs do not open a window.

The runner reports uncaught Lua errors and initialization failures on standard error. A non-string error is reported as `non-string error`. An error with a `nil` value is reported as `<no error object>`. API argument and configuration errors are Lua errors; a script can catch them and retry before startup. A failure to open the window, an initializer failure, a process error, or a process close error records a failed run even if game code catches the Lua error. Game code that catches an error is responsible for reporting it. Lua prints a warning on standard error when a finalizer (`__gc`) fails or a script calls `warn()`. The warning starts with `Lua warning:` and does not change the exit status. Call `warn("@off")` to hide warnings and `warn("@on")` to show them again.

The runner creates a context, then a Lua state. It prepares Lua libraries and Malvado modules in a protected call before it loads the entry script. If a step fails, it does not run later startup steps. When startup or execution ends, it destroys the context, cleans the remaining binding processes, closes Lua, and closes any opened audio device and window. Each acquired object is released once. Context-owned resource references are released during context destruction; explicit retained references can outlive it. A later run starts with a new context and Lua state.

The [Lua process guide](lua-processes.md) describes the two entry forms. `lua_start_injection`, `lua_start_failure_cleanup`, `lua_start_cleanup`, `lua_start_parity`, and the close-failure tests check the failure and cleanup paths. The graphics build runs the startup injection test too.
