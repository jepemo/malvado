local mv = require("malvado")

mv.start(function()
    local ok, message = pcall(mv.storage_dir)
    assert(not ok and message:find("storage is unavailable", 1, true), message)
end)
