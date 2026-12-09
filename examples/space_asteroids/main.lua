-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
mv.import_globals()

local W, H = 800, 600
local score, result = 0, nil

-- Asteroids

local Rock = process(function(self)
  self.graph = load_asset("asteroid.png", {pivot = "center"})

  while true do
    move(self.vx, self.vy)
    self.x = mv.math.wrap(self.x, 0, W)
    self.y = mv.math.wrap(self.y, 0, H)
    turn(1)
    frame()
  end
end, {defaults = {collider = mv.collision.circle {radius = 96}}})

-- Lasers

local Shot = process(function(self)
  self.graph = circle {radius = 3}

  for _ = 1, 90 do
    move(self.vx, self.vy)

    if self.x < 0 or self.x >= W or self.y < 0 or self.y >= H then return end

    local rock = collision(Rock)
    if rock then
      if rock.size > 0.15 then
        for i = 0, 2 do
          local vx, vy = mv.math.displacement(i * 120, 2)
          spawn(Rock, {
            x = rock.x, y = rock.y,
            size = rock.size / 2,
            vx = vx, vy = vy
          }, {attached = false})
        end
      end

      kill(rock)
      score = score + 1
      return
    end

    frame()
  end
end, {defaults = {collider = mv.collision.circle {radius = 3}}})

-- Spaceship

local Ship = process(function(self)
  self.graph = load_asset("spaceship.png", {pivot = "center"})
  local firing = false

  while not result do
    if key(KEY_LEFT) then turn(-4) end
    if key(KEY_RIGHT) then turn(4) end

    local heading = self.angle - 90 -- Keep the ship artwork's original offset.

    if key(KEY_UP) then
      advance(3, heading)
      self.x = mv.math.wrap(self.x, 0, W)
      self.y = mv.math.wrap(self.y, 0, H)
    end

    local pressed = key(KEY_SPACE)
    if pressed and not firing then
      local vx, vy = mv.math.displacement(heading, 7)
      Shot {x = self.x, y = self.y, vx = vx, vy = vy}
    end

    firing = pressed

    if collision(Rock) then result = "Game over!" end
    frame()
  end
end, {defaults = {size = 0.1, collider = mv.collision.circle {radius = 110, offset_y = 10}}})

-- Stars

local Star = process(function(self)
  self.graph = circle {radius = 1}
  self.z = -10
  while true do frame() end
end)

-- Game

local Game = process(function(self)
  self.camera = false
  self.z = 10
  rand_seed(42) -- Keep the star field repeatable.

  for i = 1, 40 do
    Star {x = math.random(W), y = math.random(H)}
  end

  Ship {x = W / 2, y = H / 2}

  for i = 1, 5 do
    Rock {
      x = 80 + i * 130, y = 80 + i * 30,
      size = 0.3,
      vx = i % 2 == 0 and 1.2 or -1.2,
      vy = 0.5
    }
  end

  while not key(KEY_ESCAPE) do
    if score == 20 then result = "You win!" end

    draw_text {text = "Score: " .. score, x = 20, y = 20, size = 24}
    if result then
      draw_text {text = result, x = W // 2, y = 280, size = 28, align = TEXT_ALIGN_CENTER}
    end
    frame()
  end

  -- Fragments are independent so they survive the shot that creates them.
  for _, rock in ipairs(find(Rock)) do kill(rock) end
  kill_tree(self)
end)

return {
  title = "Space Asteroids",
  width = W,
  height = H,
  init = function()
    clear_screen {8, 10, 24, 255}
    Game()
  end
}
