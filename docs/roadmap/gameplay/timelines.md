# Timelines and coordinated actions

For current runner timing and diagnostic counter limits, see the
[diagnostics proposal](../tools/diagnostics.md) and
[delivered diagnostics guide](../../api/diagnostics.md).

Status: future proposal; coordinate with pending issue #41 (timing), including
its T5 timeline milestone. This page does not expand that issue's scope.

A cutscene may need to move a character, wait, play audio, and trigger dialogue
at known times. A timeline could represent those events, while ordinary
cooperative process code can already express sequential behavior. Prefer code
for behavior that needs branching or responds to gameplay; consider timelines
for authored synchronization and scrubbing.

Provisional sketch: `timeline.play("opening")`. This is not a current API.
Open questions include time units, pause/skip, deterministic tick alignment,
parallel tracks, process cancellation, event ordering, and serialization.
Dependencies include stable audio and animation contracts. Do not duplicate
the process scheduler or imply editor tooling. Test interruption and cleanup.
