# Persistent High Scores

This example stores one sample high score as plain text. All three versions write `Ada 1200` and check for that record on the next launch. If the file contains different text, the example reports it and leaves it unchanged. No assets, controls, or window are needed.

For Lua, run `malvado run --headless examples/persistent-high-scores/main.lua`. The game table sets `app_id`. To test with a separate root, use `malvado-run --headless --storage-dir=/absolute/test/root examples/persistent-high-scores/main.lua` with the direct runner instead.

For C, compile `c/main.c` against the installed `Malvado::core` SDK. For Rust, set `MALVADO_SDK_PREFIX` to the installed SDK and run `cargo run --manifest-path examples/persistent-high-scores/rust/Cargo.toml`. The C and Rust examples accept `MALVADO_STORAGE_DIR` as an example-specific override. Use a fresh absolute root to see the missing-file message, then launch again with the same root to read the score.

Inside `init`, try creating and removing an empty slot:

```lua
local files = require("malvado").storage
files.mkdir("profile/slots")
files.write("profile/slots/0.txt", "")
assert(files.read("profile/slots/0.txt") == "")
for _, entry in ipairs(files.list("profile/slots")) do
    print(entry.name, entry.kind)
end
assert(files.delete("profile/slots/0.txt"))
assert(files.read("profile/slots/0.txt") == nil)
```

See the [storage guide](../../docs/api/storage.md) for path rules and what a successful write guarantees.
