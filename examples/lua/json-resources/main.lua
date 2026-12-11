local mv = require("malvado")

mv.set_assets_dir("assets")
local level = mv.asset_read("levels/forest.json", "json")
assert(level.name == "Forest")
assert(level.start.x == 24 and level.start.y == 40)
print(("Loaded room %s at (%d, %d)"):format(level.name, level.start.x, level.start.y))
