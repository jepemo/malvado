# Collision debugger

This Lua example shows the effective collision shapes for a moving player and
an automatically generated collider. The player has an explicit circle collider;
the other process uses the collider generated from its graphic.

With a desktop SDK and display, run `malvado run examples/collision_debugger`
from the repository root. Hold Right to move toward the wall. The camera keeps
the blue player centered, and the explicit circle collider stops at the wall.
The orange world outline stays aligned with the wall as the camera moves.

The instructions stay fixed at the top of the window. Press C to toggle
collider outlines, B to toggle graphical bounds, and P to toggle pivots.
Compare the player's circle collider with its square graphic and the other
actor's automatic circle collider. Press Escape to close the example.

This example uses built-in shapes and text. It has no external assets.

This example currently has only a Lua version. C and Rust aligned versions are
not included in this example milestone.
