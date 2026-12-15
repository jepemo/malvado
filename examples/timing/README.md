# Timing examples

Run from this directory with `malvado run traffic-lights.lua` (or replace the
file name). No assets are required.

- **Traffic Lights:** Two independent signals show red for five seconds and
  green for 1.5 seconds. Each draws only when its state changes.
- **Weapon Cooldown:** Move with the arrow keys. Hold Space to fire every
  500 simulation milliseconds. The first shot is available immediately.
- **Countdown Challenge:** Space pauses and resumes the shared countdown.
  R restarts it. The timer outlives the process that created it.
- **Timing Playground:** Run `malvado run --headless timing-playground.lua`.
  Two processes at different activation rates wait for 100 ms and print their
  actual resume tick and delta. The assertions use game ticks; the reported
  wall time is only a measurement.

Pass `-- --smoke` after the script name to run a bounded check of the first
three examples. You can combine this with `--headless`.

The [timing API](../../docs/api/timing.md) shows the native continuation and
Rust future patterns. The checked [C fixture](../../tests/timing.c) and
[Rust fixture](../../bindings/rust/malvado/tests/timing.rs) exercise the
same operations with manual ticks.
