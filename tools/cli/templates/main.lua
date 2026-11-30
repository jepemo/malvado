require("malvado").import_globals()

local Game = process(function()
  while not key("escape") do
    draw_text {text = "Hello, Malvado!", x = 40, y = 40, size = 30}
    frame()
  end
end)

return {
  title = "My game",
  init = function() Game() end,
}
