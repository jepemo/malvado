-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local function report(label)
  local stats = mv.debug_stats()
  local window = stats.resources.window
  if window then
    print(string.format("%s: textures=%d fonts=%d", label,
      window.textures, window.fonts))
  else
    print(label .. ": native window resources unavailable (headless run)")
  end
end

local ImageOwner = mv.process(function(self)
  -- The process field and its retained draw both keep the native image alive.
  self.image = mv.load_image("tile.png")
  mv.draw_image {image = self.image, x = 20, y = 20}
  while true do mv.frame() end
end)

local Sample = mv.process(function(self)
  self.fps = 60
  collectgarbage("collect")
  report("baseline")

  if not mv.debug_stats().resources.window then
    print("Load the image in a windowed run to measure native texture lifetime.")
    return
  end

  local owner = ImageOwner()
  -- The child gets a scheduled activation before the sample is taken.
  for _ = 1, 4 do mv.frame() end
  report("retained by process and draw")

  mv.signal(owner, "kill")
  mv.frame() -- Let scheduler cleanup remove the process and its draw command.
  collectgarbage("collect")
  report("after process cleanup and full GC")
end)

mv.start(function()
  mv.set_assets_dir("../features/image/assets")
  Sample()
end, {title = "Diagnostics resources", width = 100, height = 80})
