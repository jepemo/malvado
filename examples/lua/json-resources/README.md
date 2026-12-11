# Read a custom room from JSON

This Lua example reads a custom room definition from JSON. It does not create
processes, define a scene format, or write files.

Requirements: a Malvado build with the Lua runtime. From any working directory,
run `"$MALVADO_ROOT/build-lua-headless/malvado" run
"$MALVADO_ROOT/examples/lua/json-resources/main.lua"`, where `MALVADO_ROOT` is
the absolute repository path. The script selects the example's `assets/`
directory, reads `levels/forest.json`, and prints its name and start position.
Expected output includes `Loaded room Forest at (24, 40)`.
