local mv = require("malvado")

mv.start(function()
    local directory = mv.storage_dir()
    assert(directory:match("org%.lua%.explicit$"), directory)
    assert(mv.storage_write("startup.bin", "context-owned"))
    assert(mv.storage_read("startup.bin") == "context-owned")
end, { app_id = "org.lua.explicit" })
