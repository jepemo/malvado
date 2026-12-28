#!/usr/bin/env python3
"""Validate the LuaLS type definitions with a real lua-language-server.

Creates temporary projects that use the definitions, runs the language
server's diagnosis, and verifies that valid code is clean and invalid code is
reported. The check requires `lua-language-server` on PATH; it does not run
any Malvado game code.
"""

from pathlib import Path
import json
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TYPES = ROOT / "types"
GLOBAL_PROBE = """
local mv = require("malvado")
mv.import_globals()
print(#asset_read("data.bin"), #asset_read("data.bin", nil))
log(LOG_INFO, "hello")
set_log_level(LOG_OFF)
local current_level = log_level()
local snapshot = debug_stats()

rand_seed()
rand_seed(12345)
local point = {x = 3, y = 4}
local n = lerp(0, 10, 0.5) + inverse_lerp(0, 10, 5) + clamp(12, 0, 10)
n = n + wrap(-1, 0, 10) + remap(5, 0, 10, 0, 20) + approach(0, 10, 2)
n = n + normalize_angle(-90) + lerp_angle(350, 10, 0.5)
n = n + angle_difference(10, 350) + angle_towards(350, 10, 2)
local dx, dy = displacement(90, 2)
local distance_value, angle_value = distance(point), angle_between(point)
dx, dy = direction(point)
start(function()
  set_fps(15)
  set_window_size(640, 480)
end, {fps = 30})
local window_width, window_height = window_size()
local f = font {size = 50}
local title = write {
  font = f,
  text = "Hello, Malvado!",
  x = 400,
  y = 300,
  align = TEXT_ALIGN_CENTER,
  color = WHITE,
}
change_text(title, {align = TEXT_ALIGN_LEFT, color = {255, 100, 100, 180}})
local width, height = text_size(f, "Hello")
draw_text {text = "x", x = 1, y = 2, font = f, align = TEXT_ALIGN_RIGHT,
  color = {r = RED.r, g = RED[2], b = RED.b}}
delete_text(title)
set_color {10, 20, 30}
clear_screen(BLACK)
fade_to {color = TRANSPARENT, duration_ms = 500}
fade_off(25.5)
fade_on()
mv.fade_to {color = mv.colors.BLUE}
mv.fade_off()
mv.fade_on(500)
local view = camera_create {}
local world = world_create()
local wall = {x = 10, y = 10, width = 20, height = 20}
world_add_rect(world, wall)
local shape = collision.circle {radius = 5}
local box = collision.rect {width = 10, height = 20, offset_y = 2}
assert(collision.overlap(shape, box))
assert(rect_contains(wall, 15, 15))
assert(rect_overlaps(wall, wall))
local sweep = world_sweep(world, shape, {dx = 1, dy = 0})
local library = mv.fpg.parse("bytes")
local manifest = mv.fpg.parse_manifest(fpg_json(library))
local graphic = animation_sample(animation(library, {7, 42}), 50)
local index = fpg_id_at(library, 1)
local manifest_count_value = manifest_count(manifest)
local sound = load_sound("jump.wav")
local voice = play_sound(sound, {volume = 0.5})
if voice then
  sound_volume(voice, 1)
  stop_sound(voice)
end
play_music(load_music("music.ogg", {loop = true}))
local Player = process(function(self)
  self.fps = 30
  advance(2)
  advance(self, 2, 90)
  move(1, 2)
  move(self, 1, 2)
  move_towards(point, 2)
  turn(10)
  turn(self, 10)
  turn_towards(point)
  turn_towards(self, point, 5)
  distance(self, point)
  angle_between(self, point)
  direction(self, point)
  self:advance(2)
  self:move(1, 2)
  self:move_towards(point, 2)
  self:turn(10)
  self:turn_towards(point, 5)
  self:distance(point)
  self:angle_between(point)
  self:direction(point)
  self.camera = view
  self.world = world
  self.file = library
  local selected = graph(self.file, 7)
  self.graph = selected
  local first = collision(self)
  local second = process.collision(self, self)
  self.region = region {x = 0, y = 0, width = 64, height = 48}
  self.scroll = scroll(5, 0)
  camera_follow(self)
  camera_follow(view, self)
  local x, y = camera_position()
  camera_set(x, y)
  camera_set(view, x, y)
  camera_move(1, 0)
  camera_move(view, x, y)
  world_collision()
  world_collision {x = 2}
  world_collision(world, self)
  world_move(1, 0)
  world_move(world, self, 1, 0)
  local message, explicit_message = recv(), recv(self)
  local elapsed, explicit_elapsed = animation_elapsed(), animation_elapsed(self)
  assert(animation_finished() == animation_finished(self))
  set_priority(10)
  set_priority(self, 0)
  if message then kill() end
  if explicit_message then assert(kill(self)) end
  self.graph = circle {radius = 20, color = GREEN}
  draw_rect {x = 0, y = 0, width = 4, height = 6, filled = false}
  draw_circle {x = 20, y = 20, radius = 5, color = BLUE}
  draw_line {x1 = 0, y1 = 0, x2 = 4, y2 = 6, thickness = 1.5}
  draw_point {x = 1, y = 2, color = WHITE}
  draw_rect {x = 0, y = 0, width = 40, height = 20, radius = 6, filled = false, thickness = 3}
  draw_circle {x = 20, y = 20, radius = 5, filled = false, thickness = 2.5}
  draw_triangle {x1 = 0, y1 = 0, x2 = 9, y2 = 0, x3 = 0, y3 = 9, filled = false, thickness = 2}
  draw_ellipse {x = 9, y = 9, radius_x = 5, radius_y = 3, angle = 30}
  draw_polygon {points = {{x = 0, y = 0}, {x = 9, y = 0}, {x = 9, y = 9}}, color = RED}
  draw_polyline {points = {{x = 0, y = 0}, {x = 9, y = 9}}, closed = false, thickness = 2}
  draw_arc {x = 9, y = 9, radius = 5, start_angle = 0, sweep_angle = -90, thickness = 2}
  draw_sector {x = 9, y = 9, radius = 5, start_angle = 0, sweep_angle = 90, filled = true}
  draw_bezier {points = {{x = 0, y = 0}, {x = 9, y = 9}, {x = 18, y = 0}}}
  local image = load_image("sheet.png")
  local canvas = image_create(8, 8, RED)
  local editable = load_image("sheet.png", {mutable = true})
  local asset = load_asset("sheet.png", {mutable = true, pivot = "center"})
  image_blit(canvas, image_crop(editable, {x = 0, y = 0, width = 4, height = 4}), {x = 2, blend = "replace"})
  ---@cast asset MvImage
  asset:fill(BLUE, {x = 0, y = 0, width = 1, height = 1})
  canvas:set_pixel(0, 0, canvas:get_pixel(1, 1))
  canvas:set_pixels(canvas:clone():get_pixels())
  storage_write("canvas.png", image_encode(canvas, "png"))
  assert(image_is_mutable(canvas) and canvas:save("canvas.png"))
  local atlas = parse_atlas(image, "{}")
  local named = graph(atlas, "one")
  local contextual = graph("one")
  local info = atlas_sprite_info(atlas, "one")
  local id = atlas_sprite_id(atlas, "one")
  local converted = fpg_png(library, 7, {transparent_zero = true})
  local sprite_id = atlas_animation_frame(atlas, "walk", 10.5, {loop = false})
  local tag_color = atlas_animation_color(atlas, "walk")
  local repeats = atlas_animation_repeats(atlas, "walk")
  self.graph = animation(atlas, "walk", {loop = false})
  self.graph = animation("walk", {loop = true})
  self.graph = animation({1, 2}, {fps = 12})
  draw_image {image = image, x = 0.5, y = 0, pivot = "center"}
  draw_sprite {atlas = atlas, id = 42, x = 10, y = 10, angle = 90}
  self.custom = 1
  local v = self.custom
  while true do frame() end
end)
local player = Player {}
children(player, {type = Player})
descendants(player, {relation = "creation"})
signal_tree(player, SIGNAL_FREEZE, {relation = "ownership"})
kill_tree(player, {relation = "creation"})
---@type MvProcessStatusName
local player_status = status(player)
if player_status == STATUS_DEAD then print(player.reason) end

local a = write {font = f, text = "x", x = 1, y = 2, align = "bogus"}
local b = write {font = f, text = "x", x = 1, y = 2, color = {1, 2, 3}}
local c = missing_global_function()
"""
NAMESPACED_PROBE = """
local mv = require("malvado")
print(#mv.asset_read("data.bin"), #mv.asset_read("data.bin", nil))
mv.debug.log(mv.LOG_INFO, "hello")
mv.debug.set_log_level(mv.LOG_OFF)
local current_level = mv.debug.log_level()
local snapshot = mv.debug.stats()
assert(snapshot.processes.total >= 0)
mv.rand_seed()
mv.rand_seed(12345)
local point = {x = 3, y = 4}
local n = mv.lerp(0, 10, 0.5) + mv.inverse_lerp(0, 10, 5) + mv.clamp(12, 0, 10)
n = n + mv.wrap(-1, 0, 10) + mv.remap(5, 0, 10, 0, 20) + mv.approach(0, 10, 2)
n = n + mv.normalize_angle(-90) + mv.lerp_angle(350, 10, 0.5)
n = n + mv.angle_difference(10, 350) + mv.angle_towards(350, 10, 2)
local dx, dy = mv.displacement(90, 2)
local distance_value, angle_value = mv.distance(point), mv.angle_between(point)
dx, dy = mv.direction(point)
mv.start(function()
  mv.set_fps(15)
  mv.set_window_size(640, 480)
end, {fps = 30})
local window_width, window_height = mv.window_size()
local f = mv.font {size = 50}
local id = mv.write {font = f, text = "x", x = 1, y = 2}
mv.change_text(id, {text = "y", align = mv.TEXT_ALIGN_RIGHT, color = {r = 1, g = 2, b = 3, a = 120}})
mv.draw_text {text = "x", x = 1, y = 2, font = f, align = mv.TEXT_ALIGN_CENTER}
mv.draw_text {text = "x", x = 1, y = 2, align = mv.TEXT_ALIGN_LEFT}
mv.set_color(mv.colors.RED)
mv.circle {radius = 2, color = {r = 2, g = 0, b = 0}}
mv.graphics.rect {width = 2, height = 2, color = mv.colors.PINK, pivot = "top-left"}
mv.draw_line {x1 = 0, y1 = 0, x2 = 2, y2 = 2, color = mv.colors.YELLOW}
mv.draw.set_color(mv.colors.RED)
mv.draw.sector {x = 9, y = 9, radius = 5, start_angle = 0, sweep_angle = 90}
mv.draw.polyline {points = {{x = 0, y = 0}, {x = 9, y = 9}}, closed = false}
mv.draw_arc {x = 9, y = 9, radius = 5, start_angle = 0, sweep_angle = 90}
local image = mv.load_image("sheet.png")
local canvas = mv.image.create(8, 8)
mv.image.clear(canvas, mv.colors.WHITE)
mv.image.save(mv.image.clone(canvas), "canvas.png")
local atlas = mv.parse_aseprite(image, "{}")
mv.draw_image {
  image = image, x = 10, y = 10, source = {x = 1, y = 2, width = 3, height = 4},
  pivot = {x = 1.5, y = 2}, scale = 2, angle = 90,
}
mv.draw_sprite {atlas = atlas, id = 42, x = 10.5, y = 10}
local clip = mv.graphics.region {x = 0, y = 0, width = 64, height = 48}
local view = mv.camera_create {viewport = clip}
local x, y = mv.camera_position(view)
mv.camera_move(view, x, y)
mv.camera_move(1, 0)
mv.camera_set(0, 0)
local world = mv.world_create()
local shape = mv.collision.circle {radius = 5}
local box = mv.collision.rect {width = 10, height = 20}
assert(mv.collision.overlap(shape, box, {a = {x = 1}}))
local bounds = {x = 0, y = 0, width = 10, height = 10}
assert(mv.rect_overlaps(bounds, bounds) and mv.rect_contains(bounds, 1, 1))
local hit = mv.world_sweep(world, shape, {angle = 45, dx = 1, dy = 0})
local file = mv.fpg.parse("bytes")
local manifest = mv.fpg.parse_manifest(mv.fpg_json(file))
local opaque = mv.manifest_transparent_zero(manifest)
local sound = mv.load_sound("jump.wav")
local voice = mv.play_sound(sound)
if voice and mv.sound_playing(voice) then
  mv.pause_sound(voice)
  mv.resume_sound(voice)
end
mv.play_music(mv.load_music("music.ogg"))
local actor = mv.process(function(self)
  mv.advance(2)
  mv.advance(self, 2, 90)
  mv.move(1, 2)
  mv.move(self, 1, 2)
  mv.move_towards(point, 2)
  mv.turn(10)
  mv.turn(self, 10)
  mv.turn_towards(point)
  mv.turn_towards(self, point, 5)
  mv.distance(self, point)
  mv.angle_between(self, point)
  mv.direction(self, point)
  self:advance(2)
  self:move(1, 2)
  self:move_towards(point, 2)
  self:turn(10)
  self:turn_towards(point, 5)
  self:distance(point)
  self:angle_between(point)
  self:direction(point)
  self.file = atlas
  self.world = world
  local target = mv.process(function() end)
  local detected = mv.collision(target)
  local explicit = mv.process.collision(self, target)
  local handle_hit = mv.collision(self)
  local method_hit = self:collision(target)
  local world_x, world_y = view:position()
  self.world:move(self, world_x, world_y)
  mv.camera_follow(self)
  mv.camera_set(view, 20, 40)
  mv.world_collision()
  mv.world_collision {y = 2}
  mv.world_collision(world, self, {x = 2})
  local message, explicit_message = mv.recv(), mv.recv(self)
  mv.process.recv()
  mv.process.recv(self)
  local elapsed, explicit_elapsed = mv.animation_elapsed(), mv.animation_elapsed(self)
  local graphics_elapsed, graphics_explicit = mv.graphics.animation_elapsed(), mv.graphics.animation_elapsed(self)
  assert(mv.animation_finished() == mv.animation_finished(self))
  assert(mv.graphics.animation_finished() == mv.graphics.animation_finished(self))
  assert(self:animation_finished() == mv.animation_finished(self))
  mv.set_priority(10)
  mv.set_priority(self, 0)
  mv.process.set_priority(10)
  mv.process.set_priority(self, 0)
  if message then mv.kill() end
  if explicit_message then assert(mv.kill(self)) end
  if elapsed then mv.process.kill() end
  if explicit_elapsed then assert(mv.process.kill(self)) end
  self.graph = mv.animation_sample(mv.animation(atlas, {1, 2}), 50)
  self.graph = mv.graphics.graph(42)
  self.graph = mv.graphics.graph(atlas, "one")
  self.graph = mv.graphics.graph("one")
  self.graph = mv.graph(atlas, "one")
  self.graph = mv.graphics.animation(atlas, {1, 2}, {fps = 8})
  self.graph = mv.graphics.animation({1, 2}, {fps = 12, loop = false})
  self.graph = mv.graphics.animation(atlas, "walk", {loop = false})
  self.graph = mv.graphics.animation("walk", {loop = true})
end)
actor {}
mv.camera_destroy(view)
local method_camera = mv.camera_create {}
method_camera:set(10, 20)
method_camera:move(2, 3)
local cx, cy = method_camera:position()
local method_world = mv.world_create()
method_world:add_rect {x = cx, y = cy, width = 10, height = 10}
method_world:overlap(mv.collision.circle {radius = 1}, {x = cx})
local method_image = mv.load_image("logo.png")
local iw, ih = method_image:size()
local method_atlas = mv.parse_atlas(method_image, "{}")
local method_sprite = method_atlas:graph("one")
local method_info = method_atlas:sprite_info("one")
local named_info = mv.atlas_sprite_info(method_atlas, "one")
local sprite_id = mv.atlas_animation_frame(method_atlas, "walk", 10.5, {loop = false})
local method_id = method_atlas:animation_frame("walk", 10.5, {loop = false})
local tag_color = mv.atlas_animation_color(method_atlas, "walk")
local repeats = mv.atlas_animation_repeats(method_atlas, "walk")
local method_fpg = mv.fpg.parse("")
local method_png = method_fpg:png(7, {transparent_zero = true})
local rgba = mv.fpg_rgba(method_fpg, 7, {})
local converted_image = mv.fpg_image(method_fpg, 7, {transparent_zero = false})
local method_manifest = mv.fpg.parse_manifest(method_fpg:json())
local fpg_graph = mv.graph(method_fpg, 7)
local manifest_graph = mv.graphics.graph(method_manifest, 7)
local sound = mv.load_sound("tone.wav")
local voice = sound:play {volume = 0.5}
if voice then
  voice:set_volume(0.75)
  voice:stop()
end
local music = mv.load_music("music.ogg")
music:play()
music:update()
music:stop()
local MethodActor = mv.process(function(self)
  self:set_priority(5)
  self:send({width = iw, height = ih})
  self:recv()
  self:signal(mv.SIGNAL_SLEEP)
  method_camera:follow(self)
  method_world:collision(self, {x = cx, y = cy})
  method_world:move(self, 2, 3)
  self.graph = method_manifest:graph(7)
  self.graph = mv.animation(method_atlas, {1, 2}):sample(300)
end)
local method_actor = MethodActor {}
mv.children(method_actor, {type = MethodActor})
mv.process.descendants(method_actor, {type = MethodActor, relation = "creation"})
method_actor:children({type = MethodActor})
method_actor:descendants({relation = "ownership"})
mv.signal_tree(method_actor, mv.SIGNAL_WAKEUP, {relation = "ownership"})
mv.process.kill_tree(method_actor, {relation = "creation"})
method_actor:kill_tree({relation = "ownership"})
---@type MvProcessStatusName
local method_status = mv.process.status(method_actor)
if method_status == mv.process.STATUS_DEAD then print(mv.STATUS_DEAD) end
method_actor:kill()
method_camera:destroy()
local current = mv.fade_color()
mv.set_color({current[1], current[2], current[3], current[4]})
local w, h = mv.text_size(id)
"""
COLOR_PROBE = """
local mv = require("malvado")
local color = mv.rgb(10, 20, 30)
color[1] = 12
color[4] = 90
---@type integer
local channel = color[1]
local palette = mv.palette_create({color, mv.colors.WHITE})
---@type integer
local index = mv.palette_find(palette, color)
local entry = palette:get(0)
entry[1] = channel
local snapshot = palette:colors()
snapshot[1][4] = 90
mv.palette_get(palette, index)[4] = 90
mv.palette_colors(palette)[1][1] = channel
mv.palette.get(palette, index)[4] = 90
mv.palette.colors(palette)[1][1] = channel
palette:rotate({first = 0, last = 1, steps = -1})
mv.palette_rotate(palette, {first = 0, last = 1})
"""

def run_luals(directory):
    result = subprocess.run(
        ["lua-language-server", "--check=.", "--checklevel=Warning",
         "--check_format=pretty"],
        cwd=directory, capture_output=True, text=True)
    output = (result.stdout + result.stderr)
    return re.sub(r"\x1b\[[0-9;]*m", "", output)


def write_luarc(directory, with_globals):
    library = [str(TYPES / "lib")]
    if with_globals:
        library.append(str(TYPES / "globals"))
    (directory / ".luarc.json").write_text(json.dumps({
        "runtime.version": "Lua 5.4",
        "workspace.library": library,
        "workspace.checkThirdParty": False,
    }, indent=2) + "\n", encoding="utf-8")


def diagnose(output, name):
    """Return (line, message) pairs reported for one probe file."""
    found = []
    for match in re.finditer(rf"^{re.escape(name)}:(\d+):\d+ \[Warning\] ([^\n]+)", output, re.MULTILINE):
        found.append((int(match.group(1)), match.group(2)))
    return found


def diagnose_project(project, prefix, failures):
    name = "positional-constructors.lua"
    constructors = [(f"{prefix}camera_create", "0, 0"), (f"{prefix}region", "0, 0, 1, 1")]
    if prefix:
        constructors.append(("mv.graphics.region", "0, 0, 1, 1"))
    (project / name).write_text(
        'local mv = require("malvado")\nmv.import_globals()\n' +
        "".join(f"{function}({arguments})\n" for function, arguments in constructors),
        encoding="utf-8")
    output = run_luals(project)
    diagnostics = diagnose(output, name)
    for line, (function, _) in enumerate(constructors, 3):
        if not any(number == line and message.startswith("Cannot assign `integer`")
                   for number, message in diagnostics):
            failures.append(f"{project.name}: positional {function} was not reported")
    return output


def main():
    if not shutil.which("lua-language-server"):
        print("lua-language-server is not on PATH", file=sys.stderr)
        return 1
    failures = []
    palette_fields = set(re.findall(
        r"^---@field (\w+) MvPaletteColor ", (TYPES / "lib/colors.d.lua").read_text(), re.MULTILINE))
    global_colors = set(re.findall(
        r"^---@type MvPaletteColor\n(\w+) =", (TYPES / "globals/malvado-globals.d.lua").read_text(), re.MULTILINE))
    documented_colors = set(re.findall(
        r"`mv\.colors\.(\w+)`", (ROOT / "docs/api/lua-globals.md").read_text()))
    if not palette_fields or palette_fields != global_colors or palette_fields != documented_colors:
        failures.append("palette fields, globals declarations, and global exports differ")
    public_functions = {
        name for name in re.findall(r"^\| `([a-z_]+)` \| `mv\.\1`",
                                   (ROOT / "docs/api/lua-globals.md").read_text(), re.MULTILINE)
        if name not in {"process", "collision"}
    }
    for definitions, prefix in [("lib/malvado.d.lua", r"malvado\."), ("globals/malvado-globals.d.lua", "")]:
        declared = set(re.findall(rf"^function {prefix}(\w+)\(", (TYPES / definitions).read_text(), re.MULTILINE))
        missing = sorted(public_functions - declared)
        if missing:
            failures.append(f"{definitions} has no declarations for {', '.join(missing)}")
        legacy_only = sorted(declared & {"get_screen_width", "get_screen_height"})
        if legacy_only:
            failures.append(f"{definitions} declares legacy-only functions: {', '.join(legacy_only)}")
    with tempfile.TemporaryDirectory(prefix="malvado-luals-") as temporary:
        # Project with globals enabled: the import_globals style must be clean
        # except for the deliberate invalid calls at the end.
        project = Path(temporary) / "globals-project"
        project.mkdir()
        write_luarc(project, with_globals=True)
        (project / "probe.lua").write_text(GLOBAL_PROBE, encoding="utf-8")
        output = diagnose_project(project, "", failures)
        messages = diagnose(output, "probe.lua")
        if not any(item[1].startswith("Cannot assign `string`") for item in messages):
            failures.append("globals project: align = \"bogus\" was not reported")
        if not any("missing_global_function" in item[1] for item in messages):
            failures.append("globals project: the unknown global was not reported")
        for line, message in messages:
            if message.startswith("Cannot assign `string`") or "missing_global_function" in message:
                continue
            failures.append(f"globals project: unexpected diagnostic on line {line}: {message}")

        # Namespaced project without the globals definitions: the global style
        # must stay undefined, proving the globals file is opt-in.
        project = Path(temporary) / "namespaced-project"
        project.mkdir()
        write_luarc(project, with_globals=False)
        (project / "probe.lua").write_text(NAMESPACED_PROBE, encoding="utf-8")
        (project / "probe-globals.lua").write_text("write {}\nprint(RED)\n", encoding="utf-8")
        (project / "bad-drawing.lua").write_text(
            'local mv = require("malvado")\n'
            'local image = mv.load_image("sheet.png")\n'
            'mv.draw_image {image = image, x = 0, y = 0, scale = "large"}\n'
            'mv.draw_text {text = "x", x = 1, y = 2, align = "middle"}\n'
            'mv.draw.polygon {points = {{x = 0, y = 0}, {x = "9", y = 0}, {x = 9, y = 9}}}\n',
            encoding="utf-8")
        (project / "bad-methods.lua").write_text(
            'local mv = require("malvado")\n'
            'local view = mv.camera_create {}\n'
            'view:move("right", 2)\n'
            'local world = mv.world_create()\n'
            'world:destroy()\n'
            'local shape = mv.collision.circle {radius = 1}\n'
            'shape:overlap(shape)\n',
            encoding="utf-8")
        invalid_atlas_queries = [
            'mv.atlas_animation_frame(atlas, "walk", 10.5, false)',
            'atlas:animation_frame("walk", 10.5, false)',
        ]
        (project / "bad-animations.lua").write_text(
            'local mv = require("malvado")\n'
            'local atlas = mv.parse_atlas(mv.load_image("sheet.png"), "{}")\n'
            + "\n".join(invalid_atlas_queries)
            + "\n---@type MvNamedAnimationOptions\nlocal options = {}\noptions.fps = 12\n",
            encoding="utf-8")
        (project / "bad-process-fields.lua").write_text(
            'local mv = require("malvado")\n'
            'local atlas = mv.parse_atlas(mv.load_image("sheet.png"), "{}")\n'
            '---@param self MvProcess\n'
            'local function actor(self)\n'
            '  self.graph = atlas\n'
            '  self.file = mv.graph(atlas, 1)\n'
            '  self.world = atlas\n'
            '  mv.process.collision(self, "actor")\n'
            'end\n',
            encoding="utf-8")
        invalid_asset_calls = [
            'fpg:graph("7")',
            'mv.fpg_png(fpg, 7, true)',
            'fpg:json(true)',
        ]
        (project / "bad-assets.lua").write_text(
            'local mv = require("malvado")\n'
            'local fpg = mv.fpg.parse("")\n'
            + "\n".join(invalid_asset_calls) + "\n",
            encoding="utf-8")
        (project / "bad-tree-options.lua").write_text(
            'local mv = require("malvado")\n'
            'local Actor = mv.process(function() end)\n'
            '---@type MvTreeSignalOptions\n'
            'local options = {relation = "ownership"}\n'
            'options.type = Actor\n'
            'mv.process.kill_tree(Actor {}, options)\n',
            encoding="utf-8")
        (project / "colors.lua").write_text(COLOR_PROBE, encoding="utf-8")
        (project / "bad-colors.lua").write_text(
            'local mv = require("malvado")\n'
            'local palette = mv.palette_create({mv.colors.BLACK, mv.colors.WHITE})\n'
            'mv.palette_rotate(palette, 0, 1)\n'
            '---@type MvPaletteRotateOptions\n'
            'local options = {first = 0, last = 1}\n'
            'options.invalid = true\n'
            'palette:rotate({first = 0, last = 1, steps = "one"})\n'
            'print(palette:get(0).r)\n'
            'print(palette:colors()[1].r)\n',
            encoding="utf-8")
        output = diagnose_project(project, "mv.", failures)
        if diagnose(output, "colors.lua"):
            failures.append(f"namespaced project: valid color and palette usage reported: {diagnose(output, 'colors.lua')}")
        bad_colors = {line for line, _ in diagnose(output, "bad-colors.lua")}
        for line in (3, 6, 7):
            if line not in bad_colors:
                failures.append(f"namespaced project: invalid palette rotation on line {line} was not reported")
        for line in (8, 9):
            if not any(number == line and "Undefined field `r`" in message
                       for number, message in diagnose(output, "bad-colors.lua")):
                failures.append(f"namespaced project: named channel on line {line} was not rejected")
        bad_fields = {line for line, _ in diagnose(output, "bad-process-fields.lua")}
        for line in range(5, 9):
            if line not in bad_fields:
                failures.append(f"namespaced project: invalid process usage on line {line} was not reported")
        bad_assets = {line for line, _ in diagnose(output, "bad-assets.lua")}
        for line, call in enumerate(invalid_asset_calls, 3):
            if line not in bad_assets:
                failures.append(f"namespaced project: invalid asset call was not reported: {call}")
        bad_animations = {line for line, _ in diagnose(output, "bad-animations.lua")}
        for line, call in enumerate(invalid_atlas_queries, 3):
            if line not in bad_animations:
                failures.append(f"namespaced project: invalid atlas query was not reported: {call}")
        if len(invalid_atlas_queries) + 5 not in bad_animations:
            failures.append("namespaced project: named animation options should reject fps")
        if not any(line == 5 and "MvTreeSignalOptions" in message and "(inject-field)" in message
                   for line, message in diagnose(output, "bad-tree-options.lua")):
            failures.append("namespaced project: tree signal options should reject a type filter")
        bad_methods = diagnose(output, "bad-methods.lua")
        if not any(line == 3 and "Cannot assign `string`" in message
                   for line, message in bad_methods):
            failures.append("namespaced project: camera:move should reject a string displacement")
        for line, method in [(5, "destroy"), (7, "overlap")]:
            if not any(number == line and f"Undefined field `{method}`" in message
                       for number, message in bad_methods):
                failures.append(f"namespaced project: unsupported method {method} was not reported")
        if not any(line == 3 and "Cannot assign `string`" in message
                   for line, message in diagnose(output, "bad-drawing.lua")):
            failures.append("namespaced project: draw_image should reject a string scale")
        if not any(line == 4 and "Cannot assign `string`" in message
                   for line, message in diagnose(output, "bad-drawing.lua")):
            failures.append("namespaced project: draw_text should reject unknown alignment")
        if not any(line == 5 and "Cannot assign `string`" in message
                   for line, message in diagnose(output, "bad-drawing.lua")):
            failures.append("namespaced project: draw.polygon should reject a string coordinate")
        if "probe-globals.lua:1:1 [Warning] Undefined global `write`" not in output:
            failures.append("namespaced project: global `write` should be undefined")
        if "Undefined global `RED`" not in output:
            failures.append("namespaced project: global `RED` should be undefined")
        if "probe.lua" in output and "[Warning]" in output:
            for line in output.splitlines():
                if line.startswith("probe.lua:"):
                    failures.append(f"namespaced project: unexpected diagnostic: {line.strip()}")
    for failure in failures:
        print(f"luals: {failure}", file=sys.stderr)
    if failures:
        return 1
    print("PASS: LuaLS definitions validate with a real language server")
    return 0


if __name__ == "__main__":
    sys.exit(main())
