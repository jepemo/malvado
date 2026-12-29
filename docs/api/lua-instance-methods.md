# Lua instance methods

Use procedural calls from the Malvado module or import them as globals. A
managed handle also supports optional method syntax for the operations below.
For example, both lines move the same camera by the same amount.

```lua
local mv = require("malvado")
local camera = mv.camera_create {}

mv.camera_move(camera, 10, 20)
camera:move(10, 20)
```

Lua passes the receiver as the first argument. You can also save the function
and pass the receiver yourself, as in `local move = camera.move` followed by
`move(camera, 10, 20)`. Both forms use the same operation, arguments, return
values, and resource rules as the explicit procedural call. Methods work
with or without `import_globals()`.

In the tables, `?` marks an optional argument. The procedural names are module
fields unless a namespace is shown.

## Cameras, worlds, images and animations

Camera methods select an explicit camera. World methods that act on a process
require its handle. Use the procedural forms for the main camera or the
current process and its world. An image requires an open window to load, and
animation descriptors require asset support.

| Instance method | Explicit procedural call |
| --- | --- |
| `camera:set(x, y)` | `camera_set(camera, x, y)` |
| `camera:move(dx, dy)` | `camera_move(camera, dx, dy)` |
| `camera:follow(target)` | `camera_follow(camera, target)` |
| `camera:position()` | `camera_position(camera)` |
| `camera:set_zoom(zoom)` | `camera_set_zoom(camera, zoom)` |
| `camera:zoom()` | `camera_zoom(camera)` |
| `camera:to_world(x, y)` | `camera_to_world(camera, x, y)` |
| `camera:to_screen(x, y)` | `camera_to_screen(camera, x, y)` |
| `camera:destroy()` | `camera_destroy(camera)` |
| `world:add_rect(rect)` | `world_add_rect(world, rect)` |
| `world:overlap(shape, transform?)` | `world_overlap(world, shape, transform?)` |
| `world:raycast(from, to)` | `world_raycast(world, from, to)` |
| `world:overlap_all(shape, transform?)` | `world_overlap_all(world, shape, transform?)` |
| `world:get_rect(id)` | `world_get_rect(world, id)` |
| `world:update_rect(id, options)` | `world_update_rect(world, id, options)` |
| `world:remove_rect(id)` | `world_remove_rect(world, id)` |
| `world:rects()` | `world_rects(world)` |
| `world:sweep(shape, options)` | `world_sweep(world, shape, options)` |
| `world:collision(process, options?)` | `world_collision(world, process, options?)` |
| `world:move(process, dx, dy)` | `world_move(world, process, dx, dy)` |
| `image:size()` | `image_size(image)` |
| `image:clone()` | `image_clone(image)` |
| `image:crop(region)` | `image_crop(image, region)` |
| `image:is_mutable()` | `image_is_mutable(image)` |
| `image:get_pixel(x, y)` | `image_get_pixel(image, x, y)` |
| `image:set_pixel(x, y, color)` | `image_set_pixel(image, x, y, color)` |
| `image:clear(color?)` | `image_clear(image, color?)` |
| `image:fill(color, region)` | `image_fill(image, color, region)` |
| `image:get_pixels(region?)` | `image_get_pixels(image, region?)` |
| `image:set_pixels(pixels, region?)` | `image_set_pixels(image, pixels, region?)` |
| `image:blit(source, options?)` | `image_blit(image, source, options?)` |
| `image:encode(format)` | `image_encode(image, format)` |
| `image:save(path)` | `image_save(image, path)` |
| `animation:sample(elapsed_ms)` | `animation_sample(animation, elapsed_ms)` |

See [cameras](cameras.md), [static worlds](collision.md), [images](images.md),
and [animation sampling](animations.md#explicit-sampling).

## Process handles

A built-in property such as `status` or `priority` still holds a value. A custom
field takes precedence over a method with the same name. This includes a field
set to `false` and a function you assign for use with `:`. Assign `nil` to a custom
field to restore method lookup.

After a process ends, its custom fields are released. The handle still lets you
call its methods. Each operation handles an ended process as its procedural
form does. For example, `handle:alive()` and a repeated `handle:kill()` return
`false`. A process that kills itself stops immediately. Sending a message with
`handle:send(message)` queues it for that handle. The `animation_elapsed` and
`animation_finished` methods require asset support.

The movement and point-query methods use the receiver as the explicit process
or first point. `advance` accepts an optional angle, and `turn_towards` accepts
an optional maximum angle; pass `nil` to use the native default for either.
Targets can be live process handles or finite `{x = ..., y = ...}` tables.

| Instance method | Explicit procedural call |
| --- | --- |
| `handle:kill()` | `kill(handle)` |
| `handle:alive()` | `alive(handle)` |
| `handle:signal(signal)` | `signal(handle, signal)` |
| `handle:signal_tree(signal, options?)` | `signal_tree(handle, signal, options?)` |
| `handle:kill_tree(options?)` | `kill_tree(handle, options?)` |
| `handle:send(message)` | `send(handle, message)` |
| `handle:recv()` | `recv(handle)` |
| `handle:children(options?)` | `children(handle, options?)` |
| `handle:descendants(options?)` | `descendants(handle, options?)` |
| `handle:animation_elapsed()` | `animation_elapsed(handle)` |
| `handle:animation_finished()` | `animation_finished(handle)` |
| `handle:collision(target)` | `mv.process.collision(handle, target)` |
| `handle:collisions(target)` | `mv.process.collisions(handle, target)` |
| `handle:set_priority(priority)` | `set_priority(handle, priority)` |
| `handle:advance(distance, angle?)` | `advance(handle, distance, angle?)` |
| `handle:move(dx, dy)` | `move(handle, dx, dy)` |
| `handle:move_towards(target, distance)` | `move_towards(handle, target, distance)` |
| `handle:turn(angle)` | `turn(handle, angle)` |
| `handle:turn_towards(target, max_angle?)` | `turn_towards(handle, target, max_angle?)` |
| `handle:distance(target)` | `distance(handle, target)` |
| `handle:angle_between(target)` | `angle_between(handle, target)` |
| `handle:direction(target)` | `direction(handle, target)` |

See the [process guide](lua-processes.md) for the scheduler, mailbox, and tree
relations.

## Sound, voices and music

`sound:play(options)` starts one independent voice and returns its handle.
It returns `nil` if all voice slots are in use. Stop, pause, resume, and set the
volume through the voice handle. A music handle controls its stream. Loading
sound or music requires audio support and a graphical session.

| Instance method | Explicit procedural call |
| --- | --- |
| `sound:play(options?)` | `play_sound(sound, options?)` |
| `voice:stop()` | `stop_sound(voice)` |
| `voice:pause()` | `pause_sound(voice)` |
| `voice:resume()` | `resume_sound(voice)` |
| `voice:is_playing()` | `sound_playing(voice)` |
| `voice:set_volume(volume)` | `sound_volume(voice, volume)` |
| `music:play()` | `play_music(music)` |
| `music:update()` | `update_music(music)` |
| `music:stop()` | `stop_music(music)` |
| `music:pause()` | `pause_music(music)` |
| `music:resume()` | `resume_music(music)` |
| `music:is_playing()` | `music_playing(music)` |
| `music:set_volume(volume)` | `music_volume(music, volume)` |

See the [audio guide](audio.md) for playback and voice lifetime.

## Atlas, FPG and FPG manifest

These methods require asset support. The explicit graph selectors use the
library you pass and share the procedural graphic cache. A graph can supply
geometry in headless mode. Drawing it requires source images, and `fpg:image()`
requires an open window when it finds the requested sprite.

| Instance method | Explicit procedural call |
| --- | --- |
| `atlas:sprite_info(id_or_name)` | `atlas_sprite_info(atlas, id_or_name)` |
| `atlas:sprite_id(name)` | `atlas_sprite_id(atlas, name)` |
| `atlas:animation_frame(name, elapsed_ms, options?)` | `atlas_animation_frame(atlas, name, elapsed_ms, options?)` |
| `atlas:animation_color(name)` | `atlas_animation_color(atlas, name)` |
| `atlas:animation_repeats(name)` | `atlas_animation_repeats(atlas, name)` |
| `atlas:pivot_color()` | `atlas_pivot_color(atlas)` |
| `atlas:graph(id_or_name)` | `graph(atlas, id_or_name)` |
| `fpg:count()` | `fpg_count(fpg)` |
| `fpg:id_at(index)` | `fpg_id_at(fpg, index)` |
| `fpg:palette()` | `fpg_palette(fpg)` |
| `fpg:gamma()` | `fpg_gamma(fpg)` |
| `fpg:sprite(id)` | `fpg_sprite(fpg, id)` |
| `fpg:point(id, index)` | `fpg_point(fpg, id, index)` |
| `fpg:rgba(id, options?)` | `fpg_rgba(fpg, id, options?)` |
| `fpg:image(id, options?)` | `fpg_image(fpg, id, options?)` |
| `fpg:png(id, options?)` | `fpg_png(fpg, id, options?)` |
| `fpg:json(options?)` | `fpg_json(fpg, options?)` |
| `fpg:graph(id)` | `graph(fpg, id)` |
| `manifest:count()` | `manifest_count(manifest)` |
| `manifest:id_at(index)` | `manifest_id_at(manifest, index)` |
| `manifest:palette()` | `manifest_palette(manifest)` |
| `manifest:gamma()` | `manifest_gamma(manifest)` |
| `manifest:sprite(id)` | `manifest_sprite(manifest, id)` |
| `manifest:point(id, index)` | `manifest_point(manifest, id, index)` |
| `manifest:transparent_zero()` | `manifest_transparent_zero(manifest)` |
| `manifest:graph(id)` | `graph(manifest, id)` |

See [atlases](managed-atlases.md) and [FPG files](fpg.md) for format and loading
requirements.

## Other operations

[Timers](timing.md#one-shot-timers) support `:elapsed()`, `:remaining()`,
`:finished()`, `:reset(ms?)`, `:pause()`, `:resume()` and `:paused()`.

| Method | Procedure | Purpose |
| --- | --- | --- |
| `timer:elapsed()` | `mv.timer.elapsed(timer)` | Read elapsed milliseconds. |
| `timer:remaining()` | `mv.timer.remaining(timer)` | Read remaining milliseconds. |
| `timer:finished()` | `mv.timer.finished(timer)` | Check expiration. |
| `timer:reset(milliseconds?)` | `mv.timer.reset(timer, milliseconds?)` | Restart the countdown. |
| `timer:pause()` | `mv.timer.pause(timer)` | Pause elapsed time. |
| `timer:resume()` | `mv.timer.resume(timer)` | Continue the countdown. |
| `timer:paused()` | `mv.timer.paused(timer)` | Check explicit pause. |

Palette handles provide method syntax for each operation on an existing
palette. Constructors remain procedural. Palette indexes are zero-based;
`palette_colors` returns a separate table.

| Instance method | Explicit procedural call |
| --- | --- |
| `palette:size()` | `palette_size(palette)` |
| `palette:get(index)` | `palette_get(palette, index)` |
| `palette:set(index, color)` | `palette_set(palette, index, color)` |
| `palette:colors()` | `palette_colors(palette)` |
| `palette:clone()` | `palette_clone(palette)` |
| `palette:find(color)` | `palette_find(palette, color)` |
| `palette:rotate({first = integer, last = integer, steps = integer?})` | `palette_rotate(palette, {first = integer, last = integer, steps = integer?})` |

Use `mv.collision.overlap(a, b, options)` to test geometric shapes. That form
keeps the two operands and their named `a` and `b` transforms together. Use
`get_priority(handle)` and `status(handle)` for procedural process reads, or
read `handle.priority` and `handle.status` as properties. Both status reads
return `STATUS_DEAD` for a terminated process during the run.
`children` and `descendants` default to ownership and accept a constructor
filter. `signal_tree` and `kill_tree` default to creation and accept only
the `relation` option.

Use procedural calls for global services, contextual shortcuts such as
`world_move(dx, dy)` and `graph(selector)`, and constructors such as `animation`
and `parse_atlas`. Rectangle options and font descriptors are tables.
Persistent text operations select text by numeric ID. Regions, scrolls,
and graphics are values you pass to the drawing or process API.
