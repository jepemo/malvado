# Current collision API inventory

This map records the collision API delivered in C and Lua. The [collision
contract](collision.md) defines coordinates, edge contact, errors, ownership,
and supported sweep shapes. The table maps the delivered operations to
their automated tests.

| Area | C | Lua | Evidence |
| --- | --- | --- | --- |
| Rectangle tests | `mv_rect_overlaps`, `mv_rect_contains` | `mv.rect_overlaps(a, b)`, `mv.rect_contains(rect, x, y)` | `collision`, `lua_collision` |
| Transformed shapes | `mv_collision_overlap` | `mv.collision.circle(options)`, `mv.collision.rect(options)`, `mv.collision.overlap(a, b, options?)` | `collision`, `lua_collision` |
| Process colliders | `mv_process_collider_bind`, `mv_process_collider_set`, `mv_process_collider_clear`, `mv_process_collider_test`, `mv_process_collider_first`, `mv_process_collider_find` | `self.collider`, `mv.process.collision`, `mv.process.collisions` | `process_collision`, `lua_process_collisions`, `mixed_collision` |
| Process world operations | `mv_process_world_query`, `mv_process_world_move`, `mv_process_world_query_selected`, `mv_process_world_move_selected` | `world_collision(position?)`, `world_collision(world, process, position?)`, and `world_move` with native numeric properties | `process_world`, `lua_world_process`, `lua_contextual_world`, `alpha7_world_parity` |
| World and movement | `mv_collision_world_create`, `mv_collision_world_destroy`, `mv_collision_world_add_rect`, `mv_collision_world_query`, `mv_collision_world_sweep`, `mv_collision_world_move` | `mv.world_create` and `world_add_rect`, `world_overlap`, `world_sweep(world, shape, options)`, `world_collision`, `world_move` | `collision`, `lua_collision`, `lua_world_process`, `collision_allocation` |
| World inspection | `mv_collision_world_visit` | No direct Lua form; the managed runner uses this walk to draw `self.world` obstacles in the world debug layer | `collision`, `visual_process_graphics_draw` |
| Shape contacts | `mv_collision_contains`, `mv_collision_raycast` | `mv.collision.contains`, `mv.collision.raycast` | `collision`, `lua_collision` |
| Process spatial queries | `mv_process_query`, `mv_process_raycast` | `mv.process.query`, `mv.process.raycast` | `process_collision`, `lua_collision` |
| World spatial queries | `mv_collision_world_raycast`, `mv_collision_world_overlap_all` | `mv.world.raycast`, `mv.world.overlap_all` | `collision`, `lua_collision` |
| World obstacle edits | `mv_collision_world_get_rect`, `mv_collision_world_update_rect`, `mv_collision_world_remove_rect`, `mv_collision_world_rects` | `mv.world.get_rect`, `mv.world.update_rect`, `mv.world.remove_rect`, `mv.world.rects` | `collision`, `lua_collision` |

The C API accepts copied values and explicit transforms. Lua manages descriptor
and world lifetimes and can derive process colliders from supported graphics.
C world operations use explicit shapes; Lua world operations can also use a live
process. Neither API implements pixel masks. The [contract](collision.md) includes C examples. The [Lua collision example](../../examples/collision/main.lua), and
[world example](../../examples/world-collision/main.lua) show supported use.

## Collision types

| C types | Meaning and Lua relationship |
| --- | --- |
| `MvRect` | Rectangle value. Lua rectangle helpers accept plain tables with `x`, `y`, `width`, and `height`. |
| `MvCollisionKind`, `MvCollisionShape` | Native shape kind and value; Lua creates immutable circle or rectangle descriptors. |
| `MvCollisionTransform` | Native position, angle, and scale value; Lua accepts transform tables or process fields. |
| `MvCollisionWorld` | Opaque C-owned world; Lua world objects manage their lifetime. |
| `MvCollisionSweep` | Copied C sweep result; Lua returns a result table. |
| `MvCollisionPoint`, `MvCollisionRayHit` | Copied ray endpoints and contact data. |
| `MvCollisionFilter`, `MvCollisionWorldRect` | Copied process filters and obstacle records. |

## C collision constants

| C enum | C constants | Lua relationship |
| --- | --- | --- |
| `MvCollisionKind` | `MV_COLLISION_CIRCLE`, `MV_COLLISION_RECT` | Lua constructs descriptors with `mv.collision.circle` or `mv.collision.rect`. |

`public_enum_map` checks the C enum and constant names, not numeric values.

`collision_api_map` checks public function and type names against the header. It
does not check fields, constants, semantics, or whether every C operation has a
Lua equivalent.


## Contextual Lua wrappers

`collision(target)` delegates to `mv.process.collision` for the running process.
`world_collision` and `world_move` support contextual and explicit calls.
These wrappers add no native symbols. See the [context contract](collision.md#contextual-process-and-world-calls),
`tests/contextual_world.lua`, and `tests/contextual_world_start.lua` for results,
errors, coroutine isolation, collider overrides, retention and both entry forms.
The collision/world examples exercise contextual queries and movement; explicit
movement and query regressions remain in the existing collision and world tests.
