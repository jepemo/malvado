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
assert(encode(nil) == "null")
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
local independent = array()
assert(not rawequal(independent, empty_array) and encode(independent) == "[]")
local marked = {1}
assert(rawequal(array(marked), marked) and rawequal(array(marked), marked))
table.remove(marked)
assert(encode(marked) == "[]")
local decoded_array, decoded_object = decode('[1]'), decode('{"x":1}')
table.remove(decoded_array)
decoded_object.x = nil
assert(encode(decode(encode(decoded_array))) == "[]")
assert(encode(decode(encode(decoded_object))) == "{}")
decoded_array.x = 1
decoded_object[1] = 1
assert(not pcall(encode, decoded_array) and not pcall(encode, decoded_object))
decoded_object[1] = nil
assert(rawequal(array(decoded_object), decoded_object) and encode(decoded_object) == "[]")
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
local invalid_byte = string.char(0xff)
assert(not pcall(decode, '"' .. invalid_byte .. '"'))
assert(not pcall(decode, '{"' .. invalid_byte .. '":0}'))
assert(not pcall(encode, {[invalid_byte] = 0}))
local nul = "x\0y"
local nul_text = '{"x\\u0000y":"x\\u0000y"}'
assert(encode({[nul] = nul}) == nul_text and decode(nul_text)[nul] == nul)
for _, integer in ipairs({math.mininteger, math.maxinteger}) do
    local round_trip = decode(encode(integer))
    assert(math.type(round_trip) == "integer" and round_trip == integer)
end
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
local nested = 0
for _ = 1, 64 do nested = {nested} end
local deep = string.rep("[", 64) .. "0" .. string.rep("]", 64)
assert(encode(nested) == deep and encode(decode(deep)) == deep)
assert(not pcall(encode, {nested}) and not pcall(decode, "[" .. deep .. "]"))
local full_array, full_object = {}, {}
for i = 1, 4096 do
    full_array[i] = i
    full_object["key" .. i] = i
end
local array_text, object_text = encode(full_array), encode(full_object)
assert(#decode(array_text) == 4096 and decode(array_text)[4096] == 4096)
assert(encode(decode(object_text)) == object_text)
full_array[4097], full_object.extra = 0, 0
assert(not pcall(encode, full_array) and not pcall(encode, full_object))
assert(not pcall(decode, array_text:sub(1, -2) .. ",0]"))
assert(not pcall(decode, object_text:sub(1, -2) .. ',"extra":0}'))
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
