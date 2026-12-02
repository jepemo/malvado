#!/usr/bin/env python3
"""Exercise the real raylib logging callback in isolated processes."""
import os
import re
import subprocess
import sys


def run(executable, level=None, fatal=False, mode=None):
    env = os.environ.copy()
    if level is None:
        env.pop("MALVADO_LOG_LEVEL", None)
    else:
        env["MALVADO_LOG_LEVEL"] = level
    command = [executable]
    if mode:
        command.append(mode)
    elif fatal:
        command.append("fatal")
    result = subprocess.run(
        command,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=20,
    )
    return result


def check(executable, level, included, excluded):
    result = run(executable, level)
    if result.returncode not in (0, 2):
        raise AssertionError(f"backend probe failed ({level}): {result.stderr}")
    if result.stdout:
        raise AssertionError(f"backend logs reached stdout: {result.stdout!r}")
    for marker in included:
        if marker not in result.stderr:
            raise AssertionError(f"missing {marker!r} at {level}: {result.stderr!r}")
    for marker in excluded:
        if marker in result.stderr:
            raise AssertionError(f"unexpected {marker!r} at {level}: {result.stderr!r}")
    for marker in included:
        if result.stderr.count(marker) != 1:
            raise AssertionError(f"expected one {marker!r} record at {level}: {result.stderr!r}")
    severity = {"trace": "TRACE", "debug": "DEBUG", "info": "INFO",
                "warn": "WARN", "error": "ERROR"}
    for marker in included:
        name = marker.split()[0]
        record = rf"\[malvado\]\[{severity[name]}\]\[backend\](?:\[ms=\d+\])? raylib: malvado {name} probe"
        if len(re.findall(record, result.stderr)) != 1:
            raise AssertionError(f"expected one fully tagged {name} record at {level}: {result.stderr!r}")


def main():
    executable = sys.argv[1]
    names = ["trace", "debug", "info", "warn", "error"]
    check(executable, None, ["warn probe", "error probe"], ["info probe", "debug probe", "trace probe"])
    for level, visible in (("info", names[2:]), ("debug", names[1:]),
                           ("trace", names), ("warn", names[3:]), ("error", names[4:]),
                           ("off", [])):
        check(executable, level, [f"{name} probe" for name in visible],
              [f"{name} probe" for name in names if name not in visible])
    failed_setup = run(executable, "off")
    if failed_setup.returncode == 2 and "[ERROR][backend]" not in failed_setup.stderr:
        raise AssertionError(f"OFF hid the audio startup failure: {failed_setup.stderr!r}")
    escaped = run(executable, "error")
    if "[ERROR][backend]" not in escaped.stderr or "raylib: malvado error probe\\x0Asecond line" not in escaped.stderr:
        raise AssertionError(f"missing backend formatting: {escaped.stderr!r}")
    native = run(executable, "native")
    if (native.returncode not in (0, 2) or "[native-hook] malvado trace probe" not in native.stderr or
            "[native-hook] malvado warn probe" not in native.stderr or native.stdout):
        raise AssertionError(f"native raylib hook was not retained: {native.stderr!r}")
    if "[backend]" in native.stderr:
        raise AssertionError(f"native opt-out installed Malvado's hook: {native.stderr!r}")
    lua_override = run(executable, "off", mode="lua-override")
    if (lua_override.returncode not in (0, 2) or
            "raylib: malvado lua override probe" not in lua_override.stderr or
            "raylib: malvado lua reset probe" in lua_override.stderr):
        raise AssertionError(f"Lua log level override/reset failed: {lua_override.stderr!r}")
    lua_override_post = run(executable, "off", mode="lua-override-post")
    if (lua_override_post.returncode not in (0, 2) or
            "raylib: malvado lua post-override probe" not in lua_override_post.stderr or
            "raylib: malvado lua post-reset probe" in lua_override_post.stderr):
        raise AssertionError(f"post-init Lua log level override/reset failed: {lua_override_post.stderr!r}")
    if sys.platform.startswith("linux"):
        headless_env = os.environ.copy()
        headless_env.pop("DISPLAY", None)
        headless_env.pop("WAYLAND_DISPLAY", None)
        headless_env["MALVADO_LOG_LEVEL"] = "error"
        headless = subprocess.run([executable, "window-failure"], env=headless_env,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  text=True, timeout=20)
        if (headless.returncode != 2 or headless.stdout or
                headless.stderr.count("[ERROR][backend]") != 1 or
                "raylib: startup warning: GLFW:" not in headless.stderr):
            raise AssertionError(f"headless window failure record was incorrect: {headless.stderr!r}")
    fatal = run(executable, "off", fatal=True)
    exit_value = subprocess.run([executable, "exit-value"], stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, timeout=20).returncode
    if fatal.returncode != exit_value or fatal.returncode == 91:
        raise AssertionError(f"raylib fatal exit was {fatal.returncode}, expected {exit_value}")
    if "malvado fatal probe" not in fatal.stderr:
        raise AssertionError(f"fatal log was not emitted: {fatal.stderr!r}")


if __name__ == "__main__":
    main()
