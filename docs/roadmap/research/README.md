# Research index

Status: research only. These notes record upstream observations and possible
questions for Malvado. They do not select features, dependencies, or API
contracts. Snapshot date for the new notes: 2026-12-01.

## Notes

- [DIV, BennuGD, and BennuGD2](bennugd.md) — language lineage, pinned API
  snapshots, and gaps in the comparison.
- [Halley](halley.md) — code-first C++ engine architecture and selected tools.
- [Crown](crown.md) — Lua workflow, compiled resources, editor/runtime boundary,
  and tooling protocol.
- [Bevy](bevy.md) — Rust plugin architecture, reflection, remote control, and
  rendering/gameplay systems.
- [API candidate catalog](api-candidates.md) — pinned call inventory and
  candidate families.
- [Modular architecture experiments](modular-architecture-experiments.md).
- [Physics libraries](physics-libraries.md).

## Research note template

Use this structure for future comparative notes. Pin the source to a release
or full commit SHA. State when it was checked. Separate source-backed
observations from Malvado options and recommendations. Mark unverified items
as unknown; do not infer missing behavior from a project summary.

```markdown
# Subject

Status: research snapshot, YYYY-MM-DD. Sources: project/release and full pinned
revision(s). This is not a Malvado specification or selection.

## Scope and sources
List primary upstream files, pinned URLs, and what was checked.

## Observations
Summarize only claims supported by those sources.

## Limitations and unknowns
List evidence not checked, platform/deployment gaps, and semantic uncertainty.

## Malvado options and rejections
Explain plausible options, trade-offs, rejected fits, and why none is a decision.

## Use cases and canonical proposals
Link concrete game needs and current canonical Malvado proposals.

## Sources
Use stable release or commit URLs and record access date.
```

## Malvado reference points

- [Pinned API candidate catalog](api-candidates.md), [generated API
  inventory](../../api/inventory.md), and [API compatibility tracking](../../api/compatibility.md).
- [Modular architecture](../architecture/modular-architecture.md),
  [property metadata](../architecture/property-metadata.md),
  [runtime concurrency](../architecture/runtime-concurrency.md), [runtime protocol](../tools/runtime-protocol.md),
  [diagnostics](../tools/diagnostics.md), [GUI](../tools/gui.md),
  [live editing](../tools/live-editing.md), and [scenes and prefabs](../assets/scenes-and-prefabs.md).
- Existing related domain links include [audio candidate #40](../README.md#issue-to-topic-migration-map),
  [input candidate #42](../README.md#issue-to-topic-migration-map), and
  [visual effects](../graphics/visual-effects.md). These issue references do
  not imply accepted scope.
- Canonical candidates include [input](../gameplay/input.md),
  [audio](../gameplay/audio.md), [timelines](../gameplay/timelines.md),
  [localization](../gameplay/localization.md), [observers](../gameplay/observers.md),
  and [external tool integration](../tools/external-tool-integration.md).
  Research should link back to these proposals when relevant; proposals link
  to evidence without treating research as approval.
- Read concurrency work with [runtime concurrency](../architecture/runtime-concurrency.md),
  [observers](../gameplay/observers.md), [asset collections](../assets/asset-formats.md),
  and the [runtime protocol](../tools/runtime-protocol.md). Async loading and
  notifications do not imply parallel game-process execution.
