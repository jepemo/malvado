local mv = require("malvado")
local decode, encode, array = mv.json_decode, mv.json_encode, mv.json_array
assert(type(decode) == "function" and type(encode) == "function" and type(array) == "function")
assert(json_decode == nil and json_encode == nil and json_array == nil)
assert(JSON_NULL == nil)
mv.import_globals()
assert(json_decode == decode and json_encode == encode and json_array == array)
assert(JSON_NULL == mv.JSON_NULL)
assert(mv.json.decode == decode and mv.json.encode == encode and mv.json.array == array)
assert(mv.json.NULL == mv.JSON_NULL)

local null = decode("null")
assert(type(null) == "userdata" and decode(encode(null)) == null)
local value = decode('{"nil":null,"list":[null,1],"obj":{"a\\\"b":"café"}}')
assert(type(value["nil"]) == "userdata" and type(value.list[1]) == "userdata")
assert(value.obj['a"b'] == "café")
assert(encode(value) == '{"list":[null,1],"nil":null,"obj":{"a\\\"b":"café"}}', encode(value))

local empty_array = array()
assert(encode(empty_array) == "[]")
empty_array[1] = "x"
empty_array[2] = null
assert(encode(empty_array) == '["x",null]')
empty_array[2] = nil
assert(encode(empty_array) == '["x"]')
assert(not pcall(encode, {[1] = "x", [3] = "z"}))
assert(not pcall(encode, {1, name = "mixed"}))
assert(not pcall(array, {[2] = "sparse"}))
assert(not pcall(encode, {bad = function() end}))
assert(not pcall(encode, {bad = coroutine.create(function() end)}))

assert(encode({b = 2, a = 1}) == '{"a":1,"b":2}')
assert(encode({b = 2, a = 1}, {pretty = true}) == '{\n  "a": 1,\n  "b": 2\n}')
assert(not pcall(encode, {}, {pretty = 1}))
assert(not pcall(encode, {}, {other = true}))
assert(not pcall(decode, '{"a":null,"a":1}'))
assert(not pcall(decode, '{"a\\u0062":1,"ab":2}'))
assert(not pcall(decode, "["))
assert(not pcall(decode, string.char(0xff)))
assert(not pcall(encode, string.char(0xff)))
assert(not pcall(encode, math.huge))
assert(not pcall(decode, "9223372036854775808"))
assert(not pcall(decode, "1e9999"))

local cycle = {}
cycle.self = cycle
assert(not pcall(encode, cycle))
local shared = {x = 1}
assert(encode({a = shared, b = shared}) == '{"a":{"x":1},"b":{"x":1}}')
for _ = 1, 100 do
    assert(not pcall(encode, cycle))
    assert(not pcall(decode, '{"x":}'))
    assert(encode({ok = true}) == '{"ok":true}')
end

assert(not pcall(decode, string.rep(" ", 4 * 1024 * 1024) .. "null"))
local deep = string.rep("[", 65) .. "0" .. string.rep("]", 65)
assert(not pcall(decode, deep))
local huge = string.rep("x", 4 * 1024 * 1024 + 1)
assert(not pcall(encode, huge))
local cap = 4 * 1024 * 1024
assert(#encode(string.rep("x", cap - 3)) == cap - 1)
assert(#encode(string.rep("x", cap - 2)) == cap)
assert(not pcall(encode, string.rep("x", cap - 1)))
assert(#encode(string.rep("\n", (cap - 2) / 2)) == cap)
assert(not pcall(encode, string.rep("\n", cap / 2)))

local gc_was_running = collectgarbage("isrunning")
assert(pcall(encode, {gc = "success"}))
assert(collectgarbage("isrunning") == gc_was_running)
assert(not pcall(encode, cycle))
assert(collectgarbage("isrunning") == gc_was_running)
collectgarbage("stop")
assert(pcall(encode, {gc = "stopped"}))
assert(not collectgarbage("isrunning"))
collectgarbage("restart")

local hook_called = false
local metatable_value = setmetatable({x = 1}, {__pairs = function() hook_called = true; error("hook") end})
assert(encode(metatable_value) == '{"x":1}' and not hook_called)
