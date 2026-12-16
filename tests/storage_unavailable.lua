local mv = require("malvado")
local ok, message = pcall(mv.storage_read, "save.dat")
assert(not ok and message:find("storage is unavailable", 1, true), message)
