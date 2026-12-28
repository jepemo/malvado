# Advanced collision

See the [current collision contract](../api/collision.md) for what games can
use today. C1 delivers the spatial queries and editable worlds described in
[#38](https://github.com/jepemo/malvado/issues/38). C2–C5 below are proposals,
with no assigned release. Follow the [promotion rules](README.md) before
turning any sketch into an API: name an owner, provide evidence from a game,
define bounded acceptance tests, and record the maintenance cost.

## C2: Collision filtering

Use cases: let a projectile ignore allies, let a flying actor cross water,
and detect a trigger without making it block movement. A Lua sketch is
`process.query(area, {mask = HAZARD | PICKUP})`; a movement option could use
`{mask = WALL}`. C could use a copied filter value, and Rust a typed bit set.
Process properties such as `collision_layer` and `collision_mask` are options
to investigate, not required fields. World categories could be copied metadata
of each stable obstacle ID. Edits would be visible to the next query and would
not activate actors or generate events.

Compare 32-bit and 64-bit masks, single and multiple category membership, and
one-sided selection versus bilateral pair checks. Start by prototyping
one-sided explicit queries; a pair rule such as `a.mask & b.layer` and
`b.mask & a.layer` is a separate choice. Default behavior must match the
unfiltered runtime. Explicit type and handle queries must not implicitly start
using masks. Keep categories distinct from process types, graphics, and owners.
Triggers are queryable candidates; event dispatch and physics responses are
outside this phase. All geometry is in world space with the same precision
limits as the underlying query. Reject unrepresentable mask values in Lua and
measure candidate rejection cost before adding a category index.

Coordinate with [physics](gameplay/physics.md) for backend sensors and filters,
and [#37](https://github.com/jepemo/malvado/issues/37) for traversal restrictions.
Test defaults against C1, overlapping category combinations, all/none masks,
type plus category, runtime edits, sensing without blocking, and parity across
area, ray, movement and planning queries wherever supported.

## C3: Advanced collision shapes

Use cases: capsules for characters, convex polygons for sloped obstacles, and
compounds for vehicles. Sketches: `collision.capsule {radius=12, height=40}`,
`collision.polygon {points=vertices}`, and `collision.compound {parts=parts}`.
The capsule axis and whether height includes its ends are open. Compare a new
opaque native descriptor with an additive tagged value that keeps the current
C ABI intact. Lua could own immutable descriptors; Rust could own typed
constructors that copy vertices. Bound colliders must retain or copy geometry
until unbound, and must not borrow a caller's mutable array.

| Candidate | Contains and raycast | Pair overlap | World sweep |
| --- | --- | --- | --- |
| Capsule | Prototype analytic contacts | Circle, rectangle, capsule first | Proof needed |
| Convex polygon | Prototype edge clipping | Circle, rectangle, polygon first | Proof needed |
| Compound | Earliest or containing child | Bounded supported child pairs | Defer |
| Chain/segment | Open: endpoint and sidedness | Open: zero-area semantics | Defer |

Unsupported pairs must return an explicit error. Do not silently use bounds
instead of shape geometry. Validate vertex count, finite extent, convexity,
winding, duplicate vertices and low-area degeneracy. Apply offsets, pivots,
rotation and uniform scale once; use enclosing bounds only to skip impossible
contacts. Use existing circle/rectangle tests as an oracle for those pairs.
Compare SAT and distance-based approaches with nearly parallel edges, large
coordinates, and limits on vertices/children. Evaluate actual terrain before
adding world shape storage, concave decomposition or chaining. Coordinate
with N1/N2 clearance and future physics conversion. No drawing shape becomes
a collider automatically. Promotion requires a measured shape-pair matrix,
explicit rejection tests, contact/sweep numerical fixtures and ownership tests.

## C4: Pixel-perfect collision

Use case: test a sparse sprite silhouette after a coarse collider test. Sketch:
`collision.mask(image, {alpha_threshold=128})` includes pixels with alpha
greater than or equal to the threshold (including alpha zero at threshold
zero). A C mask could be a ref-counted immutable bitset; Lua userdata and Rust
handles would own a reference. Start with a CPU snapshot. Image edits would
require explicit regeneration; old masks survive release of the source image.
Set width, height, byte and work limits before allocation.

Use CPU pixels in headless builds, no per-query GPU readback. Select a source
region before mapping trim and pivot to local coordinates, once. For atlas,
FPG and animation assets, prototype a separate mask per frame with explicit
frame selection. Do not implicitly change masks with tint, visual alpha,
effects, or blend rules. Decide if a mask follows edits of a
[mutable image](../api/images.md#mutable-images). Coordinate with the [visual effects proposal](graphics/visual-effects.md).

Prototype point containment with half-open pixel cells and translation-only
mask/mask overlap. Shape/mask overlap needs an explicit rule for positive area
versus sampled pixel centers. Raycasts need a cell-boundary and corner-normal
policy; grid traversal is a candidate. Compare exact integer translations with
rotated or scaled sampling before promising those transforms. Defer continuous
sweeps. Measure sparse and dense art with bounding-box rejection and word-wise
tests. Promote only after threshold, trim, pivot, frame changes, headless loads,
release, numeric limits and supported pair parity are verified.

## C5: Spatial acceleration and inspection

Baseline: in one macOS arm64 Debug run of `process-collision-benchmark`,
1,000 short raycasts each against 1,000 obstacles and 1,000 processes took
262 ms total. The same number of small area queries took 143 ms. A batch of
1,000 remove/add/reposition cycles took 18 ms. These are CPU times for sparse
fixtures with one hit per query, not frame budgets or worst-case guarantees.

Use cases: dense scenes that query nearby actors every tick, large worlds with
many small obstacles, and a developer tracing a bad hit. First measure scans
and candidate counts in dense, sparse and adversarial scenes. Compare a grid,
spatial hash, sweep-and-prune and trees against the C1 scan. Include update
cost, memory, worst-case occupancy, and query order. Keep the existing narrow
phase and deterministic ID/creation ordering. World indexes could validate an
internal revision; process indexes must also account for attachment changes,
graph selection, transforms, binding overrides, death and fixed registration.
An invalidated index must never return old geometry. Keep a scan fallback for
very large bounds and prove accelerated results against a baseline oracle.

For inspection, consider `mv.debug.colliders()` or an explicit bounded query
recorder. C could copy records into caller buffers; Rust could own snapshots;
Lua could receive copied tables. Store world-space data with process or
obstacle identity and a bounded lifetime. Project it through the active camera
only in the renderer; the core must work without graphics. Define filters,
expiry, dropped-record counts and disabled-by-default cost. Coordinate with
[diagnostics](tools/diagnostics.md), [live editing](tools/live-editing.md),
[GUI](tools/gui.md), and physics debug geometry. No always-on command stream,
GPU core dependency, or editor policy belongs in this phase. Promotion requires
bounded memory tests, mutation and lifecycle parity, headless capture tests,
camera projection tests and measured gains including update overhead.

N2 should consume C1's editable obstacles and revision tracking for reusable
navigation maps, cache invalidation and weighted terrain. It should not add
another obstacle API. A fresh N1 path search should see edits; paths already
returned to a caller should remain snapshots. #36 attachments and #37 path
searches are separate dependencies and need integration tests when available.
