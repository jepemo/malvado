# E0.1 retained-window feasibility experiment

This temporary branch supports issue #135. Do not merge it. The workflow file
on this branch only runs the cleanup experiments when manually dispatched.

## Cleanup without a renderer

- macOS arm64: three cycles with a stand-in C host embedding stock Lua 5.4.
  Children spawned by `os.execute` and `io.popen` inherited the generation's
  process group. The host left that group after closing the Lua VM, the
  supervisor confirmed that the group and the two children were gone, and the
  host responded from the same PID. The host was not a session leader.
- Windows x64: three cycles with the headless Malvado runner inside a Job.
  Direct `os.execute` and `io.popen` each created a child and grandchild. The
  supervisor confirmed membership, terminated every other member, waited for
  them, checked that only the host remained, and received a host reply.
  See [native Windows CI](https://github.com/jepemo/malvado/actions/runs/52760100017).
- Linux x64: the same stock-Lua process-group probe passed all three cycles.
  See the [combined Linux and Windows check](https://github.com/jepemo/malvado/actions/runs/52761722388)
  for the hosted rerun.

These are bounded cases for descendants inside the supervised group or Job.
They do not cover processes that escape containment, Windows handle failures,
additional asynchronous native work, or Unix terminal job-control transitions.

## Two Lua sessions in one macOS window

Run in a disposable checkout of this branch on a logged-in macOS desktop:

```sh
git apply tests/e01_graphical_probe/retained-window.patch
cmake -S . -B build-probe -DCMAKE_BUILD_TYPE=Debug -DMALVADO_BUILD_CLI=OFF -DMALVADO_TEST_NULL_AUDIO=ON
cmake --build build-probe --config Debug --target malvado-run --parallel
swiftc tests/e01_graphical_probe/WindowProbe.swift -o build-probe/window-probe
python3 tests/e01_graphical_probe/verify.py compatible compatible compatible initialization game cleanup
mise run clean-builds
```

The patch is a throwaway macOS-only harness. It uses private inherited pipes,
handles the reload request on the owner thread after drawing, and waits for
confirmed descendant cleanup before starting the second VM and context. It
supports one compatible replacement per host. The fixtures intentionally use
silence to exercise audio resource lifetime without audible playback.

Two batches of three runs passed on Apple M2 Pro/macOS 26.6.2. Each retained its WindowServer ID,
process ID, and GLFW position and size (150, 200; 600 × 360). Each changed the
sampled game render target from a red rectangle on the left to a blue rectangle
on the right. The context identity changed and the new Lua VM did not see the
old globals. The tracked textures, fonts, sound samples, voices, music streams,
render targets and shader returned to zero at teardown. The old Lua-launched
child was gone before the second session started. Request to the third new
rendered frame was 55.8–66.6 ms (median about 63 ms); this excludes E0's watcher,
debounce and validation and is not a save-to-screen comparison.

In each batch the harness also forced one block during initialization, one
during a game tick and one during Lua finalization. A 250 ms test deadline for the missing acknowledgment or
cleanup completion triggered a full process-group kill and reap before a fresh
host completed the replacement. This does not propose a production timeout.

No CLI or production runtime behavior changed. The experiment does not yet
verify interactive Linux or Windows windows, focus/monitor behavior, all input
and callback state, settings changes, or a responsive idle window. The patch
is not an implementation of `malvado run --watch`.
