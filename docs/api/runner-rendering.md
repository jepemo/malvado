# Shared process rendering

`mv_window_draw_process_graphics(ctx)` draws the context's native process snapshot
inside an active frame. It draws each selected graph before that process's stored
commands, in ascending z and creation order. Sleeping processes are hidden;
frozen processes stay visible. A bad graph transform suppresses the graph while
its independent drawing commands remain visible. It does not draw the debug HUD.

Camera selection, zoom, viewport/region intersections and scroll offsets use
the native services. Non-unit zoom scales world graphs and retained/immediate
process commands exactly once, including dimensions, line widths, sprites,
pivots, and world text. Host clip and scroll stay in logical screen coordinates;
host scroll is composed outside camera scale. Screen-space processes, persistent
text, fades, and the diagnostic HUD remain unscaled. World debug geometry uses
the same transform. The pass restores the caller's clip, scroll, transform,
texture, and blend scopes. It does not advance time, activate processes or
change graph assignment. It flushes borrowed texture uses before returning.
Raw caller-projected C/Rust drawing keeps its explicit coordinates. The
headless backend rejects drawing.

Rust `frame.process_graphics(&engine)` calls this same pass. It requires the
existing owner-thread window and engine. Its installed native signature is
unchanged.

The managed Lua and Rust runners draw the debug HUD after scene graphs,
commands, text, and fade. A native C host that
wants the same ordering calls `mv_window_draw_process_graphics`, draws its
other scene content, then calls `mv_window_draw_debug_hud(ctx)` before
`mv_window_end`. Treat the HUD call as the final draw step. If the HUD is
enabled, it presents the virtual canvas once, then draws in native window
coordinates. The HUD call is synchronous and retains no context. FPS shows
the measured interval and its reciprocal only when the interval is valid;
there is no ticks-per-second sample yet, so the stats line reports cumulative
ticks instead.

## Binding preparation

The platform has a private preparation entry point for language bindings.
It snapshots IDs/order first, then lets a binding prepare each process before
reading its native graph and transform. A binding can suppress that graph without
suppressing its stored commands. The hook is not an installed public API.

Preparation can synchronize descriptors and release resources. It must not tick,
draw, enter graphics scopes, destroy the context or close platform services.
The pass flushes queued drawing before each callback. A callback can therefore
release the last reference to a previously queued image safely. Native values
are read again after preparation, and no callback or user pointer is retained.
The public C/Rust path prepares all graphs unchanged.

Automated native pixels check graph suppression with visible commands, transforms
changed during preparation, and final queued-image release. Invalid-frame and
headless calls must not invoke preparation. Existing native visual tests cover
projection, clipping, scroll restoration, sleep/freeze and invalid geometry.

## Lua shared graph pass

The Lua runner prepares valid graph descriptors and visual property values, then
uses the native graph/command pass. It no longer orders, projects, clips or draws
process graphs independently. All native processes participate, including those
created from C without a Lua coroutine or process slot.

Lua keeps its descriptor identity, invalid visual-value suppression and the
existing first-activation/classic-frame image rules. Suppressing a graph leaves
its world-coordinate commands visible. Selected atlas/FPG/animated images come
from native retained graph storage. Primitive graphics use the same native
geometry as C and Rust.

Descriptor preparation can allocate and trigger GC. It copies slot identity and
flags before allocation, so a finalizer that appends a process cannot invalidate
a borrowed Lua slot pointer. Native drawing reads the current retained values
after preparation and flushes queued images before the next preparation call.

The same preparation safe point collects each live process's `self.world`
userdata when the `world` debug layer is enabled, deduplicating one world
pointer and keeping the first process in draw order as its projection. Each
collected userdata is moved into a frame-local table that keeps a strong
reference, so the GC that later descriptor preparation can trigger cannot
free a world while the frame still intends to draw it. No table is allocated
while the layer is off. Right after the scene pass, the runner re-reads the
native pointer from each live userdata, skips closed worlds, and calls the
native `mv_window_draw_world` synchronously inside the same frame. Nothing is
retained across frames.

The runner draws process graphs/commands, then the managed world debug overlay,
persistent text, and fade overlay. It draws the FPS and stats HUD last, so
scene text and fades cannot cover it. The Lua frame hook runs after the
canvas and HUD draw to the window. Background and text preparation use the
native services.

Shared graph/command rendering and [audio maintenance](audio-maintenance.md)
are shared by the bindings. C and Rust call the services in their host
loop. The Lua runner calls them during execution.
# Process visual properties

Process graph and command styling is documented in
[process visual properties](process-visual-properties.md).
