# DIV and the BennuGD family

Status: research snapshot, 2026-12-01. The API candidate catalog and upstream manifest pin the reviewed snapshots: BennuGD classic `d49f71891f38db9bbf08c0f6f0002007f564a03c`, BennuGD2 `baf8dc1b744d47dae58fc20c139dd44656907911`, and DIV research source `77556912335d0a1b0efea855d4eb2490cf382128`. This compares historical language/API evidence. It does not promise compatibility or select a Malvado API.

## Scope and observations

**Do not collapse the three references.** DIV Games Studio is the historical point of comparison; BennuGD classic and BennuGD2 are separate source projects and pinned snapshots, not interchangeable labels for DIV. Their exported declarations and runtime source differ. For example, the classic and BennuGD2 instance sources both maintain ID, type and priority indexes and clamp priority to `-32768..32767`; classic uses 32-bit priority values in the inspected implementation, while BennuGD2 uses 64-bit declarations for several counters and priority values. This is evidence that even a shared-looking runtime concept has version-specific implementation details, not evidence that the full runtime semantics are identical.

The source inspection was deliberately bounded. In classic `core/bgdrtm/src/instance.c` and BennuGD2 `core/bgdrtm/instance.c`, I verified priority clamping and the priority-list/index structures. Their runtime `sysprocs.c` and `sysprocs_p.h` files were also fetched, but the inspected exports are not by themselves a complete execution contract. That evidence does not establish exact `PROCESS`/`FRAME` resume timing, wait/return behavior, kill/signal cleanup, scheduling order in all cases, or equivalence to DIV. A historical keyword is not proof of shared behavior.

The candidate catalog preserves 492 BennuGD classic and 616 BennuGD2 function/overload declarations from its specific export-header sets. Those counts are inventories, not semantic coverage. The DIV revision is recorded as research rather than a complete extracted API inventory. Keep that existing catalog intact and treat each declaration as a candidate, not an approved Malvado API.

## Limitations and use in Malvado

DIV runtime/help coverage remains incomplete. The checked BennuGD runtime files provide only narrow process implementation observations; they do not prove process timing or ownership compatibility. The classic/BennuGD2 header declarations still need per-symbol review for argument meaning, units, defaults, errors, side effects and runtime behavior. Fénix and third-party modules are not included as a complete pinned comparison. Never infer parity from spelling or counts.

Use the [candidate families](api-candidates.md) and [machine-readable catalog](../../api/catalog.json) to select a concrete game need, then compare it with Malvado's current [API compatibility tracking](../../api/compatibility.md) and language docs. Malvado's [process-centered architecture](../architecture/modular-architecture.md), [input](../gameplay/input.md), [visual effects](../graphics/visual-effects.md), and [runtime protocol](../tools/runtime-protocol.md) proposals are the canonical places for future work. Preserve one Malvado scheduler and existing ownership rules; historical process vocabulary does not establish those contracts.

Option: reuse a selected historical operation's name only after its real behavior and current C/Lua/Rust use case are checked. Reject wholesale copying of either export set and any claim of DIV compatibility without original help/runtime evidence mapped to behavior. No feature or compatibility level is selected.

## Sources

- [Pinned catalog and its coverage notes](api-candidates.md#reference-coverage-and-gaps); [pinned upstream manifest](../../api/upstream-manifest.json); [catalog reproduction guide](../../api/upstream.md).
- BennuGD classic [`instance.c`](https://github.com/SplinterGU/BennuGD/blob/d49f71891f38db9bbf08c0f6f0002007f564a03c/core/bgdrtm/src/instance.c), [`sysprocs.c`](https://github.com/SplinterGU/BennuGD/blob/d49f71891f38db9bbf08c0f6f0002007f564a03c/core/bgdrtm/src/sysprocs.c), and [export declarations](https://github.com/SplinterGU/BennuGD/tree/d49f71891f38db9bbf08c0f6f0002007f564a03c/modules).
- BennuGD2 [`instance.c`](https://github.com/SplinterGU/BennuGD2/blob/baf8dc1b744d47dae58fc20c139dd44656907911/core/bgdrtm/instance.c), [`sysprocs.c`](https://github.com/SplinterGU/BennuGD2/blob/baf8dc1b744d47dae58fc20c139dd44656907911/core/bgdrtm/sysprocs.c), and [export declarations](https://github.com/SplinterGU/BennuGD2/tree/baf8dc1b744d47dae58fc20c139dd44656907911/modules).
- [DIV source revision recorded in the manifest](../../api/upstream-manifest.json). This note does not claim that revision is a complete runtime or API catalog.
