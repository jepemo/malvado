#!/usr/bin/env python3
"""Check real raylib window startup logs at default and verbose levels."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(command, level=None, cwd=None):
    env = os.environ.copy()
    if level is None:
        env.pop("MALVADO_LOG_LEVEL", None)
    else:
        env["MALVADO_LOG_LEVEL"] = level
    result = subprocess.run(command, env=env, cwd=cwd,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             text=True, timeout=15)
    if result.returncode:
        raise AssertionError(f"{command} failed ({result.returncode}): {result.stdout} {result.stderr}")
    return result.stdout, result.stderr


def main():
    command = [sys.argv[1], "window-cycle"]
    stdout, default = run(command)
    assert not stdout, stdout
    if any(f"[{level}][backend]" in default for level in ("TRACE", "DEBUG", "INFO")):
        raise AssertionError(f"default threshold exposed routine backend noise: {default!r}")
    stdout, verbose = run(command, "debug")
    assert not stdout, stdout
    for text in ("raylib: Initializing raylib", "raylib: malvado window cycle 1",
                 "raylib: malvado window cycle 2", "raylib: Window closed successfully"):
        if text not in verbose:
            raise AssertionError(f"DEBUG window cycle missed {text!r}: {verbose!r}")
    if verbose.count("raylib: Window closed successfully") != 2:
        raise AssertionError(f"window close logs did not survive both closes: {verbose!r}")
    if len(sys.argv) > 2:
        check_lua_players(Path(sys.argv[2]).resolve(), "--export" in sys.argv[3:])


def check_lua_players(cli, test_export):
    with tempfile.TemporaryDirectory(prefix="malvado-backend-log-") as temporary:
        project = Path(temporary)
        (project / "main.lua").write_text('''
local mv = require("malvado")
assert(mv.log_level() == "info")
mv.start(function()
    mv.log("info", "game info probe")
    mv.set_log_level("off")
    print("game stdout probe")
end, {width = 64, height = 64})
''', encoding="utf-8")
        commands = [[cli, "run"]]
        if test_export:
            export = project / "dist" / "exported"
            export.parent.mkdir()
            run([cli, "export", export], cwd=project)
            commands.append([export / ("game.exe" if sys.platform == "win32" else "game")])
        for command in commands:
            for level in (None, "DEBUG"):
                stdout, stderr = run(command, level, cwd=project)
                assert stdout == "game stdout probe\n", stdout
                assert "[INFO][game.lua]" in stderr and "game info probe" in stderr, stderr
                assert stderr.count("raylib: Initializing raylib") == (1 if level else 0), stderr
                assert "Window closed successfully" not in stderr, stderr


if __name__ == "__main__":
    main()
