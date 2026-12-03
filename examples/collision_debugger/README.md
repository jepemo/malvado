# Collision debugger

This Lua example shows the effective collision shapes for a moving player and
an automatically generated collider. The player has an explicit circle collider;
the other process uses the collider generated from its graphic.

Run with `malvado run examples/collision_debugger`. Use the arrow keys to move.
Press C to toggle colliders, B to toggle graphic bounds, and P to toggle pivots.
The camera follows the player. Press Escape to stop the player process.

This example currently has only a Lua version. C and Rust aligned versions are
not included in this example milestone.
