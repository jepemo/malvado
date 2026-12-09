# Compatibility profiles and matrix

Status: proposal. No compatibility with a new runtime is certified.

The first 2.0 release covers delivered capabilities with completed C/Lua/Rust
alignment, CLI and platform verification. Historical profiles are comparison
inputs, not a promise to implement their union. Further APIs are reviewed in the
[future candidate catalog](../roadmap/research/api-candidates.md).

Breaking changes within 2.x remain possible until the owner explicitly requests
a compatibility freeze. A candidate API review records that release's contracts;
it does not freeze all future releases. Approved changes need clear reasons,
updated contracts/tests/docs, migration notes and native ABI/SDK mismatch checks.
No 1.0 source/API compatibility is required. External format fidelity is a separate
per-format decision. See the [version plan](../versions/README.md).

For the modern Lua fade unit change, see
[Migrate modern Lua fades from ticks](fades.md#migrate-modern-lua-fades-from-ticks).

## Historical gameplay utility review

The delivered 2D math and process movement subset is specified in the
[gameplay math reference](gameplay-math.md). This review does not promise
compatibility with the complete BennuGD/DIV utility families.

| Historical family | Malvado 2 treatment | Exclusions and evidence |
| --- | --- | --- |
| `LERP`, `CLAMP`, angle and point helpers | Adapted as the 19 documented C/Lua/Rust operations. | Signatures and units differ from historical overloads; use the [current C inventory](current-c-api.md) and language references, not source compatibility assumptions. |
| `ADVANCE`, `XADVANCE`, `GET_ANGLE`, `GET_DIST` | Selected 2D operations are implemented over process position/angle. | No implicit elapsed-time scaling, collision resolution, path behavior, or pixel rounding. Compose with `world_move` for static-world movement. |
| Historical random functions | Lua `rand`/`rand_seed` delegate to Lua's standard generator. | No C/Rust native random stream, seed parity, or historical sequence compatibility. |
| Historical string, regex, and sort calls | Not selected in this milestone. | Use language standard libraries. Do not infer support from the pinned export catalog. |

## Experimental Rust gameplay API

Malvado 2.0 supports C, Lua and experimental Rust. Rust is a maintained, tested
SDK over the same C core and scheduler. The experimental label applies to its
public gameplay API, including naming and process ergonomics. It does not make
the C core experimental or permit broken documented behavior. Future 2.x Rust
API changes can require source updates; significant changes need migration
guidance. No long-term Rust API stability guarantee exists yet. See the
[Rust support policy](rust-support.md) and the approved
[Rust game migration](../development/rust-game-migration.md).

## Independent profiles

- **malvado-legacy:** historical reference for the old DSL, degrees, size 1.0, text keyboard keys, text, and examples. Preserving this profile is not a 2.0 release gate.
- **malvado-2:** namespaced Lua API, safe ownership, consistent errors, and opaque C types. This is the proposed default profile.
- **bennu2-essential:** processes/signals, 2D graphics, text, input, audio, clock, and selected utilities from the pinned revision. Specify each symbol before freezing it.
- **bennu-classic-extended:** formats, scrolling, Mode 7, effects, pathfinding, and other historical functions; expand by version.
- **div/fenix:** historical comparison and explicit adaptations. There is no promise to read `.prg` or `.dcb` programs or reproduce a dedicated compiler.

## Families and work sequence

The [alpha.6 family review](family-review.md) records the pinned inputs, delivered scope, and unresolved decisions for these rows.

| Family | Target | Minimum example | Difference to verify |
| --- | --- | --- | --- |
| Process, family, signals, and lookup | C core + Lua binding | Parent creates children; sleep/freeze/kill-tree | Order, immediate/deferred children, collision/get_id return |
| Window, clock, and regions | C adapter + core | Scaled logical screen and two regions | Frame versus render, DPI, clipping, and shutdown |
| Sprite, map, color, points, FPG | C resources/render | Atlas, control points, mirror, alpha | Binary formats, palettes, pivots, and units |
| Drawing and persistent objects | C module | Primitives that move and are removed | Persistent ID versus one-time drawing |
| Text and fonts | C module | Fixed text, updatable score, alignment | FNT, UTF-8, `write_var`, lifetime |
| Keyboard, mouse, controller, touch | C input snapshot | Movement, click, connected controller | Scancodes, repeat, deadzones, Android |
| Sound/music | C/raylib module | WAV and music with pause | Channels, loops, codecs, and lifecycle |
| Math, random, strings | C and Lua standard library when equivalent | Fixed seed and angular movement | Millidegrees, ranges, and rounding |
| Files, directories, time | C/platform | Save a game and read assets | Writable paths, packaging, epoch |
| Scroll/Mode 7/regions | Custom C render | Tilemap camera and perspective floor | These are not direct raylib functions |
| Masks, pathfinding, effects | Custom C algorithms | Ship against contour, maze | AABB versus pixels, scale/rotation |
| Regex, sort, memory, cryptography | Per-symbol adaptation | Bounded search/sort | Bennu memory pointers are not Lua userdata |
| FLIC/CD-ROM | Historical, pending | Minimum fixture if implemented | Dedicated decoder/service or unsupported |
| Network/debug | Optional later | Local echo, process inspector | Raylib does not provide the network service |
| Ads/IAP | Optional platform extension | Event mock and SDK test | Credentials, store, lifecycle; outside essential 2.0 |

## Formats and tools

Classify FPG compatibility by variant and direction. Reading, conversion, and writing are separate capabilities. The [asset decision](../roadmap/assets/asset-formats.md) preserves IDs, points, and palettes and proposes editable PNG+JSON without removing historical `file/graph` access. The [GUI](../roadmap/tools/gui.md) presents only importers/exporters that exist in C services shared with the CLI. A viewer does not certify fidelity or support for every variant.

## Per-symbol tracking record

The generated catalog uses `status=not_assessed` for all reference entries. Do not edit it manually. Create a separate decisions layer keyed by stable ID `engine/module/name/signature/return_type` (add the condition for variants), with these fields:

```json
{
  "id": "bennugd2/libmod_misc/SIGNAL/II/TYPE_INT",
  "profile": "bennu2-essential",
  "status": "planned",
  "lua_name": "malvado.signal",
  "implementation": null,
  "contract": "lua-processes.md",
  "example": "signals",
  "conformance_test": null,
  "divergences": ["Review type selector and tree handling"]
}
```

States: `not_assessed`, `specified`, `planned`, `implemented`, `verified`, `unsupported`, and `deferred`. A reason is required for the last two. Fill the matrix during implementation. The table above classifies families; it does not certify every function. For a complete profile, each included entry, overload, constant, and variable needs a decision and evidence. Add core fields as separate entries.

## API record format

Include name and aliases; origin/profile; Lua signature; C contract; arguments with units/range/default; returns/errors; ownership; affected global or local state; platform availability; runnable example; differences; and conformance test. Document historical error codes in the compatibility profile and Lua errors in the modern profile.
