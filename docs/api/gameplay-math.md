# Gameplay math and movement

Gameplay math provides scalar interpolation, angle and 2D point helpers, plus
small operations on a process's native position and visual angle. Angles use
degrees in screen coordinates: +X points right, +Y points down, and positive
angles turn clockwise. Nothing here uses elapsed time or resolves a world
collision. Multiply speeds by the process delta when movement should be time
based. Process colliders set with `mv_process_collider_set` remain independent;
Lua-derived colliders follow process position and angle automatically.

## Scalar and angle helpers

The scalar functions take finite Lua numbers and return one number. The C
functions return `MvResult` and write through a required output pointer.

| Signature | Result |
| --- | --- |
| `lerp(a, b, amount)` | Interpolate from `a` to `b`; values outside 0..1 extrapolate. |
| `inverse_lerp(a, b, value)` | Fraction of the interval at `value`; `a == b` is invalid. |
| `clamp(value, minimum, maximum)` | Restrict to the inclusive interval; minimum must not exceed maximum. |
| `wrap(value, minimum, maximum)` | Wrap into the half-open interval `[minimum, maximum)`; minimum must be less than maximum. |
| `remap(value, input_minimum, input_maximum, output_minimum, output_maximum)` | Map between intervals; input endpoints must differ. Output endpoints may descend. |
| `approach(value, target, maximum_delta)` | Move toward target by at most a nonnegative delta. |
| `normalize_angle(angle)` | Normalize to `[0, 360)`. |
| `lerp_angle(from, to, amount)` | Interpolate along the shortest angular path; amount may extrapolate. |
| `angle_difference(from, to)` | Signed shortest turn in `(-180, 180]`; an exact half-turn is `+180`. |
| `angle_towards(from, to, maximum_delta)` | Turn by at most a nonnegative number of degrees. |
| `displacement(angle, distance)` | Return `dx, dy` for a signed distance along an angle. |

## Points and process movement

Point arguments in Lua may be `{x = number, y = number}` or a live process
handle. A process handle is read at its current position. Point values must be
finite. `distance` returns Euclidean distance, `angle_between` returns a
normalized clockwise angle, and `direction` returns a unit `dx, dy` pair. A
direction between coincident points is `(0, 0)`; the angle is `0`.

The process namespace has these eight operations:

| Signature | Effect |
| --- | --- |
| `advance(distance, angle?)` | Move along the process angle; optional `nil` also uses that angle. |
| `move(dx, dy)` | Add a displacement. |
| `move_towards(target, distance)` | Move toward a point or handle by at most a nonnegative distance. |
| `turn(angle)` | Add degrees to the stored visual angle without normalizing it. |
| `turn_towards(target, max_angle?)` | Face a target directly, or turn by at most the optional nonnegative limit. |
| `distance(target)` | Distance from the current process to a target; or `distance(a, b)`. |
| `angle_between(target)` | Angle from the current process to a target; or `angle_between(a, b)`. |
| `direction(target)` | Unit direction to a target; or `direction(a, b)`. |

Inside the scheduled process coroutine, you can omit the first process argument.
A nested Lua coroutine must use an explicit handle.
For example, `advance(3)` uses the current process. The explicit form
`mv.process.advance(ship, 3)` works outside a process too. Each movement or
turn operation is also available as a process-handle method, such as
`ship:advance(3)`, `ship:move(1, 0)`, and `ship:turn_towards(target, 4)`.
Methods share the procedural operation and return no value. Point-query methods
are `ship:distance(target)`, `ship:angle_between(target)`, and
`ship:direction(target)`. A method always uses its receiver as the origin.
For example, `turn_towards(target, nil)` uses the running process, but
`ship:turn_towards(nil)` has no target and raises an error.

All 19 functions are listed in the [Lua global inventory](lua-globals.md),
[Lua namespace inventory](lua-namespaces.md), and
[process/C API inventories](process-inventory.md). The C signatures are in
[`malvado.h`](../../src/include/malvado/malvado.h). Scalar C queries require a
non-NULL output pointer; `mv_displacement` and `mv_direction` require two
distinct non-NULL output pointers. `mv_process_advance` accepts a nullable
angle pointer; `mv_process_turn_towards` accepts a nullable maximum-angle
pointer. A null pointer selects the documented default. C calls return
`MV_OK`, `MV_INVALID_ARGUMENT`, `MV_NOT_FOUND`, or `MV_OVERFLOW` as applicable.
Invalid inputs preserve outputs and process state.

Lua errors on invalid input, dead or foreign handles, and failed native calls.
An operation also errors if it reads or writes a process position or angle
that Lua overrides with a nonnumeric or non-finite value. Set the affected
field to a finite number or reset it with `nil` before trying again. An explicit
heading in `advance` does not read or change the stored angle.
Rust returns `Result<_, Error>`, represents two scalar outputs as `(f64, f64)`,
and uses borrowed `&Handle` targets through `PointTarget`. See the
[Rust gameplay math reference](rust-processes.md#gameplay-math-and-movement).

Rust's free functions are `math::lerp(a, b, amount)`,
`math::inverse_lerp(a, b, value)`, `math::clamp(value, minimum, maximum)`,
`math::wrap(value, minimum, maximum)`,
`math::remap(value, input_minimum, input_maximum, output_minimum, output_maximum)`,
`math::approach(value, target, maximum_delta)`,
`math::normalize_angle(angle)`, `math::lerp_angle(from, to, amount)`,
`math::angle_difference(from, to)`,
`math::angle_towards(from, to, maximum_delta)`,
`math::displacement(angle, distance)`, `math::distance(a, b)`,
`math::angle_between(a, b)`, and `math::direction(a, b)`. Scalar functions
return `Result<f64, Error>`; `displacement` and `direction` return
`Result<(f64, f64), Error>`. The math module has 14 functions because the
Rust API also provides the three two-point queries as free functions.

Process operations are `Handle::advance(distance)`,
`Handle::advance_at(distance, angle)`, `Handle::move_by(dx, dy)`,
`Handle::move_towards(target, distance)`, `Handle::turn(angle)`,
`Handle::turn_towards(target)`,
`Handle::turn_towards_limited(target, maximum_angle)`,
`Handle::distance_to(target)`, `Handle::angle_to(target)`, and
`Handle::direction_to(target)`. Target accepts a point tuple or a borrowed
`&Handle` from the same game. Each returns `Result<(), Error>` except the
queries, which return a scalar or tuple result. Rust has no overload for the
optional C/Lua angle; use `advance` for the process heading and `advance_at`
for an explicit heading.

Inputs and computed outputs must be representable finite `double` values.
Overflow is reported rather than written. These operations preserve fractional
precision; they do not round to integer pixels. Displacement components on
exact axes and normalized zero angles are positive zero. Clamp preserves the
input's signed zero when it is already in range; `wrap` returns an in-range
value unchanged, including negative zero. Negative
distances and interpolation amounts are valid and reverse or extrapolate their
usual direction. The functions do not read process delta, apply acceleration,
move colliders set through the explicit C collider API, or query/resolve a
collision world. Compose them with `world_move` when collision-aware movement
is needed.

## Small examples

Use the process's logical delta for speed measured per second:

```lua
local speed = 180 -- pixels per second
advance(speed * self.delta)
```

In C, the host supplies elapsed simulation time. Check every native result:

```c
double angle;
if (mv_process_angle(ctx, ship, &angle) != MV_OK) return;
if (mv_process_advance(ctx, ship, 180.0 * delta, NULL) != MV_OK) return;
```

Turn toward a target, then move in the same activation for a homing shot:

```lua
turn_towards(target, 5)
advance(speed * self.delta)
```

For bounded pursuit without turning, use `move_towards(target, speed *
self.delta)`. The equivalent C calls are `mv_process_turn_towards` followed by
`mv_process_advance`, or `mv_process_move_towards` when the heading should not
change. Supply a non-NULL limit pointer to `mv_process_turn_towards` to limit
the turn.

Compose a heading-based step with static-world collision response:

```lua
local dx, dy = mv.math.displacement(self.angle, speed * self.delta)
world_move(dx, dy)
```

In C, use `mv_process_world_move_selected` to compose that calculated step with
the process's selected collider. It returns a checked status and leaves process
and collider state unchanged on failure. Rust uses
`World::move_selected(&handle, dx, dy)` for the same selected-collider path; see
the [Rust collision guide](rust-collision.md#use-the-selected-collider-against-a-world).

```c
double angle, dx, dy;
MvCollisionSweep contact;
if (mv_process_angle(ctx, ship, &angle) != MV_OK) return;
if (mv_displacement(angle, speed * delta, &dx, &dy) != MV_OK) return;
if (mv_process_world_move_selected(ctx, ship, world, dx, dy, &contact) != MV_OK) return;
```

In Rust, the corresponding operations are:

```rust
use malvado::{collision::World, Error, ProcessContext};

fn move_ship(world: &World, process: &ProcessContext, speed: f64) -> Result<(), Error> {
    let ship = process.current();
    let (dx, dy) = malvado::math::displacement(ship.angle()?, speed * process.delta())?;
    world.move_selected(&ship, dx, dy)?;
    Ok(())
}
# Ok::<(), Error>(())
```

Without a world, `move_towards(target, speed * self.delta)` limits the
displacement to the target distance. Neither form changes orientation.
