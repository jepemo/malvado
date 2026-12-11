#!/usr/bin/env python3
# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0
import os
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    runner = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="malvado lua assets ") as temporary:
        root = Path(temporary)
        game, cwd, configured = (root / "game", root / "caller", root / "configured assets")
        game.mkdir()
        cwd.mkdir()
        configured.mkdir()
        (game / "binary.bin").write_bytes(b"first\0middle\xffend")
        (game / "empty.bin").write_bytes(b"")
        (game / "valid.json").write_text(
            '{"name":"café","items":[1,{"zero":0,"off":false}],"nothing":null,"array":[],"object":{}}',
            encoding="utf-8")
        (game / "root-null.json").write_text("null", encoding="utf-8")
        (game / "array-null.json").write_text("[1,null]", encoding="utf-8")
        (game / "bad.json").write_text('{"x": }', encoding="utf-8")
        with (game / "large.json").open("wb") as file:
            file.truncate(4 * 1024 * 1024 + 1)
        with (game / "oversized.bin").open("wb") as file:
            file.truncate(64 * 1024 * 1024 + 1)
        (game / "space name-ø.bin").write_bytes("héllo".encode())
        (cwd / "cwd-only.bin").write_bytes(b"not an asset")
        (configured / "value.bin").write_bytes(b"configured")
        (game / "check.lua").write_text(r'''local mv = require("malvado")
local default_assets = mv.get_assets_dir()
assert(mv.asset_read("binary.bin") == "first\0middle\255end")
assert(mv.asset_read("binary.bin", nil) == mv.asset_read("binary.bin"))
assert(mv.asset_read("valid.json"):sub(1, 1) == "{")
assert(mv.asset_read("empty.bin") == "")
assert(mv.asset_read("space name-ø.bin") == "héllo")
assert(mv.asset_read("valid.json", "json").name == "café")
local value = mv.asset_read("valid.json", "json")
assert(value.items[1] == 1 and value.items[2].zero == 0 and value.items[2].off == false)
assert(value.nothing == nil and next(value.array) == nil and next(value.object) == nil)
assert(getmetatable(value.array) == nil and getmetatable(value.object) == nil)
assert(select("#", mv.asset_read("root-null.json", "json")) == 1)
assert(mv.asset_read("root-null.json", "json") == nil)
local ok, err = pcall(mv.asset_read, "array-null.json", "json")
assert(not ok and err:find("null array", 1, true) and err:find("array-null.json", 1, true))
ok, err = pcall(mv.asset_read, "bad.json", "json")
assert(not ok and err:find("bad.json", 1, true) and err:find("byte", 1, true), tostring(err))
ok, err = pcall(mv.asset_read, "large.json", "json")
assert(not ok and err:find("4 MiB", 1, true))
ok, err = pcall(mv.asset_read, "oversized.bin")
assert(not ok and err:find("64 MiB limit", 1, true))
ok, err = pcall(mv.asset_read, "oversized.bin", "json")
assert(not ok and err:find("JSON input exceeds 4 MiB", 1, true))
ok, err = pcall(mv.asset_read, "missing.bin")
assert(not ok and err:find("missing.bin", 1, true) and err:find("not found", 1, true))
ok = pcall(mv.asset_read, "binary.bin", "JSON")
assert(not ok, "format must be the exact string 'json'")
ok = pcall(mv.asset_read, "binary.bin", "bytes")
assert(not ok, "unknown format must be rejected")
ok = pcall(mv.asset_read, "binary.bin\0suffix")
assert(not ok, "embedded NUL path must be rejected")
ok = pcall(mv.asset_read, "binary.bin", "json\0suffix")
assert(not ok, "embedded NUL format must be rejected")
ok = pcall(mv.asset_read, "binary.bin", true)
assert(not ok, "format must be an actual string")
ok = pcall(mv.asset_read, "binary.bin", "json", "extra")
assert(not ok, "extra arguments must be rejected")
ok = pcall(mv.asset_read, "cwd-only.bin")
assert(not ok, "asset_read must not fall back to caller CWD")
ok = pcall(mv.asset_read, "value.bin")
assert(not ok, "unconfigured asset directory must not be used")
mv.set_assets_dir(assert(os.getenv("MV_CONFIGURED_ASSETS")))
assert(mv.asset_read("value.bin") == "configured")
mv.set_assets_dir(default_assets)
local numbers = mv.asset_read("numbers.json", "json")
assert(numbers.min == math.mininteger and numbers.max == math.maxinteger,
       tostring(numbers.min) .. "," .. tostring(numbers.max))
assert(numbers.decimal == 0.1 and numbers.exponent == 125,
       tostring(numbers.decimal) .. "," .. tostring(numbers.exponent))
assert(numbers.underflow == 0, tostring(numbers.underflow))
ok = pcall(mv.asset_read, "integer-overflow.json", "json")
assert(not ok, "integers outside the Lua signed range must be rejected")
ok, err = pcall(mv.asset_read, "real-overflow.json", "json")
assert(not ok and err:find("real-overflow.json", 1, true), "non-finite binary64 values must be rejected")
ok = pcall(mv.asset_read, "too-deep.json", "json")
assert(not ok)
assert(type(mv.asset_read("depth-limit.json", "json")) == "table")
mv.import_globals()
assert(asset_read == mv.asset_read)
assert(json_decode == nil and json_encode == nil and json_load == nil and json_null == nil)
assert(mv.json == nil)
''', encoding="utf-8")
        (game / "numbers.json").write_text(
            '{"min":-9223372036854775808,"max":9223372036854775807,'
            '"decimal":0.1,"exponent":1.25e2,"underflow":1e-999}', encoding="ascii")
        (game / "integer-overflow.json").write_text("9223372036854775808", encoding="ascii")
        (game / "real-overflow.json").write_text("1e9999", encoding="ascii")
        (game / "too-deep.json").write_text("[" * 65 + "0" + "]" * 65, encoding="ascii")
        (game / "depth-limit.json").write_text("[" * 64 + "0" + "]" * 64, encoding="ascii")
        env = os.environ.copy()
        env["MV_CONFIGURED_ASSETS"] = str(configured)
        result = subprocess.run([str(runner), "--headless", str(game / "check.lua")],
                                cwd=cwd, env=env, text=True, capture_output=True, timeout=30)
        if result.returncode:
            raise RuntimeError(f"Lua asset_read integration failed:\n{result.stdout}\n{result.stderr}")
        print("PASS: Lua asset_read bytes/JSON, path handling, limits, and numeric rules")


if __name__ == "__main__":
    main()
