local mv = require("malvado")

mv.start(function()
    assert(mv.storage_dir() == os.getenv("MALVADO_TEST_STORAGE_ROOT"))
end, { app_id = "org.lua.explicit" })
