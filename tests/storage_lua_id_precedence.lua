local mv = require("malvado")

mv.start(function()
    local directory = mv.storage_dir()
    assert(directory:match("org%.lua%.explicit$"), directory)
end, { app_id = "org.lua.explicit" })
