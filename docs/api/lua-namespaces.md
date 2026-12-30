# Lua namespace function inventory

This list covers functions in the `mv` namespaces. It complements the [global
export table](lua-globals.md), which records flat functions and constants. The
table links to contracts and examples; it does not certify every semantic test
or select the complete 2.0 API.

`mv.process` is also callable to define a process. The `mv.process` namespace also provides the
`SIGNAL_*` and `STATUS_*` string constants listed in the global table. Functions marked with * require asset support.
See the [palette](drawing.md#malvado-palette) for constants under `mv.colors`.
Pass managed handles to the procedural functions in the global export table.
Process fields are documented in the [process guide](lua-processes.md).
See [instance methods](lua-instance-methods.md) for optional handle syntax.

| Function | Purpose | Contract and examples |
| --- | --- | --- |
| `mv.time.game_ms` | Read logical milliseconds | [timing](timing.md) |
| `mv.time.ticks` | Read executed ticks | [timing](timing.md) |
| `mv.time.ms` | Read monotonic milliseconds | [timing](timing.md) |
| `mv.time.seconds` | Read monotonic seconds | [timing](timing.md) |
| `mv.process.wait` | Yield until a logical deadline | [timing](timing.md) |
| `mv.timer.create` | Start a one-shot timer | [timing](timing.md) |
| `mv.timer.elapsed` | Read elapsed milliseconds | [timing](timing.md) |
| `mv.timer.remaining` | Read remaining milliseconds | [timing](timing.md) |
| `mv.timer.finished` | Check expiration | [timing](timing.md) |
| `mv.timer.reset` | Restart the timer | [timing](timing.md) |
| `mv.timer.pause` | Pause elapsed time | [timing](timing.md) |
| `mv.timer.resume` | Resume elapsed time | [timing](timing.md) |
| `mv.timer.paused` | Check explicit pause | [timing](timing.md) |
| `mv.storage_dir` | Get resolved storage root | [persistent storage](storage.md) |
| `mv.storage_read` | Read a stored byte string | [persistent storage](storage.md) |
| `mv.storage_write` | Write a stored byte string | [persistent storage](storage.md) |
| `mv.storage_exists` | Check for a stored file | [persistent storage](storage.md) |
| `mv.storage_delete` | Delete a stored file | [persistent storage](storage.md) |
| `mv.storage_list` | List immediate stored entries | [persistent storage](storage.md) |
| `mv.storage_mkdir` | Create a stored directory | [persistent storage](storage.md) |
| `mv.storage.dir` | Get resolved storage root | [persistent storage](storage.md) |
| `mv.storage.read` | Read a stored byte string | [persistent storage](storage.md) |
| `mv.storage.write` | Replace a stored file | [persistent storage](storage.md) |
| `mv.storage.exists` | Check for a stored regular file | [persistent storage](storage.md) |
| `mv.storage.delete` | Delete a stored regular file | [persistent storage](storage.md) |
| `mv.storage.list` | List immediate stored entries | [persistent storage](storage.md) |
| `mv.storage.mkdir` | Create a stored directory | [persistent storage](storage.md) |
| `mv.json.encode` | Encode a Lua value as JSON | [Lua JSON](lua-json.md) |
| `mv.json.decode` | Decode a JSON string | [Lua JSON](lua-json.md) |
| `mv.json.array` | Mark a table as a JSON array | [Lua JSON](lua-json.md) |
| `mv.color.rgb` | Construct an RGB color | [color API](color.md) |
| `mv.color.rgba` | Construct an RGBA color | [color API](color.md) |
| `mv.color.hsv` | Construct an HSV color | [color API](color.md) |
| `mv.color.hsl` | Construct an HSL color | [color API](color.md) |
| `mv.color.from_hex` | Parse a hexadecimal color | [color API](color.md) |
| `mv.color.to_hex` | Format a hexadecimal color | [color API](color.md) |
| `mv.color.to_hsv` | Convert a color to HSV | [color API](color.md) |
| `mv.color.to_hsl` | Convert a color to HSL | [color API](color.md) |
| `mv.color.lerp` | Interpolate colors | [color API](color.md) |
| `mv.color.lighten` | Lighten a color | [color API](color.md) |
| `mv.color.darken` | Darken a color | [color API](color.md) |
| `mv.color.grayscale` | Convert a color to grayscale | [color API](color.md) |
| `mv.color.with_alpha` | Replace alpha | [color API](color.md) |
| `mv.palette.create` | Create a palette | [palette API](palette.md) |
| `mv.palette.size` | Read palette size | [palette API](palette.md) |
| `mv.palette.get` | Read a palette entry | [palette API](palette.md) |
| `mv.palette.set` | Replace a palette entry | [palette API](palette.md) |
| `mv.palette.colors` | Copy palette entries | [palette API](palette.md) |
| `mv.palette.clone` | Clone a palette | [palette API](palette.md) |
| `mv.palette.find` | Find a palette entry | [palette API](palette.md) |
| `mv.palette.rotate` | Rotate palette entries | [palette API](palette.md) |
| `mv.rgb`, `mv.rgba`, `mv.hsv`, `mv.hsl` | Construct colors | [color API](color.md) |
| `mv.color_from_hex`, `mv.color_to_hex` | Parse and format hex | [color API](color.md) |
| `mv.color_to_hsv`, `mv.color_to_hsl` | Convert colors | [color API](color.md) |
| `mv.color_lerp`, `mv.color_lighten`, `mv.color_darken`, `mv.color_grayscale`, `mv.color_with_alpha` | Adjust colors | [color API](color.md) |
| `mv.palette_create`, `mv.palette_size`, `mv.palette_get`, `mv.palette_set`, `mv.palette_colors`, `mv.palette_clone`, `mv.palette_find`, `mv.palette_rotate` | Manage color palettes | [palette API](palette.md) |
| `mv.process.define` | Define a process | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.spawn` | Start a process | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.find` | Find processes by type | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.children` | List direct children | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.descendants` | List descendants | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.snapshot` | Inspect processes | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.frame` | Yield a process | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.signal` | Send a signal | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.signal_tree` | Signal a process tree | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.set_priority` | Set priority with `(priority)` or `(handle, priority)` | [processes](lua-processes.md#control-processes) |
| `mv.process.get_priority` | Read priority | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.kill` | Kill the current process with `()` or select a process with `(handle)` | [processes](lua-processes.md#control-processes) |
| `mv.process.alive` | Check a handle | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.kill_tree` | Kill a process tree | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.status` | Read process status | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.send` | Send a message | [messaging](lua-processes.md#send-and-receive-messages) |
| `mv.process.recv` | Receive a message | [messaging](lua-processes.md#send-and-receive-messages) |
| `mv.process.collision` | Find the first colliding process | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.collisions` | List colliding processes | [processes](lua-processes.md) and [collision](collision.md) |
| `mv.process.advance` | Move a process along its angle | [processes](lua-processes.md) |
| `mv.process.move` | Move a process by an offset | [processes](lua-processes.md) |
| `mv.process.move_towards` | Move a process toward a point or process | [processes](lua-processes.md) |
| `mv.process.turn` | Change a process angle | [processes](lua-processes.md) |
| `mv.process.turn_towards` | Turn toward a point or process | [processes](lua-processes.md) |
| `mv.process.distance` | Measure distance between points | [processes](lua-processes.md) |
| `mv.process.angle_between` | Measure the angle between points | [processes](lua-processes.md) |
| `mv.process.direction` | Read a normalized direction vector | [processes](lua-processes.md) |
| `mv.math.lerp` | Interpolate between numbers | [gameplay math](gameplay-math.md) |
| `mv.math.inverse_lerp` | Find an interpolation amount | [gameplay math](gameplay-math.md) |
| `mv.math.clamp` | Limit a number to a range | [gameplay math](gameplay-math.md) |
| `mv.math.wrap` | Wrap a number into a range | [gameplay math](gameplay-math.md) |
| `mv.math.remap` | Map a number between ranges | [gameplay math](gameplay-math.md) |
| `mv.math.approach` | Move a number toward a target | [gameplay math](gameplay-math.md) |
| `mv.math.normalize_angle` | Normalize an angle | [gameplay math](gameplay-math.md) |
| `mv.math.lerp_angle` | Interpolate between angles | [gameplay math](gameplay-math.md) |
| `mv.math.angle_difference` | Find the shortest angle difference | [gameplay math](gameplay-math.md) |
| `mv.math.angle_towards` | Move an angle toward a target | [gameplay math](gameplay-math.md) |
| `mv.math.displacement` | Convert angle and distance to an offset | [gameplay math](gameplay-math.md) |
| `mv.input.key` | Check a held key | [input](input-inventory.md) |
| `mv.debug.log` | Write one game log record | [runtime diagnostics](process-inventory.md) |
| `mv.debug.set_log_level` | Set the context log threshold | [runtime diagnostics](process-inventory.md) |
| `mv.debug.log_level` | Read the context log threshold | [runtime diagnostics](process-inventory.md) |
| `mv.debug.stats` | Copy runtime and platform metrics | [runtime diagnostics](process-inventory.md), [platform diagnostics](platform-inventory.md) |
| `mv.game.info` | Copy project identity before startup | [project identity](lua-processes.md#project-identity) |
| `mv.game.args` | Copy command-line arguments passed to this game | [game arguments](lua-processes.md#read-game-arguments) |
| `mv.game.size` | Read the game canvas size | [platform API](window-modes.md#logical-game-resolution) |
| `mv.debug.set` | Set selected visual debug layers | [runtime diagnostics](diagnostics.md#visual-debug-layers) |
| `mv.debug.config` | Copy the selected visual debug layers | [runtime diagnostics](diagnostics.md#visual-debug-layers) |
| `mv.input.key_pressed` | Check a press in the current tick | [keyboard](keyboard.md) |
| `mv.input.key_released` | Check a release in the current tick | [keyboard](keyboard.md) |
| `mv.input.mouse_position` | Read pointer position | [input](input-inventory.md) |
| `mv.input.mouse_game_position` | Read the pointer in game coordinates | [input](input-inventory.md) |
| `mv.input.mouse_button` | Check a held mouse button | [input](input-inventory.md) |
| `mv.input.mouse_pressed` | Check a mouse button press in the current tick | [input](input-inventory.md) |
| `mv.input.mouse_released` | Check a mouse button release in the current tick | [input](input-inventory.md) |
| `mv.input.pad_connected` | Check a controller slot | [input](input-inventory.md) |
| `mv.input.pad_button` | Check a held controller button | [input](input-inventory.md) |
| `mv.input.pad_pressed` | Check a controller button press in the current tick | [input](input-inventory.md) |
| `mv.input.pad_released` | Check a controller button release in the current tick | [input](input-inventory.md) |
| `mv.input.pad_axis` | Read a controller axis | [input](input-inventory.md) |
| `mv.input.text_input_next` | Read one typed character | [input](input-inventory.md) |
| `mv.input.text_input_set_keyboard` | Request the Android on-screen keyboard | [keyboard](keyboard.md#android-on-screen-keyboard) |
| `mv.graphics.circle` | Create a circle graphic | [drawing](drawing.md) and [images](images.md) |
| `mv.graphics.rect` | Create a rectangle graphic | [drawing](drawing.md) and [images](images.md) |
| `mv.graphics.region` | Create a drawing region | [drawing](drawing.md) and [images](images.md) |
| `mv.graphics.scroll` | Create a scroll descriptor | [drawing](drawing.md) and [images](images.md) |
| `mv.graphics.animation` | Select automatic animation * | [animations](animations.md) |
| `mv.graphics.animation_elapsed` | Inspect process playback time * | [animations](animations.md) |
| `mv.graphics.animation_finished` | Check completion of a non-looping process animation * | [animations](animations.md) |
| `mv.graphics.graph` | Select a static library graphic by ID or atlas sprite name * | [images](images.md#select-a-static-graphic) |
| `mv.image.load` | Load a PNG image | [images](images.md) |
| `mv.image.size` | Read an image size | [images](images.md) |
| `mv.image.create` | Create a mutable image | [images](images.md#mutable-images) |
| `mv.image.clone` | Copy an image to a new mutable image | [images](images.md#mutable-images) |
| `mv.image.crop` | Copy a region to a new mutable image | [images](images.md#mutable-images) |
| `mv.image.is_mutable` | Check if an image is mutable | [images](images.md#mutable-images) |
| `mv.image.get_pixel` | Read one pixel | [images](images.md#mutable-images) |
| `mv.image.set_pixel` | Replace one pixel | [images](images.md#mutable-images) |
| `mv.image.clear` | Replace all pixels | [images](images.md#mutable-images) |
| `mv.image.fill` | Replace the pixels of a region | [images](images.md#mutable-images) |
| `mv.image.get_pixels` | Read RGBA bytes | [images](images.md#mutable-images) |
| `mv.image.set_pixels` | Replace RGBA bytes | [images](images.md#mutable-images) |
| `mv.image.blit` | Copy pixels between images | [images](images.md#mutable-images) |
| `mv.image.encode` | Return the image as PNG bytes | [images](images.md#mutable-images) |
| `mv.image.save` | Write the image to a PNG file | [images](images.md#mutable-images) |
| `mv.draw.point` | Draw one world pixel | [drawing](drawing.md) |
| `mv.draw.line` | Draw a line | [drawing](drawing.md) |
| `mv.draw.rect` | Draw a rectangle | [drawing](drawing.md) |
| `mv.draw.circle` | Draw a circle | [drawing](drawing.md) |
| `mv.draw.triangle` | Draw a triangle | [drawing](drawing.md) |
| `mv.draw.ellipse` | Draw an ellipse | [drawing](drawing.md) |
| `mv.draw.polygon` | Draw a polygon | [drawing](drawing.md) |
| `mv.draw.polyline` | Draw connected lines | [drawing](drawing.md) |
| `mv.draw.arc` | Draw a curved line | [drawing](drawing.md) |
| `mv.draw.sector` | Draw a circle sector | [drawing](drawing.md) |
| `mv.draw.bezier` | Draw a Bezier curve | [drawing](drawing.md) |
| `mv.draw.text` | Draw text | [drawing](drawing.md) |
| `mv.draw.image` | Draw an image | [images](images.md) |
| `mv.draw.sprite` | Draw an atlas sprite * | [images](images.md) |
| `mv.draw.set_color` | Set the default drawing color | [drawing](drawing.md) |
| `mv.camera.create` | Create an explicit camera | [cameras](cameras.md) |
| `mv.camera.set` | Set a camera position | [cameras](cameras.md) |
| `mv.camera.move` | Move a camera in world units | [cameras](cameras.md) |
| `mv.camera.follow` | Follow a process | [cameras](cameras.md#follow-a-process) |
| `mv.camera.position` | Read a camera position | [cameras](cameras.md) |
| `mv.camera.destroy` | Close an explicit camera | [cameras](cameras.md) |
| `mv.camera.set_zoom` | Set checked uniform zoom | [cameras](cameras.md) |
| `mv.camera.zoom` | Read effective zoom | [cameras](cameras.md) |
| `mv.camera.to_world` | Convert logical screen to world coordinates | [cameras](cameras.md) |
| `mv.camera.to_screen` | Convert world to logical screen coordinates | [cameras](cameras.md) |
| `mv.window.set_mode` | Change the live window mode | [window modes](window-modes.md) |
| `mv.window.mode` | Read the live window mode | [window modes](window-modes.md) |
| `mv.window.set_title` | Set the live window title | [window modes](window-modes.md) |
| `mv.window.size` | Read the live window size | [window modes](window-modes.md) |
| `mv.window.set_size` | Request a live window size | [window modes](window-modes.md) |
| `mv.window.resized` | Read the logical-tick resize snapshot | [window modes](window-modes.md#window-controls) |
| `mv.window.position` | Read signed desktop coordinates | [window modes](window-modes.md#window-controls) |
| `mv.window.set_position` | Request a desktop position | [window modes](window-modes.md#window-controls) |
| `mv.window.center` | Center in the monitor work area | [window modes](window-modes.md#window-controls) |
| `mv.window.minimize` | Request minimization | [window modes](window-modes.md#window-controls) |
| `mv.window.maximize` | Request maximization | [window modes](window-modes.md#window-controls) |
| `mv.window.restore` | Restore normal window state | [window modes](window-modes.md#window-controls) |
| `mv.window.state` | Read observed window state | [window modes](window-modes.md#window-controls) |
| `mv.window.focused` | Read observed window focus | [window modes](window-modes.md#window-controls) |
| `mv.window.to_game` | Convert window coordinates to game coordinates | [window modes](window-modes.md#logical-game-resolution) |
| `mv.collision.circle` | Create a circle shape from a table with `radius` and optional offsets | [collision](collision.md) |
| `mv.collision.rect` | Create a rectangle shape from a table with `width`, `height`, and optional offsets | [collision](collision.md) |
| `mv.collision.overlap` | Test two shapes with optional transforms in `options.a` and `options.b` | [collision](collision.md) |
| `mv.collision.contains` | Test a point against a closed shape | [collision](collision.md) |
| `mv.collision.raycast` | Find first shape contact along a segment | [collision](collision.md) |
| `mv.process.query` | List live colliders in an area | [collision](collision.md) |
| `mv.process.raycast` | Find the closest live collider along a segment | [collision](collision.md) |
| `mv.world.create` | Create a rectangle world | [collision](collision.md) |
| `mv.world.add_rect` | Add an obstacle | [collision](collision.md) |
| `mv.world.overlap` | Find the lowest overlapping ID | [collision](collision.md) |
| `mv.world.sweep` | Sweep a shape against the world | [collision](collision.md) |
| `mv.world.raycast` | Find the closest obstacle along a segment | [collision](collision.md) |
| `mv.world.overlap_all` | List all overlapping obstacle IDs | [collision](collision.md) |
| `mv.world.get_rect` | Copy an obstacle rectangle | [collision](collision.md) |
| `mv.world.update_rect` | Edit an obstacle in place | [collision](collision.md) |
| `mv.world.remove_rect` | Remove an obstacle by ID | [collision](collision.md) |
| `mv.world.rects` | Copy all obstacle rectangles in ID order | [collision](collision.md) |
| `mv.fpg.parse` | Parse an FPG file * | [FPG](fpg.md) |
| `mv.fpg.parse_manifest` | Parse an FPG manifest * | [FPG](fpg.md) |

The `lua_namespace_inventory` test compares this table with functions exposed
by the runtime. It checks both asset-enabled and asset-disabled builds when
those builds run; it does not verify function behavior.
