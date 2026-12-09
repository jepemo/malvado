-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local enemies = require("enemies")
local args = mv.game.args()
local info = mv.game.info()
local probe = args[1] == "probe"
local room = args[2] or "3"
local layouts = {
  ["1"] = {x = 170, y = 90, width = 200, height = 70},
  ["3"] = {x = 280, y = 170, width = 80, height = 140},
}
local obstacle = layouts[room]
local player

local Enemy = mv.process(function(self)
  while true do
    mv.move_towards(self, player, enemies.speed * self.delta)
    mv.frame()
  end
end, {defaults = {graph = mv.graphics.circle {radius = 10, color = {235, 90, 90}}}})

local Controller = mv.process(function(self)
  self.world = mv.world_create()
  mv.world_add_rect(self.world, obstacle)
  local pursuers = {}
  for i = 1, enemies.count do
    pursuers[i] = Enemy({x = 170 + i * 95, y = 70 + (i % 2) * 330})
  end
  local mode_error

  while true do
    local dx, dy = 0, 0
    if mv.key(mv.KEY_LEFT) then dx = dx - 1 end
    if mv.key(mv.KEY_RIGHT) then dx = dx + 1 end
    if mv.key(mv.KEY_UP) then dy = dy - 1 end
    if mv.key(mv.KEY_DOWN) then dy = dy + 1 end
    if dx ~= 0 or dy ~= 0 then
      local direction = mv.angle_between({x = 0, y = 0}, {x = dx, y = dy})
      local distance = 100 * self.delta
      self.angle = mv.angle_towards(self.angle, direction, 360 * self.delta)
      mv.world_move(dx * distance, dy * distance)
    end
    local requested_mode
    if mv.key_pressed(mv.KEY_1) then requested_mode = mv.WINDOW_MODE_WINDOWED end
    if mv.key_pressed(mv.KEY_2) then requested_mode = mv.WINDOW_MODE_BORDERLESS end
    if mv.key_pressed(mv.KEY_3) then requested_mode = mv.WINDOW_MODE_FULLSCREEN end
    if requested_mode then
      local ok = pcall(mv.set_window_mode, requested_mode)
      mode_error = not ok and ("Cannot switch to " .. requested_mode) or nil
    end
    if mv.key_pressed(mv.KEY_ESCAPE) then
      for _, enemy in ipairs(pursuers) do enemy:kill() end
      return
    end
    mv.draw_rect {x = obstacle.x, y = obstacle.y, width = obstacle.width,
      height = obstacle.height, color = {255, 165, 70}}
    mv.draw_text {text = ("Room %s | %s %s | mode %s | arrows move, 1-3 mode, Esc exit")
      :format(room, info.name or "?", info.version or "?", mv.window_mode()), x = 12, y = 12, size = 16}
    if mode_error then mv.draw_text {text = mode_error, x = 12, y = 36, size = 16} end
    mv.frame()
  end
end, {defaults = {graph = mv.graphics.circle {radius = 14, color = {70, 190, 255}}}})

return {
  init = function()
    assert((probe or args[1] == "room") and obstacle, "Use room 1 or room 3, or probe 3 for headless verification")
    local asset = assert(io.open(mv.get_assets_dir() .. "/marker.txt"))
    local marker = asset:read("*l")
    asset:close()
    local mode = probe and "headless probe" or mv.window_mode()
    print(("SMOKE %s room=%s name=%s version=%s mode=%s asset=%s")
      :format(args[1], room, info.name or "?", info.version or "?", mode, marker or "?"))
    io.stdout:flush()
    if not probe then player = Controller({x = 100, y = 240}) end
  end,
}
