# Scenes and prefabs

For runtime saves that reconstruct selected game state, see the [persistence roadmap](../persistence.md).

## Issue #156: read custom room JSON

`asset_read(path, "json")` reads and decodes custom JSON data for game logic. It
does not define a scene schema, instantiate processes, or write files.
The engine scene loader (#140) is deferred while Abisme tests its own room
format in [Abisme #21](https://github.com/jepemo/abisme/issues/21). Writable
user storage is tracked separately in #39. Asset packs (#136) remain future
work. See the [asset read contract](../../api/asset-sources.md#read-game-asset-bytes-and-json)
and [external tool integration](../tools/external-tool-integration.md).

## Blender and glTF authoring

Treat model import and scene authoring as related but distinct features. A
Blender scene may use glTF nodes, extras, and named markers to describe spawn
points or camera locations; a model importer only needs to load geometry and
materials. A provisional use case is loading a room and placing the player at
its `player_start` marker. The glTF specification allows application-specific
`extras`, but does not standardize marker types or guarantee unknown-data
preservation. Define a small validated registry only after testing Blender
exports; see [verified tool observations](../tools/external-tool-integration.md#verified-upstream-contracts-and-limits).

Options include consuming glTF directly at runtime, importing to a normalized
Malvado asset manifest, or using Blender only as an authoring tool. Direct
loading reduces conversion steps but ties behavior to importer support; a
normalized manifest aids validation and portability but adds a build pipeline.
Coordinate [asset formats](asset-formats.md) and
[external tool integration](../tools/external-tool-integration.md).
Coordinate systems, transforms, unknown extras, nested scenes, dependencies,
and round-trip guarantees are open questions. Unknown marker data should not be
silently treated as executable behavior. No editor or importer is implied.

Status: future proposal; no scene format or loader is implemented here. Begin
with flat, versioned scene definitions that activate through the same validated
process path as ordinary code. Keep code-first games complete without scenes.
See [live editing E3–E6](../tools/live-editing.md#e3-flat-declarative-scene-loading-and-authoring),
the [property metadata proposal](../architecture/property-metadata.md), and
[external tool integration](../tools/external-tool-integration.md). For timed
cutscenes, compare the separate [timelines proposal](../gameplay/timelines.md);
scene loading does not add a timeline or scheduler.

## Shared activation path

A scene is data that names process definitions and initial values, not a second
runtime object model. Lua code and a candidate JSON document should resolve to
ordinary definitions, validate properties and resources, then call the same
activation behavior. A Lua module could return an ordinary scene definition;
JSON would use a versioned candidate schema. Neither format is selected.

Definition lookup has two candidate approaches: an explicit registered
factory/definition key, or a trusted resolver for paths relative to the project.
The contract may use both with clear precedence. Do not silently execute an
arbitrary path from untrusted scene data. C and Rust games need idiomatic
registered factories; a scene is not Lua-only. Factories must create processes
through existing APIs so normal identity, ownership, scheduling, errors and
cleanup apply.

Validate the complete candidate before activation where practical: schema
version, definition availability, unique authored IDs, value types, asset
references, resource capabilities and dependency closure. Report document
locations for invalid data. Cache parsed/validated immutable data only with a
defined invalidation rule. Export must include validated referenced assets and
required modules; it must not rely on a development-only path or a source scan
that misses dynamic references.

Initialization order and precedence need an explicit contract. Candidate order
to review: runtime defaults, definition defaults, scene-authored values, then
deliberate game-code overrides during initialization. Decide which values each
stage may set and how conflicts are reported. Do not let an implicit constructor
side effect silently defeat an authored value. Complete validation and
initialization before the first process activation where possible; partial
activation needs specified rollback and error reporting.

For a first contract review, use this precedence candidate:

| Order | Source | Rule to evaluate |
| --- | --- | --- |
| 1 | Engine/runtime defaults | Supply documented defaults for built-in properties. |
| 2 | Registered definition defaults | Supply game defaults for custom properties. |
| 3 | Scene-authored values | Override defaults as the saved starting state. |
| 4 | Explicit game setup override | Override scene values only when game code deliberately requests it before first activation; report or document this override. |

This ordering is provisional, not a delivered contract. Factory side effects
must not silently override scene data.

## Provisional room example: code and JSON

The following sketches describe the same small room. They do not select a
public API or final schema. `Door` is a registered process definition, not an
arbitrary executable path from scene data.

```lua
-- game/door.lua: illustrative registration module
local function door_process(self)
    while true do
        frame()
    end
end

return function(registry)
    registry:register("Door", door_process, {
        defaults = { x = 160, y = 96, open = false },
    })
end
```

```lua
-- room.lua: ordinary module returning a scene definition
return {
    version = 1,
    name = "Room 01",
    instances = {
        { id = "player_start", definition = "Player", properties = { x = 32, y = 96 } },
        { id = "east_door", definition = "Door", properties = { x = 160, y = 96, open = false } },
    },
}
```

```json
{
  "version": 1,
  "name": "Room 01",
  "instances": [
    {"id": "player_start", "definition": "Player", "properties": {"x": 32, "y": 96}},
    {"id": "east_door", "definition": "Door", "properties": {"x": 160, "y": 96, "open": false}}
  ]
}
```

Both forms resolve `Player` and `Door` through the same registry, validate
IDs, fields and assets, and use the same process activation path. A C or Rust
game would register equivalent factories through its idiomatic API. The exact
Lua registry syntax, module loading rules and JSON keys remain open.

## Offline authoring and transient simulation walkthrough

1. Edit `room.json` or the equivalent Lua module in an external editor. Save
   the file to disk. A validator reports duplicate IDs, unknown definitions,
   invalid fields and missing resources with source locations.
2. Load the validated candidate. Definitions and scene values initialize
   before the first process activation. Observe the `Door` process and the
   player through ordinary runtime behavior.
3. During play, the player moves and an inspector may temporarily change the
   door's `open` value. These simulation values do not rewrite the scene file.
4. Stop the session and reopen the saved file: it still has the last offline
   authored values. To persist a selected runtime value, explicitly choose
   **Apply to authored scene**, review the structured field change, then save.
   Never infer this action from ordinary simulation or a generic save command.

For JSON editing, an editor changes the candidate document and saves/applies it
explicitly. For a live session, reconciliation keeps unchanged process identity
and state; it does not turn every runtime value into authored data. See the
[runtime protocol](../tools/runtime-protocol.md) and
[diagnostics proposal](../tools/diagnostics.md) for copied inspection and
safe-point command boundaries. Scene data declares required services; optional
capability build/runtime/import distinctions remain as described by the
[modular architecture proposal](../architecture/modular-architecture.md).

## Identity, lifecycle and ownership

Keep distinct concepts distinct:

| Concept | Meaning |
| --- | --- |
| Authored instance ID | Stable ID in a scene's namespace, used to match authored records across edits. |
| Runtime PID/reference | Native identity for one live process in one runtime session; never derived from an authored ID. |
| Scene membership | Association between an authored record and its current process, not ownership. |
| Lifecycle owner | Existing process relationship that controls attached-child cleanup. |
| Spatial parent | A separate future transform relationship, not implied by membership or lifecycle ownership. |

Scene load creates ordinary processes. Unload must define whether it terminates
only directly associated processes, how it treats attached descendants, and
whether additive scenes share resources. A detached child remains detached;
scene membership must not accidentally become a lifetime owner. Shared assets
follow existing resource ownership and release rules. Failed load, partial
initialization, unload and context shutdown each need exact-once cleanup.

The GUI may edit JSON-backed authored properties with explicit save/apply
actions. In-game simulation changes remain transient unless the user deliberately
applies selected runtime values to the authored document. Saving must not copy
every moved process back into the file. The editor must show unsaved authored
changes separately from runtime values.

## E4 reconciliation and later staged consumers

Reconciliation compares a validated candidate with the last accepted authored
state by stable authored ID. New records spawn, removed records follow the
explicit unload policy, and changed authored properties update only their
associated process. Unchanged processes preserve PID and runtime state. An
unchanged authored position must not reset a moving process. Definition/code
changes are not ordinary property writes.

Do not promise to reload a suspended Lua coroutine: replacing a function cannot
rewrite its current stack, locals or captured values. Selective definition
replacement and explicit restart are a separate later operation with loss of
execution state clearly stated. Reconciliation must validate first, stage
resources where practical, and report any partial effects it cannot roll back.

3D scene markers or model nodes are a later staged consumer, after 3D transforms,
resource ownership and model loading have contracts. Do not introduce a generic
Unit type, a new scheduler, an ECS or a replacement ownership hierarchy to
support scenes. Prefabs, nesting, inheritance and update propagation need their
own real-game evidence and acceptance scope.

## Acceptance evidence

Use the same scene fixtures from C, Lua and Rust where each binding supports the
factory path. Test duplicate IDs, unknown definitions, invalid properties,
missing/corrupt assets, version errors, partial activation, repeated load/unload,
additive membership, attached and detached children, shared resource release,
process death, stale references and context shutdown. For reconciliation, verify
unchanged processes keep identity and state while deliberate edits apply once.
Run the same level both from code and candidate JSON and compare observable
process behavior. Keep the candidate format and resolver open until a bounded
prototype demonstrates the schema, trust boundary and export path.
