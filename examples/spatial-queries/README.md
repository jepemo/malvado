# Spatial queries

Run these small Lua scenes with a graphics-capable SDK. They use no assets.

```sh
malvado run examples/spatial-queries/raycast.lua
malvado run examples/spatial-queries/sensors.lua
malvado run examples/spatial-queries/world.lua
```

- **Raycast Playground:** Watch four rays test a circle. The display shows
  a hit, a tangent, a miss and an inside start. The wall blocks the line of
  sight to a process behind it. The green line shows a reflected ray.
- **Area Damage & Sensors:** Press Space to switch between a circle and a
  rotating rectangle. The count includes a sleeping process, a frozen process
  and an invisible process. Hit points change only after a query has finished.
- **Dynamic World:** Press Space to slide the door, then press it again to
  remove the door. The ray, overlap and sweep read the edited geometry. The
  displayed obstacle IDs stay stable until an obstacle is removed.

Each scene also ends automatically. See the [C and Lua contract](../../docs/api/collision.md)
and the [Rust guide](../../docs/api/rust-collision.md) for native usage.
Pathfinding integration depends on [#37](https://github.com/jepemo/malvado/issues/37).
