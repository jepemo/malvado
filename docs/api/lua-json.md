# JSON in Lua

Use the shared `mv.json` API (or its flat `mv.json_*` names, or globals after
`import_globals()`) to read and write JSON. The names are `json_encode`,
`json_decode`, and `json_array`, with equivalent `mv.json.encode`,
`mv.json.decode`, and `mv.json.array` forms. `mv.json.encode(value, options?)`
returns compact JSON by default; `{pretty = true}` uses two-space indentation.
Neither mode adds a trailing newline. `pretty` is the only supported option
and must be a boolean.
`decode(text)` returns a Lua value and raises an error for invalid input.

JSON objects are string-keyed Lua tables. Dense positive integer keys encode as
arrays. An ordinary empty table is an object; use `mv.json.array {}` for an
empty array. `mv.json.array(t)` marks and returns the same dense table; it
can also convert an empty object. Decoded arrays and objects keep their kind
after mutation, including when emptied. The private tags do not change table
metatables. Copies do not inherit tags.

Use `mv.json.NULL` for JSON null. It is the same immutable value as
`mv.JSON_NULL` and the imported `JSON_NULL`. It is truthy: compare with
`value == mv.json.NULL`. Encoding a root `nil` writes `null`; assigning `nil`
to a table member removes that member.

Keys are emitted in byte-sorted order. Integers must fit Lua's signed integer
range. Other numbers must be finite binary64 values. This matches the JSON
number representation used by the asset JSON reader; do not rely on exact
integer precision outside −(2^53 − 1) to 2^53 − 1 when sharing values with
systems that use doubles.

Both encoding and decoding are limited to 4 MiB, 64 levels, and 4096 members
per container. Encoding rejects cycles, sparse or mixed keys, invalid UTF-8,
unsupported Lua values, and non-finite numbers. Shared tables without cycles
are encoded by value. Conversion does not call table metamethods. Decoding rejects duplicate
object keys and integers outside Lua's signed integer range. Errors raise Lua
errors; use `pcall` when the game can recover.

Use `mv.storage.write(path, value, "json")` and `mv.storage.read(path, "json")`
in a game with storage configured. A read returns `nil` only if the file is
absent. Invalid JSON raises an error. Leave the format out to use raw bytes.

```lua
local mv = require("malvado")
local state = {schema_version = 1, score = 1200, inventory = mv.json.array {}}
mv.storage.write("profile.json", state, "json")
local loaded = mv.storage.read("profile.json", "json")
assert(loaded.score == 1200)
```

Standalone Lua can use standard `io` with the same codec:

```lua
local json = require("malvado").json
local file = assert(io.open("scene.json", "rb"))
local text = assert(file:read(4 * 1024 * 1024 + 1))
assert(file:close())
local scene = json.decode(text)
scene.name = "Forest"
local edited = json.encode(scene, {pretty = true})
```

Standard I/O does not provide safe replacement by itself. For durable writes,
the application must own replacement: write to a temporary file in the same
directory, check write and close results, then use the platform's appropriate
replacement operation. Define cleanup and failure behavior for that platform.
