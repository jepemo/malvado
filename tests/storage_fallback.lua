local mv = require("malvado")
assert(mv.storage_dir():match("storage%-fallback%-root$"))
assert(mv.storage_read("missing") == nil)
