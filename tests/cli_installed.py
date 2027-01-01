# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

import argparse
import errno
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import rust_cli


def write(path, source):
    path.write_text(source, encoding="utf-8")


def run(executable, *args, cwd, env, code=0, timeout=20):
    result = subprocess.run(
        [executable, *args], cwd=cwd, env=env, capture_output=True, timeout=timeout,
        text=True, errors="replace",
    )
    if result.returncode != code:
        raise RuntimeError(
            f"{args} returned {result.returncode}, expected {code}\n"
            f"{result.stdout}{result.stderr}"
        )
    return result


def check_interruption(cli, project, env):
    write(project / "wait.lua", """
local ready = assert(io.open("ready", "w"))
ready:close()
while true do end
""")
    with subprocess.Popen(
        [cli, "run", "--headless", "wait.lua"], cwd=project, env=env,
    ) as child:
        try:
            wait_for_runner(child, project / "ready")
            child.send_signal(signal.SIGINT)
            if child.wait(timeout=10) != -signal.SIGINT:
                raise RuntimeError("Interruption did not reach the Lua runner")
        finally:
            if child.poll() is None:
                child.kill()


def wait_for_runner(child, marker):
    deadline = time.monotonic() + 10
    while not marker.exists():
        if child.poll() is not None or time.monotonic() >= deadline:
            raise RuntimeError("Lua runner did not reach the wait loop")
        time.sleep(0.02)


def check_windows_interruption(cli, project, env):
    import ctypes

    # Only the new CLI process group receives CTRL_BREAK_EVENT. Both
    # the caller and the test processes must share a Windows console.
    kernel = ctypes.windll.kernel32
    own_console = kernel.GetConsoleCP() == 0
    if own_console and not kernel.AllocConsole():
        raise ctypes.WinError()
    marker = project / "heartbeat"
    write(project / "wait.lua", """
local start = os.clock()
local count = 0
while os.clock() - start < 12 do
    local heartbeat = assert(io.open("heartbeat", "w"))
    heartbeat:write(tostring(count))
    heartbeat:close()
    count = count + 1
end
""")
    try:
        with subprocess.Popen(
            [cli, "run", "--headless", "wait.lua"], cwd=project, env=env,
            creationflags=subprocess.CREATE_NEW_PROCESS_GROUP,
        ) as child:
            try:
                wait_for_runner(child, marker)
                child.send_signal(signal.CTRL_BREAK_EVENT)
                if child.wait(timeout=10) & 0xFFFFFFFF != 0xC000013A:
                    raise RuntimeError("The CLI did not exit on the console break event")
                time.sleep(0.2)
                previous = marker.read_bytes()
                time.sleep(0.2)
                if marker.read_bytes() != previous:
                    raise RuntimeError("The Lua runner survived the console break event")
            finally:
                if child.poll() is None:
                    child.kill()
    finally:
        if own_console:
            kernel.FreeConsole()


def check_watch(cli, work, env):
    project = work / "watch project"
    outside = work / "watch markers"
    project.mkdir()
    outside.mkdir()
    (project / "nested").mkdir()
    (project / "assets").mkdir()
    write(project / "assets" / "value.txt", "asset")
    (project / "art").mkdir()
    fpg = project / "art" / "sprites.FPG"
    fpg_fixture = Path(__file__).parent / "fixtures" / "fpg" / "bennugd-8.fpg"
    shutil.copyfile(fpg_fixture, fpg)
    marker = outside / "events.log"
    heartbeat = outside / "heartbeat"
    output = outside / "watch.log"
    source = project / "main.lua"
    imported = project / "nested" / "module.lua"

    def entry(text):
        write(source, text)

    def wait_event(process, event, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if marker.exists() and event in marker.read_text(encoding="utf-8"):
                return
            if process.poll() is not None:
                raise RuntimeError(f"Watch exited before {event}: {process.returncode}; {read_output()}")
            time.sleep(0.03)
        raise RuntimeError(f"Timed out waiting for watch event: {event}; {read_output()}")

    def read_output():
        with output.open(encoding="utf-8", errors="replace") as stream:
            return stream.read()

    def wait_fresh_output(text, offset, process, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            contents = read_output()
            if text in contents[offset:]:
                return contents
            if process.poll() is not None:
                raise RuntimeError(f"Watch exited before fresh output {text!r}: {contents}")
            time.sleep(0.03)
        raise RuntimeError(f"Timed out waiting for fresh output {text!r}: {read_output()}")

    def log_offset():
        return len(read_output())

    def wait_marker_count(process, event, count, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if marker.exists() and marker.read_text(encoding="utf-8").count(event) > count:
                return
            if process.poll() is not None:
                raise RuntimeError(f"Watch exited before marker {event!r}: {read_output()}")
            time.sleep(0.03)
        raise RuntimeError(f"Timed out waiting for marker {event!r}: {read_output()}")

    def game_source(label, module=True):
        dependency = 'assert(require("nested.module") == "module")' if module else ""
        return f'''\
local args = require("malvado").game_args()
assert(args[1] == "--watch-startup-gate" and args[2] == "--help")
assert(args[3] == "" and args[4] == "two words" and args[5] == "--" and args[6] == nil)
args[1] = "changed"
assert(require("malvado").game_args()[1] == "--watch-startup-gate")
local file = assert(io.open(os.getenv("WATCH_MARKER"), "a"))
{dependency}
local asset = assert(io.open("assets/value.txt"))
local value = asset:read("a")
asset:close()
for _, path in ipairs({{"game.log", "game.sav", "logs/runtime.log", "screenshots/frame.png"}}) do
    local generated = assert(io.open(path, "a"))
    generated:write("generated at startup\\n")
    generated:close()
end
file:write("{label}:" .. value .. "\\n")
file:close()
local last = -1
while true do
    local now = os.clock()
    if now - last >= 0.03 then
        local beat = assert(io.open(os.getenv("WATCH_HEARTBEAT"), "a"))
        beat:write("{label}\\n")
        beat:close()
        last = now
    end
end
'''

    write(imported, 'return "module"')
    entry("function invalid(")
    watch_env = dict(env, WATCH_MARKER=str(marker))
    watch_env["WATCH_HEARTBEAT"] = str(heartbeat)
    manifest = project / "malvado.toml"
    write(manifest, 'schema_version = 1\n[project]\nlanguage = "c"\n')
    write(project / "main.c", "int main(void) { return 0; }\n")
    write(project / "CMakeLists.txt", "project(native C)\n")
    native = run(cli, "run", "--watch", "--headless", project, cwd=outside,
                 env=watch_env, code=2)
    if "--watch supports Lua only" not in native.stderr:
        raise RuntimeError(f"Watch accepted a native project: {native.stderr}")
    manifest.unlink()
    (project / "main.c").unlink()
    (project / "CMakeLists.txt").unlink()
    for directory in ("logs", "screenshots"):
        (project / directory).mkdir()

    own_console = False
    kernel = None
    if os.name == "nt":
        import ctypes

        kernel = ctypes.windll.kernel32
        own_console = kernel.GetConsoleCP() == 0
        if own_console and not kernel.AllocConsole():
            raise ctypes.WinError()
    with output.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [cli, "run", "--watch", "--headless", str(project), "--",
             "--watch-startup-gate", "--help", "", "two words", "--"], cwd=outside,
            env=watch_env, stdout=log, stderr=subprocess.STDOUT,
            **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
        )
    try:
        wait_fresh_output("Lua syntax check failed", 0, process)
        entry(game_source("initial-recovered"))
        wait_event(process, "initial-recovered:asset")
        # A syntax error must not stop the running generation. Repairing the
        # imported module and editing the entry both start new generations.
        wait_for_runner(process, heartbeat)
        # Generated runtime output must not trigger restarts.
        before = marker.read_bytes()
        time.sleep(0.7)
        if marker.read_bytes() != before:
            raise RuntimeError("Generated log, save, or screenshot output restarted the game")
        diagnostic_offset = log_offset()
        write(imported, "function invalid(")
        wait_fresh_output(f"Changed: {Path('nested/module.lua')}", diagnostic_offset, process)
        wait_fresh_output("module.lua:1:", diagnostic_offset, process)
        wait_fresh_output("Lua syntax check failed", diagnostic_offset, process)
        previous_heartbeat = heartbeat.stat().st_size
        if marker.read_text(encoding="utf-8").count("initial-recovered:asset\n") != 1:
            raise RuntimeError("A syntax error restarted or stopped the current game")
        heartbeat_deadline = time.monotonic() + 3
        while heartbeat.stat().st_size <= previous_heartbeat and time.monotonic() < heartbeat_deadline:
            time.sleep(0.03)
        if heartbeat.stat().st_size <= previous_heartbeat:
            raise RuntimeError(f"The running game did not survive an imported Lua syntax error: {read_output()}")
        previous_count = marker.read_text(encoding="utf-8").count("initial-recovered:asset\n")
        write(imported, 'return "module"')
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            if marker.read_text(encoding="utf-8").count("initial-recovered:asset\n") > previous_count:
                break
            if process.poll() is not None:
                raise RuntimeError(f"Watch exited after module repair: {read_output()}")
            time.sleep(0.03)
        else:
            raise RuntimeError(f"Module-only repair did not restart game: {read_output()}")
        time.sleep(0.7)  # Observe at least one debounce interval for an unexpected restart.
        if marker.read_text(encoding="utf-8").count("initial-recovered:asset\n") != previous_count + 1:
            raise RuntimeError(f"Module repair did not start exactly one game: {read_output()}")
        if os.name == "posix":
            # A FIFO lets the real syntax checker block without changing the SDK.
            # Its writer can only open once the checker has begun to read.
            diagnostic_offset = log_offset()
            source.unlink()
            os.mkfifo(source)
            deadline = time.monotonic() + 4
            while True:
                try:
                    writer = os.open(source, os.O_WRONLY | os.O_NONBLOCK)
                    break
                except OSError as error:
                    if error.errno != errno.ENXIO or time.monotonic() >= deadline:
                        raise
                    time.sleep(0.03)
            try:
                # Save a fresh entry while the old checker still holds the FIFO.
                replacement = project / "main.lua.tmp"
                write(replacement, game_source("saved-during-check"))
                os.replace(replacement, source)
                wait_fresh_output("Lua syntax checker timed out", diagnostic_offset, process)
                try:
                    os.write(writer, b"return {}\n")
                except BrokenPipeError:
                    pass
                else:
                    raise RuntimeError("The timed-out checker still holds the FIFO")
                wait_event(process, "saved-during-check:asset")
            finally:
                os.close(writer)
        entry(game_source("entry-edit"))
        wait_event(process, "entry-edit:asset")
        # Replacing a complete file models an editor's atomic-save behavior.
        temporary = project / "main.lua.tmp"
        write(temporary, game_source("atomic-save"))
        os.replace(temporary, source)
        wait_event(process, "atomic-save:asset")
        # An asset-only edit starts a new generation without changing Lua.
        write(project / "assets" / "value.txt", "changed")
        wait_event(process, "atomic-save:changed")
        # An FPG replacement outside a configured asset directory also restarts.
        count = marker.read_text(encoding="utf-8").count("atomic-save:changed\n")
        replacement = fpg.with_suffix(".tmp")
        shutil.copyfile(fpg_fixture, replacement)
        os.replace(replacement, fpg)
        wait_marker_count(process, "atomic-save:changed\n", count)
        # Editor scratch files are excluded from the watched set.
        before = marker.read_bytes()
        write(project / "nested" / "draft.lua.tmp", "invalid")
        time.sleep(0.7)
        if marker.read_bytes() != before:
            raise RuntimeError("An editor temporary file restarted the game")
        diagnostic_offset = log_offset()
        entry("function invalid(")
        wait_fresh_output("main.lua:1:", diagnostic_offset, process)
        wait_fresh_output("Lua syntax check failed", diagnostic_offset, process)
        entry(game_source("syntax-recovered"))
        wait_event(process, "syntax-recovered:changed")
        # A runtime error ends only that game. The watcher remains available.
        diagnostic_offset = log_offset()
        entry('error("watch runtime failure")')
        wait_fresh_output("watch runtime failure", diagnostic_offset, process)
        wait_fresh_output("exited with an error", diagnostic_offset, process)
        entry(game_source("runtime-recovered"))
        wait_event(process, "runtime-recovered:changed")
        # A valid added/renamed/removed Lua source changes the watched set.
        extra = project / "nested" / "extra.lua"
        previous_count = marker.read_text(encoding="utf-8").count("runtime-recovered:changed\n")
        write(extra, 'return "extra"')
        wait_marker_count(process, "runtime-recovered:changed\n", previous_count)
        renamed = project / "nested" / "renamed.lua"
        previous_count = marker.read_text(encoding="utf-8").count("runtime-recovered:changed\n")
        extra.rename(renamed)
        wait_marker_count(process, "runtime-recovered:changed\n", previous_count)
        renamed.unlink()
        previous_count = marker.read_text(encoding="utf-8").count("runtime-recovered:changed\n")
        wait_marker_count(process, "runtime-recovered:changed\n", previous_count)
        # Multiple quick writes should settle on the final generation.
        entry(game_source("coalesce-old"))
        time.sleep(0.03)
        entry(game_source("coalesce-final"))
        wait_event(process, "coalesce-final:changed")
        if "coalesce-old:changed\n" in marker.read_text(encoding="utf-8"):
            raise RuntimeError("Rapid writes launched an intermediate generation")
        entry('''local file = assert(io.open(os.getenv("WATCH_MARKER"), "a"))
file:write("natural-exit\\n")
file:close()
return {}''')
        wait_event(process, "natural-exit")
        time.sleep(0.7)
        if marker.read_text(encoding="utf-8").count("natural-exit\n") != 1:
            raise RuntimeError("A naturally exited game restarted without a source change")
        entry(game_source("interrupt-active"))
        wait_event(process, "interrupt-active:changed")
        if os.name == "nt":
            process.send_signal(signal.CTRL_BREAK_EVENT)
        else:
            process.send_signal(signal.SIGINT)
        if process.wait(timeout=12) != 0:
            raise RuntimeError("The watch runner did not exit cleanly on interruption")
        before = heartbeat.read_bytes()
        time.sleep(0.4)
        if heartbeat.read_bytes() != before:
            raise RuntimeError("The watched game survived runner interruption")
    finally:
        if process.poll() is None:
            if os.name == "nt":
                process.send_signal(signal.CTRL_BREAK_EVENT)
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
            else:
                process.send_signal(signal.SIGINT)
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
            process.wait(timeout=5)
        if os.name == "nt" and own_console:
            kernel.FreeConsole()


def check_watch_settings(cli, work, env):
    project = work / "watch settings"
    entry_dir = project / "nested" / "game"
    asset_dir = project / "content" / "assets"
    entry_dir.mkdir(parents=True)
    asset_dir.mkdir(parents=True)
    entry = entry_dir / "start.lua"
    manifest = project / "malvado.toml"
    events = work / "watch settings events.log"
    heartbeat = work / "watch settings heartbeat"
    settings_env = dict(env, SETTINGS_EVENTS=str(events), SETTINGS_HEARTBEAT=str(heartbeat))

    def script(generation, expected_level, expected_layers):
        layer_checks = "\n".join(
            f'    assert(config.{layer} == {str(layer in expected_layers).lower()})'
            for layer in ("fps", "stats", "colliders", "world", "bounds", "pivots", "process_ids")
        )
        return f'''\
local mv = require("malvado")
return {{init = function()
    local config = mv.debug.config()
{layer_checks}
    assert(mv.log_level() == "{expected_level}")
    local asset = assert(io.open(mv.get_assets_dir() .. "/marker.txt"))
    assert(asset:read("a") == "configured asset")
    asset:close()
    mv.log("debug", "settings-debug-{generation}")
    mv.log("warn", "settings-warn-{generation}")
    local output = assert(io.open(os.getenv("SETTINGS_EVENTS"), "a"))
    output:write("generation:{generation}\\n")
    output:close()
    local worker = mv.process(function()
        local counter = 0
        while true do
            counter = counter + 1
            if counter % 6 == 1 then
                local beat = assert(io.open(os.getenv("SETTINGS_HEARTBEAT"), "a"))
                beat:write("{generation}:" .. counter .. "\\n")
                beat:close()
            end
            mv.frame()
        end
    end)
    worker()
end}}
'''

    write(asset_dir / "marker.txt", "configured asset")
    write(manifest, '''\
schema_version = 1
[project]
language = "lua"
entry = "nested/game/start.lua"
[assets]
directory = "content/assets"
[debug]
fps = true
[logging]
level = "debug"
''')
    write(entry, script("manifest-default", "debug", {"fps"}))
    output = work / "watch settings output.log"

    def wait_text(path, text, process, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists() and text in path.read_text(encoding="utf-8", errors="replace"):
                return
            if process.poll() is not None:
                raise RuntimeError(f"Watch settings exited before {text!r}: {read_log()}")
            time.sleep(0.03)
        raise RuntimeError(f"Timed out waiting for {text!r}: {read_log()}")

    def read_log():
        return output.read_text(encoding="utf-8", errors="replace") if output.exists() else ""

    def run_watch(flags=()):
        with output.open("w", encoding="utf-8") as log:
            return subprocess.Popen(
                [cli, "run", "--watch", "--headless", *flags, str(project)],
                cwd=work, env=settings_env, stdout=log, stderr=subprocess.STDOUT,
                **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
            )

    def stop(process):
        if os.name == "nt":
            process.send_signal(signal.CTRL_BREAK_EVENT)
        else:
            process.send_signal(signal.SIGINT)
        if process.wait(timeout=12) != 0:
            raise RuntimeError("Watch settings runner did not stop cleanly")

    def assert_log(text, present):
        found = text in read_log()
        if found != present:
            raise RuntimeError(f"Unexpected watched diagnostic {text!r}: {read_log()}")

    own_console = False
    kernel = None
    if os.name == "nt":
        import ctypes

        kernel = ctypes.windll.kernel32
        own_console = kernel.GetConsoleCP() == 0
        if own_console and not kernel.AllocConsole():
            raise ctypes.WinError()
    process = run_watch()
    try:
        wait_text(events, "generation:manifest-default", process)
        wait_text(heartbeat, "manifest-default:", process)
        assert_log("settings-debug-manifest-default", True)
        assert_log("settings-warn-manifest-default", True)

        # A bad manifest must retain the current process. Restoring it starts
        # the edited generation with its new defaults.
        write(manifest, "schema_version = [")
        wait_text(output, "Project validation failed", process)
        previous = heartbeat.stat().st_size
        heartbeat_deadline = time.monotonic() + 3
        while heartbeat.stat().st_size <= previous and time.monotonic() < heartbeat_deadline:
            time.sleep(0.03)
        if heartbeat.stat().st_size <= previous or events.read_text().splitlines() != [
            "generation:manifest-default"
        ]:
            raise RuntimeError(f"Invalid manifest did not preserve the game: {read_log()}")
        write(manifest, '''\
schema_version = 1
[project]
language = "lua"
entry = "nested/game/start.lua"
[assets]
directory = "content/assets"
[debug]
fps = false
[logging]
level = "warn"
''')
        write(entry, script("manifest-edited", "warn", set()))
        wait_text(events, "generation:manifest-edited", process)
        assert_log("settings-debug-manifest-edited", False)
        assert_log("settings-warn-manifest-edited", True)
    finally:
        if process.poll() is None:
            stop(process)

    # CLI options override the manifest and apply again after each restart.
    for flags, generation, level, fps, show_debug in (
        (("--debug",), "cli-debug", "warn", {"fps", "stats", "colliders", "world"}, False),
        (("--debug=fps",), "cli-debug-layer", "warn", {"fps"}, False),
        (("--no-debug",), "cli-no-debug", "warn", set(), False),
        (("--log-level=debug",), "cli-log", "debug", set(), True),
    ):
        write(entry, script(generation, level, fps))
        process = run_watch(flags)
        try:
            wait_text(events, f"generation:{generation}", process)
            assert_log(f"settings-debug-{generation}", show_debug)
            assert_log(f"settings-warn-{generation}", True)
            write(entry, script(generation + "-restart", level, fps))
            wait_text(events, f"generation:{generation}-restart", process)
            assert_log(f"settings-debug-{generation}-restart", show_debug)
        finally:
            if process.poll() is None:
                stop(process)

    try:
        # Use a loose script in a directory with spaces and Unicode. Lua must
        # still open relative files from the caller's working directory.
        standalone = work / "My game café"
        sibling = work / "caller"
        (standalone / "nested").mkdir(parents=True)
        sibling.mkdir()
        source = standalone / "main.lua"
        write(standalone / "nested" / "value.lua", 'return "nested"')
        marker = work / "standalone events.log"
        standalone_env = dict(env, STANDALONE_MARKER=str(marker),
                              STANDALONE_MODULES=standalone.as_posix())
        for cwd in (standalone, work, sibling):
            write(cwd / "caller-cwd", ("inside" if cwd == standalone else cwd.name) + "\n")

        def standalone_script(label, cwd):
            expected = "inside" if cwd == standalone else cwd.name
            return f'''\
local cwd = assert(io.open("caller-cwd"))
assert(cwd:read("a") == "{expected}\\n")
cwd:close()
package.path = os.getenv("STANDALONE_MODULES") .. "/?.lua;" .. package.path
assert(require("nested.value") == "nested")
local file = assert(io.open(os.getenv("STANDALONE_MARKER"), "a"))
file:write("{label}\\n")
file:close()
'''

        for index, (cwd, argument) in enumerate((
            (standalone, "main.lua"),
            (standalone, "./main.lua"),
            (work, f"{standalone.name}/main.lua"),
            (sibling, f"../{standalone.name}/main.lua"),
            (work, str(source)),
        )):
            write(source, standalone_script(f"start-{index}", cwd))
            with output.open("w", encoding="utf-8") as log:
                process = subprocess.Popen(
                    [cli, "run", "--watch", "--headless", argument], cwd=cwd,
                    env=standalone_env, stdout=log, stderr=subprocess.STDOUT,
                    **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
                )
            try:
                wait_text(marker, f"start-{index}\n", process)
                if index == 2:
                    source.unlink()
                    wait_text(output, "Cannot access Lua source", process)
                replacement = source.with_suffix(".tmp")
                write(replacement, standalone_script(f"restart-{index}", cwd))
                os.replace(replacement, source)
                wait_text(marker, f"restart-{index}\n", process)
                wait_text(output, "[watch] Changed: main.lua", process)
            finally:
                if process.poll() is None:
                    stop(process)
    finally:
        if os.name == "nt" and own_console:
            kernel.FreeConsole()


def check_watch_game_info(cli, work, env):
    project = work / "watch game info"
    project.mkdir()
    manifest = project / "malvado.toml"
    events = work / "watch game info events.log"
    output = work / "watch game info output.log"
    write(manifest, '''schema_version = 1
[project]
name = "First café"
version = "1"
id = "org.example.first"
''')

    def source(generation, name, version, game_id):
        return f'''local mv = require("malvado")
local Probe = mv.process(function()
    local info = mv.game_info()
    assert(info.name == "{name}" and info.version == "{version}" and info.id == "{game_id}")
    local file = assert(io.open(os.getenv("GAME_INFO_EVENTS"), "a"))
    file:write("{generation}\\n")
    file:close()
    while true do mv.frame() end
end)
mv.start(function() Probe() end)
'''

    write(project / "main.lua", source("first", "First café", "1", "org.example.first"))
    settings = dict(env, GAME_INFO_EVENTS=str(events))
    with output.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [cli, "run", "--watch", "--headless", str(project)], cwd=work,
            env=settings, stdout=log, stderr=subprocess.STDOUT,
            **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
        )

    def wait_text(path, text, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists() and text in path.read_text(encoding="utf-8", errors="replace"):
                return
            if process.poll() is not None:
                raise RuntimeError(f"Watch exited before {text!r}: {output.read_text(errors='replace')}")
            time.sleep(0.03)
        raise RuntimeError(f"Timed out waiting for {text!r}: {output.read_text(errors='replace')}")

    try:
        wait_text(events, "first\n")
        write(manifest, "schema_version = [")
        wait_text(output, "Project validation failed")
        before = events.read_text(encoding="utf-8")
        time.sleep(0.4)
        if events.read_text(encoding="utf-8") != before:
            raise RuntimeError("An invalid metadata manifest restarted the running game")
        write(manifest, '''schema_version = 1
[project]
name = "Second 🐈"
version = "2 beta"
id = "org.example.second"
''')
        write(project / "main.lua", source("second", "Second 🐈", "2 beta", "org.example.second"))
        wait_text(events, "second\n")
    finally:
        if process.poll() is None:
            process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGINT)
            process.wait(timeout=12)


def check_scaffolding(args, work, sdk, cli, env):
    project = work / "Jeu café"
    explicit = work / "Explicit Lua"
    run(cli, "new", project, cwd=work, env=env)
    run(cli, "new", "--lang", "lua", explicit, cwd=work, env=env)
    templates = Path(__file__).resolve().parents[1] / "tools" / "cli" / "templates"
    starter = (templates / "main.lua").read_text(encoding="utf-8")
    for target in (project, explicit):
        if (target / "main.lua").read_text(encoding="utf-8") != starter:
            raise RuntimeError("Generated Lua starter differs from the bundled template")
        config = target / ".luarc.json"
        if args.native_projects:
            types = sdk / args.datadir / "malvado" / "types"
            expected = {
                "runtime.version": "Lua 5.5",
                "workspace.library": [(types / name).as_posix() for name in ("lib", "globals")],
                "workspace.checkThirdParty": False,
            }
            if json.loads(config.read_text(encoding="utf-8")) != expected:
                raise RuntimeError("Generated LuaLS configuration does not reference the relocated SDK")
        elif config.exists():
            raise RuntimeError("The headless SDK generated LuaLS configuration")

    for flags in (("--c",), ("--lang=lua",), ("--lang", "unknown"), ("--lang", "lua", "--")):
        run(cli, "new", *flags, work / "invalid", cwd=work, env=env, code=2)
    run(cli, "new", "invalid", "--lang", "lua", cwd=work, env=env, code=2)
    if (work / "invalid").exists():
        raise RuntimeError("An invalid command created a project")
    run(cli, "new", project, cwd=work, env=env, code=1)
    if (project / "main.lua").read_text(encoding="utf-8") != starter:
        raise RuntimeError("The CLI overwrote an existing project")
    version = run(cli, "--version", cwd=work, env=env)
    metadata = dict(
        line.split("=", 1) for line in (sdk / args.datadir / "malvado" / "malvado-sdk-info.txt")
        .read_text(encoding="utf-8").splitlines()
    )
    if version.stdout.strip() != f"malvado {metadata['version']}":
        raise RuntimeError("The CLI did not report the SDK version")
    check_help(args, cli, project, work, env, version.stdout)

    if args.native_projects and os.name == "posix":
        quoted = sdk.with_name('SDK "quoted" \\ path')
        sdk.rename(quoted)
        try:
            quoted_cli = quoted / cli.relative_to(sdk)
            quoted_project = work / "Quoted SDK project"
            run(quoted_cli, "new", quoted_project, cwd=work, env=env)
            config = json.loads((quoted_project / ".luarc.json").read_text(encoding="utf-8"))
            types = quoted / args.datadir / "malvado" / "types"
            expected = [str(types / name) for name in ("lib", "globals")]
            if config["workspace.library"] != expected:
                raise RuntimeError("LuaLS configuration corrupted the SDK path")
            rust_project = work / "Rust with unsupported SDK path"
            result = run(quoted_cli, "new", "--lang", "rust", rust_project, cwd=work, env=env, code=1)
            if "Unsupported character in SDK path" not in result.stderr or rust_project.exists():
                raise RuntimeError("Rust scaffolding accepted a path unsupported by its CMake probe")
        finally:
            quoted.rename(sdk)
    return project


def check_help(args, cli, project, work, env, version):
    for flag in ("-V", "--version"):
        result = run(cli, flag, cwd=work, env=env)
        if result.stdout != version or result.stderr:
            raise RuntimeError("-V and --version did not print the same version to stdout")
    global_help = run(cli, "--help", cwd=work, env=env)
    for form in (("--help",), ("-h",), ("help",)):
        result = run(cli, *form, cwd=work, env=env)
        if (result.stdout, result.stderr, result.returncode) != (
            global_help.stdout, "", 0
        ):
            raise RuntimeError("Global help aliases did not produce identical successful output")
    help_text = global_help.stdout
    commands = ["new", "run", "build", "check", "export", "doctor", "help"]
    if args.fpg_fixture is not None:
        commands.append("fpg-export")
    if any(f"  {command} " not in help_text for command in commands):
        raise RuntimeError("Global help omitted an available command")
    if bool(args.fpg_fixture) != ("fpg-export" in help_text):
        raise RuntimeError("Help reported an incorrect FPG capability")
    if len(help_text.splitlines()) > 22 or any(text in help_text for text in (
        "--debug", "--log-level", "--runtime-sdk", "MALVADO_LOG_LEVEL",
    )):
        raise RuntimeError("Global help included command-specific details")

    command_help = {}
    for command in commands:
        pages = [run(cli, command, "--help", cwd=work, env=env),
                 run(cli, command, "-h", cwd=work, env=env),
                 run(cli, "help", command, cwd=work, env=env)]
        command_help[command] = pages[0].stdout
        if "Usage:" not in pages[0].stdout or any(
            (page.stdout, page.stderr) != (pages[0].stdout, "") for page in pages
        ):
            raise RuntimeError(f"Help forms differ for {command}")
    for command, expected in (
        ("run", ("--headless", "--debug[=LAYERS]", "--no-debug", "--log-level <LEVEL>",
                 "--log-level=LEVEL", "trace, debug, info, warn, error, off",
                 "fps, stats, colliders, world, bounds, pivots, process_ids",
                 "mutually exclusive", "independent of visual debugging",
                 "Lua context defaults to info", "graphics backend to warn")),
        ("new", ("PATH", "--lang", "lua, c, or rust", "default: lua")),
        ("export", ("[OUTPUT]", "dist/game", "dist/game.app", "--format", "--runtime-sdk",
                    "--android-sdk", "--output")),
    ):
        if not all(text in command_help[command] for text in expected):
            raise RuntimeError(f"Help omitted options, defaults, or constraints for {command}")

    android = ("export", "--target", "android-arm64")
    app = ("export", "--app")
    for mode, expected in ((app, ("dist/game.app", "--id", "on macOS")),
                           (android, ("apk|aab", "--release", "--bundle-tools", "--runtime-sdk",
                                      "--android-sdk", "--output", "--keystore", "--key-alias",
                                      "--probe-runner <FILE>", "MALVADO_ANDROID_RUNNER",
                                      "Rust exports require an executable ABI probe runner",
                                      "--store-password-env", "--key-password-env"))):
        page = run(cli, *mode, "--help", cwd=work, env=env)
        alias = run(cli, *mode, "-h", cwd=work, env=env)
        if (alias.stdout, alias.stderr, page.stderr) != (page.stdout, "", "") or not all(
            text in page.stdout for text in expected
        ):
            raise RuntimeError(f"Missing or inconsistent focused export help: {mode}")
        if any(text in page.stdout for text in ("--engine-version", "--project-")):
            raise RuntimeError("Help advertised private packager options")
    if "--keystore" in command_help["export"]:
        raise RuntimeError("General export help included signing details")

    invalid_cases = [
        ((), "malvado --help"), (("--version", "extra"), "malvado --help"),
        (("help", "missing"), "Unknown help topic"), (("unknown",), "Unknown command"),
        (("run", "--help", "--typo"), "malvado run --help"),
        (("build", "-h", "extra"), "malvado build --help"),
        (("check", "--help", "extra"), "malvado check --help"),
        (("new", "--lang", "lua", "--help"), "Invalid project path"),
        ((*app, "--bogus"), "malvado export --app --help"),
        ((*app, "--id", "--help"), "App ID must use dot-separated"),
        ((*android, "--bogus", "--help"), "malvado export --target android-arm64 --help"),
    ]
    if args.fpg_fixture is None:
        invalid_cases.extend([(("help", "fpg-export"), "Unknown help topic"),
                              (("fpg-export", "--help"), "Unknown command")])
    for invalid, hint in invalid_cases:
        result = run(cli, *invalid, cwd=work, env=env, code=2)
        if hint not in result.stderr or result.stdout or "Commands:" in result.stderr:
            raise RuntimeError(f"Invalid CLI arguments lacked a focused stderr error: {invalid}")
    if args.native_projects and os.name == "posix":
        for options, message in ((('--title=--help', '--format', 'invalid'), 'invalid choice'),
                                 (('--project',), 'ambiguous option')):
            result = run(cli, *android, *options, cwd=project,
                         env=dict(env, PATH=os.environ["PATH"]), code=2)
            if (message not in result.stderr or "android-arm64 --help" not in result.stderr
                    or "--project-" in result.stderr or "--engine-version" in result.stderr
                    or result.stdout):
                raise RuntimeError(f"Invalid Android arguments {options}: {result.stderr}")
    if (work / "dist").exists() or (project / "dist").exists():
        raise RuntimeError("Invalid export arguments created an output folder")

    # Copy only the CLI; help must not need the relocated SDK or a valid manifest.
    detached = work / f"detached-{cli.name}"
    shutil.copy2(cli, detached)
    write(project / "malvado.toml", "invalid = [")
    before = set(project.iterdir())
    for form in (("--help",), ("-V",), *((command, "--help") for command in commands),
                 (*app, "--help"), (*android, "--help")):
        result = run(detached, *form, cwd=project, env=env)
        if not result.stdout or result.stderr or set(project.iterdir()) != before:
            raise RuntimeError(f"Help needed the SDK or had project side effects: {form}")
    (project / "malvado.toml").unlink()


def check_diagnostics(args, sdk, cli, work, env):
    def report(environment):
        return run(cli, "doctor", cwd=work, env=environment).stdout

    result = report(dict(env, PATH=os.environ["PATH"]))
    graphics = "enabled" if args.has_graphics else "headless"
    if not all(label in result for label in (
        "Lua: Lua 5.5", "CMake: found", "Cargo: ", "Rust compiler: ",
        "Rust SDK: ", f"Graphics: {graphics}",
    )):
        raise RuntimeError(f"Doctor omitted a capability: {result}")
    installed = ("launchers and required licenses found" if args.native_projects
                 else "unavailable in this build")
    if f"Export: {installed}" not in result or "CMake: not found" not in report(env):
        raise RuntimeError("Doctor reported incorrect export readiness or tool availability")
    run(cli, "doctor", "extra", cwd=work, env=env, code=2)
    tools = work / "diagnostic tools"
    tools.mkdir()
    tool = tools / ("cargo.exe" if os.name == "nt" else "cargo")
    write(tool, "#!/bin/sh\nprintf ran > doctor-ran-cargo\n")
    tool.chmod(0o755)
    result = report(dict(env, PATH=str(tools)))
    if "Cargo: found" not in result or (work / "doctor-ran-cargo").exists():
        raise RuntimeError("Doctor did not discover Cargo without running it")

    if args.native_projects:
        suffix = ".exe" if os.name == "nt" else ""
        launcher = sdk / args.libexecdir / "malvado" / f"malvado-native-game{suffix}"
        manifest = sdk / args.datadir / "malvado" / "rust" / "malvado" / "Cargo.toml"
        for file, message in (
            (launcher, "Export: launchers or required licenses missing"),
            (manifest, "Rust SDK: not found"),
        ):
            saved = file.rename(file.with_suffix(".saved"))
            try:
                if message not in report(env):
                    raise RuntimeError(f"Doctor missed a missing SDK file: {file}")
            finally:
                saved.rename(file)


def check_debug_layer_mapping(cli, work, env):
    project = work / "Debug layers"
    project.mkdir()
    write(project / "main.lua", """\
local mv = require("malvado")
return {init = function()
    local config = mv.debug.config()
    local expected = os.getenv("EXPECTED_LAYER")
    for _, layer in ipairs({"fps", "stats", "colliders", "world", "bounds", "pivots", "process_ids"}) do
        assert(config[layer] == (layer == expected), "incorrect debug layer: " .. layer)
    end
end}
""")
    manifest = project / "malvado.toml"
    for layer in ("fps", "stats", "colliders", "world", "bounds", "pivots", "process_ids"):
        layer_env = dict(env, EXPECTED_LAYER=layer)
        run(cli, "run", "--headless", f"--debug={layer}", cwd=project, env=layer_env)
        write(manifest, f"[debug]\n{layer}=true\n")
        run(cli, "run", "--headless", cwd=project, env=layer_env)
        manifest.unlink()


def check_log_levels(cli, project, work, env):
    levels = ("trace", "debug", "info", "warn", "error")
    write(project / "main.lua", """\
local mv = require("malvado")
assert(mv.log_level() == (os.getenv("EXPECTED_LEVEL") or "info"))
for _, level in ipairs({"trace", "debug", "info", "warn", "error"}) do
    mv.log(level, "level-" .. level)
end
mv.set_log_level("debug")
assert(mv.log_level() == "debug")
mv.log("debug", "runtime-change")
return {init = function()
    assert(mv.log_level() == "debug")
    mv.log("info", "initialize-callback")
end}
""")
    for threshold in (*levels, "off"):
        result = run(cli, "run", "--headless", "--log-level", threshold, project,
                     cwd=work, env=dict(env, EXPECTED_LEVEL=threshold))
        visible = [] if threshold == "off" else [
            level for level in levels if levels.index(level) >= levels.index(threshold)
        ]
        for level in visible:
            if f"level-{level}" not in result.stderr:
                raise RuntimeError(f"{threshold} omitted {level} diagnostics")
        for level in set(levels) - set(visible):
            if f"level-{level}" in result.stderr:
                raise RuntimeError(f"{threshold} emitted {level} diagnostics")
        if "runtime-change" not in result.stderr or "initialize-callback" not in result.stderr:
            raise RuntimeError("The log level was not effective in runtime callbacks")
    output = run(cli, "run", "--headless", project, cwd=work,
                 env=dict(env, MALVADO_LOG_LEVEL="error", EXPECTED_LEVEL="info"))
    if "level-info" not in output.stderr or "level-error" not in output.stderr:
        raise RuntimeError("Environment-only logging changed the Lua context threshold")
    output = run(cli, "run", "--headless", "--log-level=trace", project, cwd=work,
                 env=dict(env, MALVADO_LOG_LEVEL="error", EXPECTED_LEVEL="trace"))
    if "level-trace" not in output.stderr:
        raise RuntimeError("The explicit CLI threshold did not override the environment")
    for invalid in (("--log-level",), ("--log-level=",), ("--log-level", "INFO"),
                    ("--log-level", "info", "--log-level=warn")):
        result = run(cli, "run", "--headless", *invalid, project, cwd=work, env=env, code=2)
        if "log-level" not in result.stderr:
            raise RuntimeError(f"Invalid log-level usage was not actionable: {invalid}")
    for command in ("build", "check"):
        run(cli, command, "--log-level", cwd=project, env=env, code=2)
        run(cli, command, "--log-level=info", cwd=project, env=env, code=2)
        run(cli, command, "--log-level", "info", cwd=project, env=env, code=2)
    loose = work / "loose log script.lua"
    write(loose, 'assert(require("malvado").log_level() == "debug")')
    run(cli, "run", "--headless", "--no-debug", "--log-level=debug", loose, cwd=work, env=env)
    write(project / "main.lua", 'error("fatal survives off")')
    result = run(cli, "run", "--headless", "--log-level", "off", project,
                 cwd=work, env=env, code=1)
    if "fatal survives off" not in result.stderr:
        raise RuntimeError("off suppressed a mandatory Lua error")


def check_fpg(args, cli, work, env):
    if args.fpg_fixture is None:
        run(cli, "fpg-export", "input", "output", cwd=work, env=env, code=2)
        if (work / "output").exists():
            raise RuntimeError("An assets-free build created FPG output")
        return

    source = work / "FPG café.fpg"
    source.write_bytes(args.fpg_fixture.read_bytes())
    subprocess.run(
        [sys.executable, Path(__file__).with_name("fpg_cli.py").resolve(), cli, source],
        cwd=work, env=env, check=True, timeout=45,
    )


def check_desktop_exports(args, cli, work, env):
    fixtures = Path(__file__).resolve().parent
    for name in ("export_game", "native_cli"):
        subprocess.run(
            [args.cmake, f"-DCLI={cli}", f"-DWORK={work / name}", "-DVISUAL=OFF",
             "-P", fixtures / f"{name}.cmake"],
            cwd=work, check=True, timeout=120,
        )
    project = work / "export race project"
    project.mkdir()
    (project / "assets").mkdir()
    (project / "assets" / "payload.bin").write_bytes(b"export\0asset")
    write(project / "assets" / "payload.json", '{"relocated":true}')
    write(project / "malvado.toml", '''schema_version = 1
[project]
language = "lua"
name = "Export café 🐈"
version = "2 beta"
id = "org.example.cafe"
''')
    write(project / "main.lua", """\
local mv = require("malvado")
local info = mv.game_info()
assert(info.name == "Export café 🐈" and info.version == "2 beta" and info.id == "org.example.cafe")
assert(mv.log_level() == (os.getenv("EXPECTED_LEVEL") or "info"))
assert(mv.asset_read("assets/payload.bin") == "export\\0asset")
assert(mv.asset_read("assets/payload.json", "json").relocated)
mv.log("info", "export-default")
mv.set_log_level("error")
assert(mv.log_level() == "error")
mv.log("info", "export-muted")
mv.log("error", "export-runtime")
for _, enabled in pairs(mv.debug.config()) do assert(not enabled) end
if os.getenv("EXPECT_EXPORT_ARGS") then
    local args = mv.game_args()
    assert(args[1] == "--authoring-debug=default")
    assert(args[2] == "--authoring-log-level=trace" and args[3] == "--scene")
    assert(args[4] == "--" and args[5] == nil)
else
    assert(#mv.game_args() == 0)
end
print('export race works')
""")
    authoring = run(cli, "run", "--headless", "--log-level=off", project, cwd=work,
                    env=dict(env, EXPECTED_LEVEL="off"))
    if "export-default" in authoring.stderr or "export-runtime" not in authoring.stderr:
        raise RuntimeError("The authoring run did not apply the startup and runtime levels")
    if os.name == "nt":
        outside = work / "external assets"
        outside.mkdir()
        subprocess.run(
            [os.environ["COMSPEC"], "/d", "/c", "mklink", "/j", "junction", outside],
            cwd=project, check=True, timeout=20,
        )
        output = work / "with junction"
        run(cli, "export", output, cwd=project, env=env, code=1)
        if output.exists():
            raise RuntimeError("Export copied a Windows junction")
        (project / "junction").rmdir()
        reserved = project / "GAME.EXE"
        write(reserved, "reserved")
        run(cli, "export", output, cwd=project, env=env, code=1)
        if output.exists():
            raise RuntimeError("Export accepted a case-insensitive reserved executable name")
        reserved.unlink()

    destination = work / "concurrent export"
    destination.mkdir()
    run(cli, "export", destination, cwd=project, env=env, code=1)
    if list(destination.iterdir()):
        raise RuntimeError("Export modified an existing empty destination")
    destination.rmdir()

    def attempt():
        return subprocess.run(
            [cli, "export", destination], cwd=project, env=env,
            capture_output=True, timeout=30,
        )
    with ThreadPoolExecutor(max_workers=2) as workers:
        results = [workers.submit(attempt) for _ in range(2)]
        results = [result.result() for result in results]
    if sorted(result.returncode for result in results) != [0, 1]:
        raise RuntimeError(f"Expected one publisher for the export destination: {results}")
    if list(work.glob(".malvado-export-*")):
        raise RuntimeError("The losing publisher left its staging directory")
    suffix = ".exe" if os.name == "nt" else ""
    moved = work / "moved lua export"
    shutil.move(destination, moved)
    game = moved / f"game{suffix}"
    result = run(game, "--headless", "--authoring-debug=default",
                 "--authoring-log-level=trace", "--scene", "--", cwd=work,
                 env=dict(env, MALVADO_LOG_LEVEL="trace", EXPECT_EXPORT_ARGS="1"))
    if "export race works" not in result.stdout:
        raise RuntimeError("Authoring-looking arguments changed the exported game startup")
    result = run(game, "--headless", cwd=work, env=dict(env, MALVADO_LOG_LEVEL="trace"))
    if "export race works" not in result.stdout:
        raise RuntimeError("The winning export was not playable")
    if "export-default" not in result.stderr or "export-runtime" not in result.stderr:
        raise RuntimeError("The relocated export did not preserve default/runtime logging")
    if "export-muted" in result.stderr:
        raise RuntimeError("The relocated export ignored the runtime context level change")


def check_run_arguments(cli, work, env):
    values = ["--help", "--watch", "", "two words", "*;$(x)", "--watch", "--", "--headless"]
    if os.name != "nt":  # The C runner uses the Windows CRT's narrow argv.
        values.append("🚀")
    expected = "{" + ", ".join(repr(value) for value in values) + "}"

    def source(declarative):
        check = f'''\
local mv = require("malvado")
mv.import_globals()
assert(arg == nil)
local expected = {expected}
local function check_args()
    local first = mv.game_args()
    assert(#first == {len(values)})
    for i, value in ipairs(expected) do assert(first[i] == value) end
    first[1] = "mutated"
    local second = game_args()
    for i, value in ipairs(expected) do assert(second[i] == value, i .. ":" .. tostring(second[i]) .. ":" .. value) end
    assert(not pcall(mv.game_args, "extra"))
    assert(mv.game_args == mv.game.args)
    assert(mv.game.args()[1] == expected[1])
    assert(mv.get_args == nil and get_args == nil and args == nil)
end
check_args()
'''
        return check + ("return {init = check_args}\n" if declarative else "mv.start(check_args)\n")

    explicit = work / "argument script.lua"
    write(explicit, source(False))
    run(cli, "run", "--headless", explicit, "--", *values, cwd=work, env=env)
    empty = work / "empty arguments.lua"
    write(empty, '''local mv = require("malvado")
assert(#mv.game_args() == 0)
local a, b = mv.game_args(), mv.game_args()
assert(a ~= b and #b == 0)
return {}
''')
    run(cli, "run", "--headless", empty, "--", cwd=work, env=env)
    project = work / "argument manifest project"
    project.mkdir()
    write(project / "malvado.toml", '''schema_version = 1
[project]
language = "lua"
entry = "entry.lua"
''')
    write(project / "entry.lua", source(True))
    run(cli, "run", "--headless", project, "--", *values, cwd=work, env=env)


def check_game_info(cli, work, env):
    project = work / "Game info café"
    project.mkdir()
    manifest = project / "malvado.toml"
    write(manifest, '''schema_version = 1
[project]
language = "lua"
entry = "main.lua"
name = "Game café 🐈"
version = "2 beta"
id = "org.example.cafe"
''')
    script = '''local mv = require("malvado")
mv.import_globals()
local function check(name, version, id)
    local first, second = mv.game_info(), mv.game_info()
    assert(first ~= second)
    for _, info in ipairs({first, mv.game.info(), game_info()}) do
        assert(info.name == name and info.version == version and info.id == id)
    end
    assert(not pcall(mv.game_info, "unexpected"))
end
check("Game café 🐈", "2 beta", "org.example.cafe")
local Probe = mv.process(function() check("Game café 🐈", "2 beta", "org.example.cafe") end)
mv.start(function() Probe() end)
'''
    write(project / "main.lua", script)
    write(project / "loose.lua", script)
    run(cli, "run", "--headless", project, cwd=work, env=env)
    run(cli, "run", "--headless", project / "loose.lua", cwd=work, env=env)

    write(manifest, '''schema_version = 1
[project]
language = "lua"
id = "org.example.partial"
''')
    write(project / "main.lua", '''local mv = require("malvado")
local info = mv.game_info()
assert(info.name == nil and info.version == nil and info.id == "org.example.partial")
''')
    run(cli, "run", "--headless", project, cwd=work, env=env)

    manifest.unlink()
    write(project / "main.lua", '''local mv = require("malvado")
local info = mv.game_info()
assert(info.name == nil and info.version == nil and info.id == nil)
''')
    run(cli, "run", "--headless", project, cwd=work, env=env)


def check_android_export(args, cli, work, env):
    project = work / "Android project"
    project.mkdir()
    entry = project / "main.lua"
    write(entry, "return {}")
    target = ("export", "--target", "android-arm64")
    run(cli, "export", "--target=android-arm64", cwd=project, env=env, code=2)
    write(project / "Cargo.toml", "[package]")
    result = run(cli, *target, cwd=project, env=env, code=2)
    if "Ambiguous project" not in result.stderr:
        raise RuntimeError("Android export did not check project language ambiguity")
    (project / "Cargo.toml").unlink()
    write(entry, "function invalid(")
    result = run(cli, *target, cwd=project, env=env, code=1)
    if "main.lua" not in result.stderr:
        raise RuntimeError("Android export did not check Lua syntax before packaging")
    write(entry, "return {}")
    if not args.native_projects or os.name == "nt":
        result = run(cli, *target, cwd=project, env=env, code=1)
        expected = ("requires macOS or Linux" if args.native_projects
                    else "requires an installed graphical SDK")
        if expected not in result.stderr:
            raise RuntimeError("Android export did not report its host or SDK limit")
        return

    write(project / "main.c", "invalid C source")
    write(project / "CMakeLists.txt", "invalid CMake source")
    tools = dict(env, PATH=os.environ["PATH"])
    run(cli, *target, cwd=project, env=tools, code=2)
    result = run(cli, *target, cwd=project, env=env, code=127)
    if "Cannot launch python3" not in result.stderr:
        raise RuntimeError("Android export did not report missing Python")
    runtime = work / "wrong runtime SDK"
    info = runtime / "share/malvado/malvado-sdk-info.txt"
    info.parent.mkdir(parents=True)
    write(info, "version=incompatible\nsystem=android\narchitecture=aarch64\n")
    keystore = work / "test key.p12"
    output = work / "not published" / "game.apk"
    write(keystore, "not used")
    options = (
        *target, "--format", "apk", "--release", "--runtime-sdk", runtime,
        "--android-sdk", work, "--output", output, "--title", "Game & café",
        "--keystore", keystore, "--key-alias", "fixture",
        "--store-password-env", "MALVADO_TEST_STORE", "--engine-version=incompatible",
    )
    # The real installed Python packager validates the forwarded options before any build tools run.
    for language in ("Lua", "C", "Rust"):
        if language == "C":
            entry.unlink()
        if language == "Rust":
            (project / "main.c").unlink()
            (project / "CMakeLists.txt").unlink()
            write(project / "Cargo.toml", "[package]")
        result = run(cli, *options, cwd=project,
                     env=dict(tools, MALVADO_TEST_STORE="fixture-test-value"), code=1)
        if "Android runtime SDK version/system mismatch" not in result.stderr:
            raise RuntimeError(f"Android {language} export did not verify the installed engine version")
        if "fixture-test-value" in result.stdout + result.stderr or output.parent.exists():
            raise RuntimeError("Android export leaked a signing value or published invalid output")


def check_directory_commands(args, cli, project, work, env):
    directory = work / "recursive checks"
    directory.mkdir()
    run(cli, "check", directory, cwd=work, env=env, code=1)
    (directory / "nested").mkdir()
    (directory / ".hidden").mkdir()
    write(directory / ".hidden" / "invalid.lua", "function hidden(")
    write(directory / ".hidden.lua", "function hidden(")
    write(directory / "ignored.txt", "function ignored(")
    write(directory / "nested" / "syntax.lua", 'assert(io.open("checked side effect", "w")):close()')
    invalid_target = work / "invalid link target.lua"
    write(invalid_target, "function linked(")
    if os.name == "posix":
        (directory / "linked.lua").symlink_to(invalid_target)
        (directory / "loop").symlink_to(directory, target_is_directory=True)
    elif os.name == "nt":
        (work / "linked source").mkdir()
        write(work / "linked source" / "invalid.lua", "function linked(")
        subprocess.run(
            [os.environ["COMSPEC"], "/d", "/c", "mklink", "/j", "junction", r"..\linked source"],
            cwd=directory, check=True, timeout=20,
        )
    result = run(cli, "check", directory, cwd=work, env=env)
    if "syntax.lua" not in result.stdout or (directory / "checked side effect").exists():
        raise RuntimeError("Recursive check skipped Lua source or executed it")
    write(directory / "nested" / "one.lua", "function one(")
    write(directory / "two.lua", "function two(")
    result = run(cli, "check", cwd=directory, env=env, code=1)
    if any(name not in result.stderr for name in ("one.lua", "two.lua")):
        raise RuntimeError("Recursive check stopped before reporting all syntax errors")
    (directory / "nested" / "one.lua").unlink()
    (directory / "two.lua").unlink()
    deep = directory.joinpath(*(["d"] * 65))
    deep.mkdir(parents=True)
    result = run(cli, "check", cwd=directory, env=env, code=1)
    if "Directory nesting exceeds 64" not in result.stderr:
        raise RuntimeError("Recursive check exceeded the depth limit")

    ambiguous = work / "legacy ambiguous project"
    ambiguous.mkdir()
    write(ambiguous / "main.lua", "return true")
    write(ambiguous / "Cargo.toml", "[package]")
    for command in (("check",), ("run", "--headless")):
        output = run(cli, *command, ambiguous, cwd=work, env=env, code=2)
        if "Ambiguous project" not in output.stderr:
            raise RuntimeError("Project language conflict was ignored")
    run(cli, "check", project / "main.lua", cwd=work, env=env)
    run(cli, "run", "--headless", project / "main.lua", cwd=project, env=env)

    write(project / "main.c", "invalid C source")
    write(project / "CMakeLists.txt", "invalid CMake source")
    run(cli, "check", cwd=project, env=env)
    run(cli, "run", "--headless", cwd=project, env=env)
    native = work / "native files"
    native.mkdir()
    for file in ("main.c", "CMakeLists.txt"):
        write(native / file, "invalid source")
    write(native / "script.lua", "return true")
    if not args.native_projects:
        run(cli, "check", native, cwd=work, env=env)
        output = run(cli, "build", native, cwd=work, env=env, code=1)
        if "C builds require a graphical SDK" not in output.stderr or (native / ".malvado").exists():
            raise RuntimeError("The headless SDK attempted a managed C build")


def check_manifest(args, cli, work, env):
    project = work / "manifest project"
    script_dir = "game scripts" if os.name == "nt" else "game scripts 空"
    (project / script_dir).mkdir(parents=True)
    (project / "assets" / "nested").mkdir(parents=True)
    write(project / "assets" / "nested" / "value.txt", "asset")
    write(project / "malvado.toml", """\
schema_version = 1
[project]
language = "lua"
entry = "GAME_SCRIPT_DIR/start.lua"
[game]
process_fps = 30
[window]
mode = "windowed"
[assets]
directory = "assets"
[debug]
enabled = true
[logging]
level = "warn"
""".replace("GAME_SCRIPT_DIR", script_dir))
    write(project / script_dir / "start.lua", """\
local mv = require("malvado")
assert(io.open("executed", "w")):close()
assert(mv.log_level() == (os.getenv("EXPECTED_LEVEL") or "warn"))
local asset = assert(io.open(mv.get_assets_dir() .. "/nested/value.txt"))
assert(asset:read("a") == "asset")
asset:close()
local doc = mv.json.decode('{"items":[],"next":null}')
assert(doc.next == mv.JSON_NULL)
assert(mv.json.encode(doc) == '{"items":[],"next":null}')
mv.log("debug", "manifest-hidden")
mv.log("error", "manifest-visible")
local override = os.getenv("OVERRIDE_FPS")
local exported = os.getenv("EXPECTED_LEVEL") == "info"
local worker = mv.process(function(self)
    assert(self.fps == (override and 0 or 30))
    assert(mv.snapshot().tick == 1)
    mv.frame()
    assert(mv.snapshot().tick == (override and 2 or 3))
end)
local function init()
    local c = mv.debug.config()
    assert(c.fps == not exported and c.stats == not exported)
    assert(c.colliders == not exported and c.world == not exported)
    worker()
    print("manifest-started")
    mv.log("info", "manifest-init")
end
if override then
    mv.start(init, {fps = 0})
else
    return {init = init}
end
""")
    # Check validates syntax and project configuration, but must not evaluate the entry.
    run(cli, "check", project, cwd=work, env=env)
    if (project / "executed").exists():
        raise RuntimeError("Manifest check executed Lua code")
    result = run(cli, "run", "--headless", project, cwd=work,
                 env=dict(env, EXPECTED_LEVEL="warn"))
    if "manifest-visible" not in result.stderr or "manifest-hidden" in result.stderr:
        raise RuntimeError("Manifest logging defaults were not applied")
    override = run(cli, "run", "--headless", "--log-level=debug", project, cwd=work,
                   env=dict(env, EXPECTED_LEVEL="debug", OVERRIDE_FPS="1"))
    if "manifest-hidden" not in override.stderr:
        raise RuntimeError("Explicit logging did not override the manifest")
    if args.has_graphics:
        output = work / "manifest export"
        run(cli, "export", output, cwd=project, env=env)
        startup = (output / ".malvado-runtime").read_text(encoding="utf-8")
        if startup.replace("\\", "/") != (
            f"{script_dir}/start.lua\nv1;m=windowed;f=30;a=617373657473\n"
        ):
            raise RuntimeError("The desktop launcher did not embed the authored window mode")
        relocated = output.rename(work / "relocated manifest export")
        if (relocated / "malvado.toml").exists():
            raise RuntimeError("Export included the authoring manifest")
        suffix = ".exe" if os.name == "nt" else ""
        player = run(relocated / f"game{suffix}", "--headless", cwd=work,
                     env=dict(env, EXPECTED_LEVEL="info"))
        if "manifest-started" not in player.stdout:
            raise RuntimeError("Relocated manifest export did not run the initializer")
    manifest_path = project / "malvado.toml"
    original = manifest_path.read_text(encoding="utf-8")
    write(manifest_path, original.replace(f'{script_dir}/start.lua', f'{script_dir}//start.lua'))
    if args.has_graphics:
        invalid_output = work / "invalid manifest export"
        invalid = run(cli, "export", invalid_output, cwd=project, env=env, code=2)
        if "project.entry" not in invalid.stderr or invalid_output.exists():
            raise RuntimeError("Invalid manifest export did not fail before publishing")
    write(manifest_path, original.replace('[project]\n', '[project]\nunknown = true\n'))
    # Invalid manifest diagnostics are reported before the selected entry can run.
    result = run(cli, "run", "--headless", project, cwd=work, env=env, code=2)
    if "unknown" not in result.stderr or "manifest-visible" in result.stderr:
        raise RuntimeError("Manifest diagnostics were not reported before Lua execution")


def check_graphical_cli_modes(cli, work, env):
    """Exercise CLI mode handling through the installed graphical runtime."""
    project = work / "graphical mode watch"
    project.mkdir()
    manifest = project / "malvado.toml"
    entry = project / "main.lua"
    marker = work / "graphical mode events"
    heartbeat = work / "graphical mode heartbeat"
    output = work / "graphical mode watch.log"
    room = project / "room.json"
    mode_env = dict(env, WINDOW_MODE_EVENTS=str(marker), WINDOW_MODE_HEARTBEAT=str(heartbeat))
    write(room, '{"name":"Forest","x":24,"y":40}')

    def settings(width):
        return f'''\
schema_version = 1
[project]
language = "lua"
entry = "main.lua"
[window]
mode = "fullscreen"
width = {width}
[game]
width = 80
height = 60
'''

    room_process = '''\
local mv = require("malvado")
local room = assert(mv.asset_read("room.json", "json"))
assert(room.name == "Forest" and room.y == 40)
local palette = mv.palette.create({mv.color.rgb(128, 64, 32)})
local actor = mv.process(function(self)
    assert(self.alpha == 0.5 and self.tint[1] == 128)
    mv.set_color(palette:get(0))
    mv.draw_rect {x = room.x, y = room.y, width = 4, height = 4}
    mv.frame()
end)
local function draw_room()
    local w, h = mv.game.size()
    assert(w == 80 and h == 60)
    actor {alpha = 0.5, tint = palette:get(0), blend = "add"}
end
'''

    def script(label, width):
        return room_process + f'''\
local game = mv.process(function()
    while true do
        local pulse = assert(io.open(os.getenv("WINDOW_MODE_HEARTBEAT"), "a"))
        pulse:write(".")
        pulse:close()
        for _ = 1, 10 do mv.frame() end
    end
end)
mv.start(function()
    assert(mv.window_mode() == mv.WINDOW_MODE_WINDOWED)
    assert(mv.window_size() == {width})
    draw_room()
    local file = assert(io.open(os.getenv("WINDOW_MODE_EVENTS"), "a"))
    file:write("{label}:" .. room.x .. "\\n")
    file:close()
    game()
end)
'''

    write(manifest, settings(320))
    write(entry, room_process + '''\
return { init = function()
    assert(mv.window_mode() == mv.WINDOW_MODE_WINDOWED)
    draw_room()
    print("room-ready:" .. room.x)
end }
''')
    ordinary = run(cli, "run", "--windowed", project, cwd=work, env=env)
    if "room-ready:24" not in ordinary.stdout:
        raise RuntimeError(f"Ordinary launch did not read the room: {ordinary.stdout}")
    write(entry, script("watch-started", 320))
    with output.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [cli, "run", "--watch", "--windowed", str(project)], cwd=work,
            env=mode_env, stdout=log, stderr=subprocess.STDOUT,
        )

    def wait_text(path, text, timeout=15):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists() and text in path.read_text(encoding="utf-8", errors="replace"):
                return
            if process.poll() is not None:
                raise RuntimeError(f"Graphical watch exited before {text!r}: {output.read_text(errors='replace')}")
            time.sleep(0.05)
        raise RuntimeError(f"Timed out waiting for {text!r}: {output.read_text(errors='replace')}")

    try:
        wait_text(marker, "watch-started:24\n")
        # A malformed manifest must leave the current graphical generation alive.
        write(manifest, "schema_version = [")
        wait_text(output, "Keeping current game")
        previous = heartbeat.stat().st_size
        wait_text(heartbeat, "." * (previous + 2))
        if marker.read_text(encoding="utf-8") != "watch-started:24\n":
            raise RuntimeError("Invalid manifest restarted the graphical game")
        write(manifest, settings(480))
        write(entry, script("watch-recovered", 480))
        wait_text(marker, "watch-recovered:24\n")
        # A JSON room edit is an asset-only change and must restart the game.
        write(room, '{"name":"Forest","x":32,"y":40,"revision":2}')
        wait_text(marker, "watch-recovered:32\n")
    finally:
        if process.poll() is None:
            process.send_signal(signal.SIGINT)
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)

    # Export embeds authored mode. Relocation must not depend on the authoring
    # manifest or an authoring CLI override.
    write(entry, room_process + '''\
return { init = function()
    assert(mv.window_mode() == mv.WINDOW_MODE_FULLSCREEN)
    draw_room()
    print("authored-fullscreen:" .. room.x)
end }
''')
    export = work / "graphical mode export"
    run(cli, "export", export, cwd=project, env=env)
    startup = (export / ".malvado-runtime").read_text(encoding="utf-8")
    if startup.splitlines()[-1] != "v1;w=480;m=fullscreen;q=80,60,i":
        raise RuntimeError(f"Desktop export did not embed authored fullscreen mode: {startup!r}")
    relocated = work / "relocated graphical mode export"
    export.rename(relocated)
    shutil.rmtree(project)
    if (relocated / "malvado.toml").exists():
        raise RuntimeError("Desktop export included the authoring manifest")
    player = relocated / ("game.exe" if os.name == "nt" else "game")
    with subprocess.Popen([player], cwd=work, env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True) as child:
        try:
            stdout, stderr = child.communicate(timeout=20)
        except subprocess.TimeoutExpired:
            child.kill()
            child.communicate()
            raise RuntimeError("Relocated graphical export did not exit")
    if child.returncode != 0 or "authored-fullscreen:32" not in stdout:
        raise RuntimeError(f"Relocated export did not use authored fullscreen mode: {stdout}{stderr}")


def check_graphical_asset_reload(cli, work, env, fpg_fixture):
    """Exercise selective PNG replacement through the installed watch channel."""
    import struct
    import zlib

    project = work / "live image watch"
    project.mkdir()
    entry = project / "main.lua"
    events = work / "live image events.log"
    output = work / "live image watch.log"
    control = work / "live image dependency.txt"
    fixtures = Path(__file__).resolve().parent / "fixtures"
    shutil.copyfile(fixtures / "silence.wav", project / "silence.wav")
    if fpg_fixture:
        run(cli, "fpg-export", fpg_fixture, project / "converted", cwd=work, env=env)

    def png(red, green, blue, width=2, height=3, name="sprite.png"):
        def chunk(name, data):
            return (struct.pack(">I", len(data)) + name + data
                    + struct.pack(">I", zlib.crc32(name + data)))
        rows = b"".join(b"\0" + bytes((red, green, blue, 255)) * width
                        for _ in range(height))
        encoded = (b"\x89PNG\r\n\x1a\n"
                   + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
                   + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
        temporary = project / (name + ".tmp")
        temporary.write_bytes(encoded)
        os.replace(temporary, project / name)

    write(entry, '''local mv = require("malvado")
local image
local converted_image
local function dependency_mode()
    local file = io.open(os.getenv("LIVE_IMAGE_DEPENDENCY"), "r")
    if not file then return "" end
    local mode = file:read("*a")
    file:close()
    return mode
end
local dependency = mv.process(function(self)
    while true do
        local mode = dependency_mode()
        if mode == self.kind then
            local handle
            if mode == "mutable" then
                handle = mv.load_image("sprite.png", {mutable = true})
            elseif mode == "fpg" then
                handle = mv.load_asset("converted/manifest.json")
            else
                local palette = mv.palette_create({mv.rgb(255, 0, 0)})
                handle = mv.load_indexed_image("sprite.png", palette)
            end
            print("dependency-ready:" .. mode)
            while dependency_mode() == mode do
                if mode == "fpg" then assert(handle:count() == 2)
                else assert(mv.image_size(handle) == 2) end
                mv.frame()
            end
            return
        end
        mv.frame()
    end
end)
local second = mv.process(function(self)
    while true do
        assert(self.graph == image and self.marker == "shared")
        mv.frame()
    end
end)
local actor = mv.process(function(self)
    local ticks = 0
    mv.draw_image {image = image, x = 50, y = 20, pivot = "center"}
    while true do
        ticks = ticks + 1
        if ticks % 3 == 0 then collectgarbage("collect") end
        assert(self.graph == image and self.custom == "kept")
        if ticks % 3 == 0 then
            local width, height = mv.image_size(self.graph)
            local copy = assert(mv.image_clone(image))
            local pixel = mv.image_get_pixel(copy, 0, 0)
            local event = assert(io.open(os.getenv("LIVE_IMAGE_EVENTS"), "a"))
            event:write(string.format("state:%d:%d:%d:%d:%d:%d:%d:%s\\n",
                self.id, ticks, width, height, pixel[1], pixel[2], pixel[3], self.custom))
            if converted_image then
                local fpg_width, fpg_height = mv.image_size(converted_image)
                event:write(string.format("converted:%d:%d\\n", fpg_width, fpg_height))
            end
            event:close()
        end
        mv.frame()
    end
end)
mv.start(function()
    image = assert(mv.load_asset("sprite.png", {pivot = "center"}))
    if os.getenv("LIVE_IMAGE_FPG") == "1" then
        converted_image = mv.load_image("converted/7.png")
        dependency {kind = "fpg"}
    end
    _G.live_image = image
    local sound = assert(mv.load_sound("silence.wav"))
    mv.play_sound(sound)
    dependency {kind = "mutable"}
    dependency {kind = "indexed"}
    second {x = 20, y = 20, graph = image, marker = "shared"}
    actor {x = 100, y = 20, graph = image, custom = "kept"}
end, {width = 160, height = 100, title = "Live image watch"})
''')
    png(255, 0, 0)
    watch_env = dict(env, LIVE_IMAGE_EVENTS=str(events), LIVE_IMAGE_DEPENDENCY=str(control),
                     LIVE_IMAGE_FPG="1" if fpg_fixture else "0")
    with output.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [cli, "run", "--watch=assets", str(project)], cwd=work, env=watch_env,
            stdout=log, stderr=subprocess.STDOUT,
            **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
        )

    def read(path):
        return path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""

    def wait(path, text, timeout=15, after=0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if text in read(path)[after:]:
                return
            if process.poll() is not None:
                raise RuntimeError(f"Live image watch exited before {text!r}: {read(output)}")
            time.sleep(0.04)
        raise RuntimeError(f"Timed out waiting for {text!r}: {read(output)}")

    def states():
        lines = [line for line in read(events).splitlines() if line.startswith("state:")]
        return [line.split(":") for line in lines]

    try:
        wait(events, ":2:3:255:0:0:kept\n")
        first = states()[0]
        for kind in ("mutable", "indexed"):
            write(control, kind)
            wait(output, "dependency-ready:" + kind)
            offset = len(read(output))
            png(0, 0, 255, 5, 4)
            wait(output, "metadata-dependent, indexed, or mutable", after=offset)
            offset = len(read(events))
            wait(events, ":2:3:255:0:0:kept\n", after=offset)
            control.unlink()
            offset = len(read(events))
            wait(events, ":2:3:255:0:0:kept\n", after=offset)
            offset = len(read(events))
            png(0, 255, 0)
            wait(events, ":2:3:0:255:0:kept\n", after=offset)
            offset = len(read(events))
            png(255, 0, 0)
            wait(events, ":2:3:255:0:0:kept\n", after=offset)
        if fpg_fixture:
            converted = (project / "converted" / "7.png").read_bytes()
            original_width, original_height = struct.unpack_from(">II", converted, 16)
            original_size = f"converted:{original_width}:{original_height}\n"
            write(control, "fpg")
            wait(output, "dependency-ready:fpg")
            offset = len(read(output))
            png(0, 0, 255, 9, 6, "converted/7.png")
            wait(output, "metadata-dependent, indexed, or mutable", after=offset)
            wait(events, original_size, after=len(read(events)))
            control.unlink()
            wait(events, original_size, after=len(read(events)))
            offset = len(read(events))
            png(0, 255, 0, 10, 7, "converted/7.png")
            wait(events, "converted:10:7\n", after=offset)
        png(0, 0, 255, 5, 4)
        wait(events, ":5:4:0:0:255:kept\n")
        resized = states()[-1]
        if resized[1] != first[1] or int(resized[2]) <= int(first[2]):
            raise RuntimeError(f"Live image edit replaced process/coroutine state: {first} -> {resized}")
        # Repeated atomic saves with distinct contents stay in place.
        before = read(output).count("Image reload accepted")
        png(255, 255, 0, 5, 4)
        wait(events, ":5:4:255:255:0:kept\n")
        yellow = states()[-1]
        offset = len(read(events))
        png(0, 0, 255, 5, 4)
        wait(events, ":5:4:0:0:255:kept\n", after=offset)
        blue = states()[-1]
        if blue[1] != first[1] or int(blue[2]) <= int(yellow[2]):
            raise RuntimeError(f"Second blue save did not preserve the process: {yellow} -> {blue}")
        deadline = time.monotonic() + 10
        while read(output).count("Image reload accepted") < before + 2:
            if time.monotonic() >= deadline or process.poll() is not None:
                raise RuntimeError(f"Repeated image saves were not handled: {read(output)}")
            time.sleep(0.04)
        (project / "sprite.png").write_bytes(b"partial PNG")
        wait(output, "Image reload rejected")
        rejected_count = read(output).count("Image reload rejected")
        for remove in (False, True):
            if remove:
                (project / "sprite.png").unlink()
                wait(output, "cannot open the replacement PNG")
            offset = len(read(events))
            wait(events, ":5:4:0:0:255:kept\n", after=offset)
            current = states()[-1]
            if current[1] != first[1] or int(current[2]) <= int(blue[2]):
                raise RuntimeError(f"Rejected edit did not preserve the process: {blue} -> {current}")
            blue = current
        png(0, 255, 0, 5, 4)
        wait(events, ":5:4:0:255:0:kept\n")
        recovered = states()[-1]
        if recovered[1] != first[1] or int(recovered[2]) <= int(resized[2]):
            raise RuntimeError(f"Recovery restarted the game: {resized} -> {recovered}")
        if read(output).count("Image reload rejected") <= rejected_count:
            raise RuntimeError("Deleted image did not produce an additional rejection")
        if "Restarted game process" in read(output) or "Restarting game" in read(output):
            raise RuntimeError(f"A selective PNG edit used the restart policy: {read(output)}")
        # A watched PNG with no loaded cache entry is not reported as a
        # successful replacement and does not restart the running generation.
        png(200, 30, 180, 3, 2, "orphan.png")
        wait(output, "Image reload no live consumer")
        if "Restarting game" in read(output):
            raise RuntimeError(f"An unused PNG caused a restart: {read(output)}")
        # A mixed source/PNG save must keep restart intent through validation
        # and cannot be consumed as a PNG-only update.
        source = read(entry).replace('self.custom == "kept"', 'self.custom == "restarted"')
        source = source.replace('custom = "kept"', 'custom = "restarted"')
        write(entry, source)
        png(11, 12, 13, 4, 4)
        wait(output, "Restarting game")
        wait(events, ":4:4:11:12:13:restarted\n")
        if states()[-1][8] != "restarted":
            raise RuntimeError("A mixed Lua/PNG edit did not restart the process")
        mixed = states()[-1]
        png(14, 15, 16, 4, 4)
        wait(events, ":4:4:14:15:16:restarted\n")
        retained = states()[-1]
        if retained[1] != mixed[1] or int(retained[2]) <= int(mixed[2]):
            raise RuntimeError(f"A PNG-only edit after retained restart did not stay live: {mixed} -> {retained}")
    finally:
        if process.poll() is None:
            process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGINT)
        try:
            result = process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)
            raise
        if result != 0:
            raise RuntimeError(f"Live image watch did not stop cleanly: {read(output)}")


def check_graphical_watch_retained(cli, runner, work, env):
    """Exercise retained-window generations through the installed CLI."""
    import struct
    import zlib

    project = work / "retained graphical watch"
    project.mkdir()
    entry = project / "main.lua"
    manifest = project / "malvado.toml"
    events = work / "retained graphical events"
    output = work / "retained graphical watch.log"
    worker_script = work / "retained-watch-worker.py"
    worker_pids_file = work / "retained-watch-worker-pids"
    write(worker_script, """import os, sys, time
with open(os.environ["RETAINED_WORKER_PIDS"], "a", encoding="utf-8") as output:
    output.write(f"{sys.argv[1]} {os.getpid()}\\n")
time.sleep(120)
""")
    watch_env = dict(env, RETAINED_EVENTS=str(events),
                     RETAINED_WORKER_PIDS=str(worker_pids_file),
                     RETAINED_WORKER_PYTHON=sys.executable,
                     RETAINED_WORKER_SCRIPT=str(worker_script))

    def settings(width=420, mode="windowed"):
        write(manifest, f'''schema_version = 1
[project]
language = "lua"
[window]
width = {width}
height = 240
title = "Retained watch"
mode = "{mode}"
resizable = true
''')

    def source(label, behavior="loop", resize=False, lua_mode=None, lua_title=None,
               worker_count=1):
        if behavior == "loop":
            body = '''local game = mv.process(function()
    while true do
        mv.draw_rect {x = 20, y = 20, width = 60, height = 60, color = BLUE}
        mv.frame()
    end
end)
game()'''
        elif behavior == "blocked":
            body = "while true do end"
        elif behavior == "initializer-error":
            body = 'error("retained initializer failure")'
        elif behavior == "tick-error":
            body = '''local game = mv.process(function()
    error("retained tick failure")
end)
game()'''
        else:
            body = ""
        placement = ""
        if resize:
            if os.name == "nt":
                # Windows native bounds include decorations. This still models
                # a user-adjusted window without assuming client/outer equality.
                placement = "mv.set_window_size(560, 340)\nmv.set_window_position(100, 130)"
            else:
                placement = "mv.set_window_size(600, 360)\nmv.set_window_position(100, 150)"
        descendant = ""
        if behavior in ("loop", "blocked") and os.name == "posix":
            descendant = (
                f'''local command = string.format('"%s" "%s" {label} >/dev/null 2>&1 &',
    os.getenv("RETAINED_WORKER_PYTHON"), os.getenv("RETAINED_WORKER_SCRIPT"))
os.execute(command)'''
            )
        elif behavior in ("loop", "blocked") and os.name == "nt":
            descendant = (
                f'''for index = 1, {worker_count} do
    local command = string.format('start /b "" "%s" "%s" {label} >NUL 2>&1',
    os.getenv("RETAINED_WORKER_PYTHON"), os.getenv("RETAINED_WORKER_SCRIPT"))
os.execute(command)'''
                + "\nend"
            )
        resources = ""
        if label in ("initial", "resized", "asset-replaced"):
            expected = "local red, blue = 255, 0"
            if label == "asset-replaced":
                expected += '''
local events = assert(io.open(os.getenv("RETAINED_EVENTS"), "r"))
if events:read("a"):find("asset-replaced", 1, true) then red, blue = 0, 255 end
events:close()'''
            resources = f'''local resources = mv.debug.stats().resources
assert(resources.window.textures == 0 and resources.window.fonts == 0)
assert(resources.audio == nil)
_G.watch_image = assert(mv.load_image("red.png"))
_G.watch_sound = assert(mv.load_sound("silence.wav"))
_G.watch_font = assert(mv.load_font {{path = "watch-font.ttf", size = 16}})
{expected}
local copy = mv.image_clone(_G.watch_image)
local pixel = mv.image_get_pixel(copy, 0, 0)
assert(pixel[1] == red and pixel[3] == blue)
local stats = mv.debug.stats().resources
assert(stats.window.textures >= 1 and stats.window.fonts >= 1)
assert(stats.audio.decoded_sound_samples >= 1)
mv.process(function()
    while true do
        mv.draw_image {{image = _G.watch_image, x = 20, y = 20}}
        mv.frame()
    end
end)()'''
        elif label in ("second", "asset-clean"):
            resources = '''local resources = mv.debug.stats().resources
assert(resources.window.textures == 0 and resources.window.fonts == 0)
assert(resources.audio == nil)'''
        option_fields = ["game_width = 240", "game_height = 120"]
        if lua_mode:
            option_fields.append(f'window_mode = "{lua_mode}"')
        if lua_title:
            option_fields.append(f'title = "{lua_title}"')
        start_options = f', {{{", ".join(option_fields)}}}' if option_fields else ""
        return f'''local mv = require("malvado")
assert(_G.retained_previous_generation == nil)
_G.retained_previous_generation = "{label}"
{descendant}
mv.start(function()
    {resources}
    {placement}
    local event = assert(io.open(os.getenv("RETAINED_EVENTS"), "a"))
    event:write("{label}\\n")
    event:close()
    {body}
end{start_options})
'''

    settings()
    fixtures = Path(__file__).resolve().parent / "fixtures"
    shutil.copyfile(fixtures / "silence.wav", project / "silence.wav")
    shutil.copyfile(fixtures / "fonts/AnonymousPro-Bold.ttf", project / "watch-font.ttf")

    def replace_pixel_asset(red, blue):
        def chunk(name, data):
            return (struct.pack(">I", len(data)) + name + data
                    + struct.pack(">I", zlib.crc32(name + data)))

        encoded = (b"\x89PNG\r\n\x1a\n"
                   + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
                   + chunk(b"IDAT", zlib.compress(bytes((0, red, 0, blue, 255))))
                   + chunk(b"IEND", b""))
        temporary = project / "red.tmp"
        temporary.write_bytes(encoded)
        os.replace(temporary, project / "red.png")

    replace_pixel_asset(255, 0)
    write(
        entry,
        source("initial", resize=True, worker_count=18 if os.name == "nt" else 1),
    )
    with output.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [cli, "run", "--watch", str(project)], cwd=work, env=watch_env,
            stdout=log, stderr=subprocess.STDOUT,
            **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
        )

    swift_probe = None
    if sys.platform == "darwin":
        compiler = shutil.which("swiftc")
        if compiler:
            swift_probe = work / "watch-window-probe"
            subprocess.run(
                [compiler, str(Path(__file__).parent / "fixtures" / "watch_window_probe.swift"),
                 "-o", str(swift_probe)],
                check=True, timeout=60, capture_output=True,
            )

    def windows_processes():
        import ctypes
        from ctypes import wintypes

        kernel = ctypes.windll.kernel32
        snapshot = kernel.CreateToolhelp32Snapshot(0x00000002, 0)
        if snapshot == wintypes.HANDLE(-1).value:
            raise ctypes.WinError()

        class ProcessEntry(ctypes.Structure):
            _fields_ = [
                ("size", wintypes.DWORD), ("usage", wintypes.DWORD),
                ("pid", wintypes.DWORD), ("heap", ctypes.c_size_t),
                ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
                ("parent", wintypes.DWORD), ("priority", wintypes.LONG),
                ("flags", wintypes.DWORD), ("path", wintypes.CHAR * 260),
            ]

        try:
            item = ProcessEntry()
            item.size = ctypes.sizeof(item)
            ok = kernel.Process32First(snapshot, ctypes.byref(item))
            rows = []
            while ok:
                rows.append((item.pid, item.parent))
                ok = kernel.Process32Next(snapshot, ctypes.byref(item))
            return rows
        finally:
            kernel.CloseHandle(snapshot)

    def process_rows():
        if os.name == "nt":
            return windows_processes()
        rows = subprocess.check_output(["ps", "-axo", "pid=,ppid="], text=True).splitlines()
        return [tuple(map(int, row.split())) for row in rows]

    def descendants(pid):
        rows = process_rows()
        result = set()
        pending = [pid]
        while pending:
            parent = pending.pop()
            for child, parent_id in rows:
                if parent_id == parent:
                    result.add(child)
                    pending.append(child)
        return result

    def host_pid():
        children = [child for child, parent in process_rows() if parent == process.pid]
        if len(children) != 1:
            raise RuntimeError(f"Expected one retained host, found {children}: {read_log()}")
        return children[0]

    def host_identity():
        deadline = time.monotonic() + 5
        while True:
            children = [child for child, parent in process_rows() if parent == process.pid]
            if len(children) == 1:
                pid = children[0]
                break
            if time.monotonic() >= deadline:
                raise RuntimeError(f"Expected one settled watch host, found {children}: {read_log()}")
            time.sleep(0.02)
        if os.name == "nt":
            # Windows process IDs can be reused between a full restart and its
            # replacement. The parent PID alone is not a generation identity.
            import ctypes
            from ctypes import wintypes

            kernel = ctypes.windll.kernel32
            handle = kernel.OpenProcess(0x1000, False, pid)
            if not handle:
                raise ctypes.WinError()
            try:
                created = wintypes.FILETIME()
                exited = wintypes.FILETIME()
                kernel_time = wintypes.FILETIME()
                user_time = wintypes.FILETIME()
                if not kernel.GetProcessTimes(handle, ctypes.byref(created), ctypes.byref(exited),
                                              ctypes.byref(kernel_time), ctypes.byref(user_time)):
                    raise ctypes.WinError()
                started = (created.dwHighDateTime << 32) | created.dwLowDateTime
            finally:
                kernel.CloseHandle(handle)
        else:
            started = subprocess.check_output(
                ["ps", "-o", "lstart=", "-p", str(pid)], text=True,
            ).strip()
        return pid, started

    def generation_workers(label, expected=1):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            if worker_pids_file.exists():
                workers = {
                    int(pid) for owner, pid in (
                        line.split() for line in worker_pids_file.read_text().splitlines()
                    ) if owner == label
                }
                if len(workers) >= expected:
                    return workers
            time.sleep(0.02)
        raise RuntimeError(
            f"Expected {expected} worker PIDs for generation {label!r}"
        )

    def live_process(pid):
        if os.name == "nt":
            return pid in {current for current, _ in process_rows()}
        try:
            state = subprocess.check_output(
                ["ps", "-o", "stat=", "-p", str(pid)], text=True,
            ).strip()
        except subprocess.CalledProcessError:
            return False
        return bool(state) and not state.startswith("Z")

    def native_window(pid, allow_absent=False):
        if sys.platform == "darwin" and swift_probe:
            # AppKit transitions can briefly show two same-title windows,
            # including a fading entry at the old bounds. Require a unique,
            # stable window; never choose one from an ambiguous observation.
            deadline = time.monotonic() + 3
            previous = None
            while True:
                rows = subprocess.check_output([swift_probe, str(pid)], text=True).splitlines()
                if not rows and allow_absent:
                    return None
                current = None
                if len(rows) == 1:
                    values = rows[0].split()
                    current = int(values[0]), tuple(map(float, values[1:5]))
                    if current == previous:
                        return current
                if time.monotonic() >= deadline:
                    raise RuntimeError(f"Expected one stable retained macOS window: {rows}")
                previous = current
                time.sleep(0.06)
        if os.name == "nt":
            import ctypes
            from ctypes import wintypes

            user = ctypes.windll.user32
            found = []

            @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
            def visit(window, _):
                owner = wintypes.DWORD()
                user.GetWindowThreadProcessId(window, ctypes.byref(owner))
                if owner.value == pid and user.IsWindowVisible(window):
                    rect = wintypes.RECT()
                    if user.GetWindowRect(window, ctypes.byref(rect)):
                        found.append((window, (rect.left, rect.top, rect.right, rect.bottom)))
                return True

            user.EnumWindows(visit, 0)
            if not found and allow_absent:
                return None
            if len(found) != 1:
                raise RuntimeError(f"Expected one retained Windows window: {found}")
            return found[0]
        if os.name == "posix" and shutil.which("xdotool") and shutil.which("xwininfo"):
            result = subprocess.run(
                ["xdotool", "search", "--onlyvisible", "--pid", str(pid)],
                text=True, capture_output=True,
            )
            if result.returncode == 1:
                return None
            if result.returncode != 0:
                raise RuntimeError(f"xdotool could not search for PID {pid}: {result.stderr}")
            rows = result.stdout.splitlines()
            if len(rows) == 1:
                details = subprocess.check_output(["xwininfo", "-id", rows[0]], text=True)
                geometry = []
                for line in details.splitlines():
                    for label in ("Absolute upper-left X:", "Absolute upper-left Y:", "Width:", "Height:"):
                        if label in line:
                            geometry.append(float(line.split()[-1]))
                return int(rows[0]), tuple(geometry)
            if len(rows) > 1:
                raise RuntimeError(f"Expected one retained X11 window for PID {pid}: {rows}")
        # Native identity is unavailable only on a graphical host without the
        # platform probe tools. PID and all behavioral checks still run.
        return None

    def read_log():
        return output.read_text(encoding="utf-8", errors="replace") if output.exists() else ""

    def wait_text(path, text, timeout=15):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists() and text in path.read_text(encoding="utf-8", errors="replace"):
                return
            if process.poll() is not None:
                raise RuntimeError(f"Retained watch exited before {text!r}: {read_log()}")
            time.sleep(0.04)
        raise RuntimeError(f"Timed out waiting for {text!r}: {read_log()}")

    def save(text):
        temporary = entry.with_suffix(".tmp")
        write(temporary, text)
        os.replace(temporary, entry)

    def same_window(before, after):
        if before is not None and after is not None and before[0] != after[0]:
            raise RuntimeError(f"Compatible edit replaced the native window: {before} -> {after}")

    def same_geometry(before, after, label):
        if before is not None and after is not None and before[1] != after[1]:
            raise RuntimeError(f"{label} changed native geometry: {before} -> {after}")

    def native_dimensions(window):
        if window is None:
            return None
        if os.name == "nt":
            x1, y1, x2, y2 = window[1]
            return x2 - x1, y2 - y1
        if sys.platform == "darwin" or (os.name == "posix" and shutil.which("xdotool")):
            return window[1][2], window[1][3]
        return None

    final_descendants = set()
    final_workers = set()
    try:
        wait_text(events, "initial\n")
        first_pid = host_pid()
        first_window = native_window(first_pid)
        first_descendants = descendants(first_pid)
        first_workers = generation_workers(
            "initial", 18 if os.name == "nt" else 1,
        )
        save(source("second"))
        wait_text(events, "second\n")
        second_pid = host_pid()
        second_window = native_window(second_pid)
        if second_pid != first_pid:
            raise RuntimeError("Compatible edit replaced the retained host")
        same_window(first_window, second_window)
        if first_window is not None and second_window is not None and first_window[1] != second_window[1]:
            raise RuntimeError(f"Unchanged authored size lost user geometry: {first_window} -> {second_window}")
        live_pids = {pid for pid, _ in process_rows()}
        survivors = (first_descendants - descendants(second_pid)) & live_pids
        if survivors:
            raise RuntimeError(f"Old-generation descendants survived retention: {survivors}")
        if any(live_process(pid) for pid in first_workers):
            raise RuntimeError(f"Old-generation worker PIDs survived retention: {first_workers}")

        settings(480)
        if sys.platform.startswith("linux") and second_window is not None:
            subprocess.run(
                ["xdotool", "windowminimize", str(second_window[0])], check=True, timeout=3,
            )
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline and native_window(second_pid) is not None:
                time.sleep(0.03)
            if native_window(second_pid) is not None:
                raise RuntimeError("Window manager did not minimize the window before resizing")
        save(source("resized"))
        wait_text(events, "resized\n")
        third_window = native_window(host_pid())
        same_window(second_window, third_window)
        if third_window is not None and second_window is not None and third_window[1] == second_window[1]:
            raise RuntimeError("Changed authored dimensions did not resize the retained window")
        # Activate the asset-driven generation, then change only the watched
        # image. The same script checks the new pixels against the new bytes.
        save(source("asset-replaced"))
        wait_text(events, "asset-replaced\n")
        replace_pixel_asset(0, 255)
        wait_text(events, "asset-replaced\nasset-replaced\n")
        same_window(third_window, native_window(host_pid()))
        if host_pid() != first_pid:
            raise RuntimeError("Asset-only edit replaced the retained host")
        save(source("asset-clean"))
        wait_text(events, "asset-clean\n")

        save(source("initializer-failure", behavior="initializer-error"))
        wait_text(events, "initializer-failure\n")
        wait_text(output, "retained initializer failure")
        failed_window = native_window(host_pid())
        same_window(third_window, failed_window)
        if sys.platform == "darwin" and swift_probe and failed_window is None:
            raise RuntimeError("Initializer failure did not leave its neutral native window open")
        save(source("recovered-from-initializer"))
        wait_text(events, "recovered-from-initializer\n")
        recovered_pid = host_pid()
        if recovered_pid != first_pid:
            raise RuntimeError("Initializer failure replaced the retained host")
        same_window(failed_window, native_window(recovered_pid))

        save(source("tick-failure", behavior="tick-error"))
        wait_text(events, "tick-failure\n")
        wait_text(output, "retained tick failure")
        tick_failed_window = native_window(host_pid())
        same_window(failed_window, tick_failed_window)
        if sys.platform == "darwin" and swift_probe and tick_failed_window is None:
            raise RuntimeError("Tick failure did not leave its neutral native window open")
        if os.name == "nt" and tick_failed_window is not None:
            neutral_pid = host_pid()
            if neutral_pid != first_pid:
                raise RuntimeError("Neutral-window identity changed before WM_CLOSE")
            neutral_window = native_window(neutral_pid)
            if neutral_window is None or neutral_window[0] != tick_failed_window[0]:
                raise RuntimeError(
                    f"Neutral window identity changed before WM_CLOSE: "
                    f"{tick_failed_window} -> {neutral_window}"
                )
            import ctypes
            from ctypes import wintypes

            user = ctypes.windll.user32
            if not user.PostMessageW(
                wintypes.HWND(neutral_window[0]), 0x0010, 0, 0,
            ):
                raise ctypes.WinError()
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                if native_window(host_pid(), allow_absent=True) is None:
                    break
                time.sleep(0.03)
            else:
                raise RuntimeError("Neutral retained window did not close on WM_CLOSE")
            if host_pid() != first_pid or process.poll() is not None:
                raise RuntimeError("Closing the neutral window also stopped the watcher")
        save(source("recovered-from-tick"))
        wait_text(events, "recovered-from-tick\n")
        recovered_host_pid = host_pid()
        if recovered_host_pid != first_pid:
            raise RuntimeError("Tick failure replaced the retained host")
        recovered_window = native_window(first_pid)
        if os.name == "nt" and tick_failed_window is not None:
            if recovered_window is None:
                raise RuntimeError("A later save did not create a visible replacement window")
            if recovered_window[0] == tick_failed_window[0]:
                raise RuntimeError("A later save reused the destroyed neutral HWND")
        else:
            same_window(tick_failed_window, recovered_window)

        save(source("blocked", behavior="blocked"))
        wait_text(events, "blocked\n")
        blocked_pid = host_pid()
        blocked_workers = generation_workers("blocked")
        save(source("after-blocked"))
        wait_text(events, "after-blocked\n", timeout=20)
        replacement_pid = host_pid()
        if replacement_pid == blocked_pid:
            raise RuntimeError("Blocked generation did not use a full host restart")
        if "Retained-window retirement timed out or failed" not in read_log():
            raise RuntimeError("Blocked fallback was not reported")
        if any(live_process(pid) for pid in blocked_workers):
            raise RuntimeError(f"Blocked-generation worker survived fallback: {blocked_workers}")

        save(source("natural", behavior="natural"))
        wait_text(events, "natural\n")
        wait_text(output, "Game generation exited normally")
        if host_pid() != replacement_pid:
            raise RuntimeError("Natural completion killed the idle retained host")
        save(source("after-natural"))
        wait_text(events, "after-natural\n")
        if host_pid() != replacement_pid:
            raise RuntimeError("Natural completion did not reuse the idle host")
        replacement_identity = host_identity()
        default_mode_window = native_window(replacement_pid)
        save(source("lua-window-geometry", resize=True))
        wait_text(events, "lua-window-geometry\n")
        retained_mode_window = native_window(replacement_pid)
        same_window(default_mode_window, retained_mode_window)
        if (
            default_mode_window is not None
            and retained_mode_window is not None
            and native_dimensions(default_mode_window) == native_dimensions(retained_mode_window)
        ):
            raise RuntimeError("The Lua fixture did not establish nondefault windowed geometry")

        save(source("lua-full-mode", lua_mode="fullscreen"))
        wait_text(events, "lua-full-mode\n")
        if host_pid() != replacement_pid:
            raise RuntimeError("Lua-authored fullscreen replaced the retained host")
        same_window(retained_mode_window, native_window(replacement_pid))
        if events.read_text(encoding="utf-8").count("lua-full-mode\n") != 1:
            raise RuntimeError("Lua-authored fullscreen executed the generation twice")
        if sys.platform.startswith("linux") and shutil.which("xdotool"):
            fullscreen_window = native_window(replacement_pid)
            if fullscreen_window is None:
                raise RuntimeError("Fullscreen window was not visible before iconifying it")
            subprocess.run(
                ["xdotool", "windowminimize", str(fullscreen_window[0])],
                check=True, timeout=3,
            )
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline and native_window(replacement_pid) is not None:
                time.sleep(0.03)
            if native_window(replacement_pid) is not None:
                raise RuntimeError("Window manager did not iconify the fullscreen window")
            save(source("lua-full-mode-iconified", lua_mode="fullscreen"))
            wait_text(events, "lua-full-mode-iconified\n")
            if host_pid() != replacement_pid or native_window(replacement_pid) is not None:
                raise RuntimeError("An unchanged fullscreen save disturbed its iconified window")
            subprocess.run(
                ["xdotool", "windowactivate", "--sync", str(fullscreen_window[0])],
                check=True, timeout=3,
            )
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline and native_window(replacement_pid) is None:
                time.sleep(0.03)
            restored_fullscreen_window = native_window(replacement_pid)
            if restored_fullscreen_window is None:
                raise RuntimeError("Window manager did not deiconify the fullscreen window")
            same_window(fullscreen_window, restored_fullscreen_window)
        save(source("lua-windowed-mode", lua_mode="windowed"))
        wait_text(events, "lua-windowed-mode\n")
        if host_pid() != replacement_pid:
            raise RuntimeError("Lua-authored windowed mode replaced the retained host")
        windowed_mode_window = native_window(replacement_pid)
        same_window(retained_mode_window, windowed_mode_window)
        same_geometry(retained_mode_window, windowed_mode_window, "Fullscreen-to-windowed restore")
        settings(520)
        save(source("lua-windowed-authored-resize"))
        wait_text(events, "lua-windowed-authored-resize\n")
        resized_mode_window = native_window(replacement_pid)
        same_window(retained_mode_window, resized_mode_window)
        if (
            windowed_mode_window is not None
            and resized_mode_window is not None
            and native_dimensions(windowed_mode_window) == native_dimensions(resized_mode_window)
        ):
            raise RuntimeError("Changed authored size was not applied after windowed restore")
        settings(480)
        for label, title in (
            ("lua-borderless", None),
            ("lua-borderless-retitled", "Retitled borderless"),
        ):
            save(source(label, lua_mode="borderless", lua_title=title))
            wait_text(events, f"{label}\n")
            if host_pid() != replacement_pid:
                raise RuntimeError(f"Lua-authored borderless mode replaced the host for {label}")
            same_window(retained_mode_window, native_window(replacement_pid))
            if events.read_text(encoding="utf-8").count(f"{label}\n") != 1:
                raise RuntimeError(f"Lua-authored borderless generation {label} ran more than once")
        for label in ("lua-full-mode", "lua-borderless", "lua-borderless-retitled"):
            if events.read_text(encoding="utf-8").count(f"{label}\n") != 1:
                raise RuntimeError(f"Lua-authored mode generation {label} ran more than once")

        settings(480, "fullscreen")
        # macOS `ps lstart` has one-second resolution. Keep this identity check
        # distinct even if the kernel immediately reuses the host PID.
        time.sleep(1.1)
        save(source("full-mode"))
        wait_text(events, "full-mode\n")
        full_mode_pid = host_pid()
        if host_identity() == replacement_identity:
            raise RuntimeError(f"Incompatible window mode retained the old host: {read_log()}")
        if events.read_text(encoding="utf-8").count("full-mode\n") != 1:
            raise RuntimeError("Full-restart fallback executed the Lua generation twice")
        if "Window mode is incompatible with retention" not in read_log():
            raise RuntimeError("Incompatible full restart was not reported")
        settings()
        save(source("windowed-again"))
        wait_text(events, "windowed-again\n")
        windowed_pid = host_pid()
        if windowed_pid == full_mode_pid:
            raise RuntimeError("Returning to windowed mode did not create a retained host")

        # A crashed host cannot acknowledge teardown. The existing watcher must
        # reap it, remain alive and accept a later edit with a fresh host.
        if os.name == "nt":
            import ctypes

            kernel = ctypes.windll.kernel32
            handle = kernel.OpenProcess(1, False, windowed_pid)
            if not handle:
                raise ctypes.WinError()
            try:
                if not kernel.TerminateProcess(handle, 1):
                    raise ctypes.WinError()
            finally:
                kernel.CloseHandle(handle)
        else:
            os.kill(windowed_pid, signal.SIGKILL)
        wait_text(output, "Game process exited with an error")
        save(source("after-crash"))
        wait_text(events, "after-crash\n")
        if host_pid() == windowed_pid:
            raise RuntimeError("Crashed host was reused")
        final_workers = generation_workers("after-crash")
        final_descendants = descendants(host_pid())
    finally:
        if process.poll() is None:
            process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGINT)
            try:
                process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
        if process.returncode != 0:
            raise RuntimeError(f"Retained graphical watch did not stop cleanly: {read_log()}")
        live_pids = {pid for pid, _ in process_rows()}
        if final_descendants & live_pids:
            raise RuntimeError("A retained game descendant survived watcher interruption")
        if any(live_process(pid) for pid in final_workers):
            raise RuntimeError(f"A retained worker survived watcher interruption: {final_workers}")

    loose_root = work / "explicit loose script"
    loose_root.mkdir()
    loose_script = loose_root / "nivel café.lua"
    loose_events = work / "explicit retained events"
    loose_log = work / "explicit retained watch.log"

    def loose_source(label):
        return f'''local mv = require("malvado")
assert(_G.explicit_previous_generation == nil)
_G.explicit_previous_generation = "{label}"
local expected = {{"two words", "", "--", "--watch-host=literal", "café 🐈"}}
local actual = mv.game_args()
assert(#actual == #expected)
for index, value in ipairs(expected) do assert(actual[index] == value) end
local function mark()
    local event = assert(io.open(os.getenv("RETAINED_EVENTS"), "a"))
    event:write("{label}\\n")
    event:close()
end
local game = mv.process(function()
    mv.frame()
    mark()
    while true do mv.frame() end
end)
mv.start(function() game() end)
'''

    write(loose_script, loose_source("loose-one"))
    loose_env = dict(env, RETAINED_EVENTS=str(loose_events))
    with loose_log.open("w", encoding="utf-8") as log:
        loose_process = subprocess.Popen(
            [cli, "run", "--watch", str(loose_script), "--",
             "two words", "", "--", "--watch-host=literal", "café 🐈"],
            cwd=work, env=loose_env, stdout=log, stderr=subprocess.STDOUT,
            **({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}),
        )

    def loose_host_pid():
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            children = [child for child, parent in process_rows() if parent == loose_process.pid]
            if len(children) == 1:
                return children[0]
            if loose_process.poll() is not None:
                break
            time.sleep(0.02)
        raise RuntimeError(
            f"Expected one explicit-script watch host: "
            f"{loose_log.read_text(encoding='utf-8', errors='replace')}"
        )

    def wait_loose(label):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if loose_events.exists() and f"{label}\n" in loose_events.read_text(encoding="utf-8"):
                return
            if loose_process.poll() is not None:
                break
            time.sleep(0.03)
        raise RuntimeError(
            f"Explicit-script watch did not run {label}: "
            f"{loose_log.read_text(encoding='utf-8', errors='replace')}"
        )

    def wait_loose_window(pid):
        deadline = time.monotonic() + 5
        x11_probe = (
            os.name == "posix"
            and shutil.which("xdotool")
            and shutil.which("xwininfo")
        )
        while time.monotonic() < deadline:
            try:
                window = native_window(pid)
            except RuntimeError as error:
                if "Expected one retained macOS window: []" not in str(error):
                    raise
                window = None
            if window is not None or not (
                (sys.platform == "darwin" and swift_probe) or x11_probe
            ):
                return window
            time.sleep(0.03)
        raise RuntimeError("Explicit-script retained window did not appear")

    try:
        wait_loose("loose-one")
        loose_pid = loose_host_pid()
        loose_window = wait_loose_window(loose_pid)
        save_loose = loose_script.with_suffix(".tmp")
        write(save_loose, loose_source("loose-two"))
        os.replace(save_loose, loose_script)
        wait_loose("loose-two")
        if loose_host_pid() != loose_pid:
            raise RuntimeError(
                "Explicit Unicode script restart replaced the retained host: "
                + loose_log.read_text(encoding="utf-8", errors="replace")
            )
        same_window(loose_window, wait_loose_window(loose_pid))
        if loose_events.read_text(encoding="utf-8").count("loose-two\n") != 1:
            raise RuntimeError("Explicit-script generation ran more than once")
    finally:
        if loose_process.poll() is None:
            loose_process.send_signal(
                signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGINT
            )
            try:
                loose_process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                loose_process.kill()
                loose_process.wait(timeout=5)
        if loose_process.returncode != 0:
            raise RuntimeError(
                f"Explicit-script watch did not stop cleanly: "
                f"{loose_log.read_text(encoding='utf-8', errors='replace')}"
            )

    if (
        sys.platform.startswith("linux")
        and shutil.which("xdotool")
        and shutil.which("xwininfo")
    ):
        import socket

        late_root = work / "real host late retirement"
        late_root.mkdir()
        late_script = late_root / "main.lua"
        late_events = late_root / "events"
        late_log = late_root / "host.log"
        write(late_script, '''local mv = require("malvado")
local function mark()
    local event = assert(io.open(os.getenv("LATE_HOST_EVENTS"), "a"))
    event:write("started\\n")
    event:close()
end
local game = mv.process(function()
    mv.frame()
    mark()
    while true do mv.frame() end
end)
mv.start(function()
    mv.set_window_size(440, 260)
    game()
end)
''')
        request_parent, request_host = socket.socketpair()
        reply_parent, reply_host = socket.socketpair()
        host_env = dict(
            env,
            LATE_HOST_EVENTS=str(late_events),
            MALVADO_INTERNAL_WATCH_CHANNEL=(
                f"{request_host.fileno()},{reply_host.fileno()}"
            ),
        )
        with late_log.open("w", encoding="utf-8") as log:
            host = subprocess.Popen(
                [str(runner), str(late_script)],
                cwd=late_root,
                env=host_env,
                pass_fds=(request_host.fileno(), reply_host.fileno()),
                process_group=0,
                stdout=log,
                stderr=subprocess.STDOUT,
            )
        request_host.close()
        reply_host.close()

        def receive(channel, length, timeout=5):
            deadline = time.monotonic() + timeout
            data = bytearray()
            while len(data) < length:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise RuntimeError(f"Timed out reading real-host IPC: {late_log.read_text()}")
                channel.settimeout(remaining)
                chunk = channel.recv(length - len(data))
                if not chunk:
                    raise RuntimeError(f"Real watch host disconnected: {late_log.read_text()}")
                data.extend(chunk)
            return bytes(data)

        def visible_window():
            result = subprocess.run(
                ["xdotool", "search", "--onlyvisible", "--pid", str(host.pid)],
                text=True, capture_output=True,
            )
            if result.returncode == 1:
                return None
            if result.returncode != 0:
                raise RuntimeError(f"xdotool failed: {result.stderr}")
            rows = result.stdout.splitlines()
            if len(rows) > 1:
                raise RuntimeError(f"Real watch host has multiple visible windows: {rows}")
            return int(rows[0]) if rows else None

        def wait_for_window(expected, timeout=5):
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                window = visible_window()
                if (window is not None) == expected:
                    return window
                if host.poll() is not None:
                    break
                time.sleep(0.03)
            raise RuntimeError(
                f"Real watch host window visibility did not become {expected}: "
                f"{late_log.read_text(encoding='utf-8', errors='replace')}"
            )

        def wait_for_event(count):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                if (
                    late_events.exists()
                    and late_events.read_text(encoding="utf-8").count("started\n") >= count
                ):
                    return
                if host.poll() is not None:
                    break
                time.sleep(0.03)
            raise RuntimeError(
                f"Real watch host did not start generation {count}: "
                f"{late_log.read_text(encoding='utf-8', errors='replace')}"
            )

        def send_wm_delete(window_id):
            import ctypes
            import ctypes.util

            class ClientMessageData(ctypes.Union):
                _fields_ = [
                    ("b", ctypes.c_char * 20),
                    ("s", ctypes.c_short * 10),
                    ("l", ctypes.c_long * 5),
                ]

            class ClientMessage(ctypes.Structure):
                _fields_ = [
                    ("type", ctypes.c_int),
                    ("serial", ctypes.c_ulong),
                    ("send_event", ctypes.c_int),
                    ("display", ctypes.c_void_p),
                    ("window", ctypes.c_ulong),
                    ("message_type", ctypes.c_ulong),
                    ("format", ctypes.c_int),
                    ("data", ClientMessageData),
                ]

            class XEvent(ctypes.Union):
                _fields_ = [
                    ("xclient", ClientMessage),
                    ("pad", ctypes.c_long * 24),
                ]

            library = ctypes.util.find_library("X11")
            if not library:
                raise RuntimeError("Cannot locate the system X11 library")
            x11 = ctypes.CDLL(library)
            x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
            x11.XOpenDisplay.restype = ctypes.c_void_p
            x11.XInternAtom.argtypes = [
                ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int,
            ]
            x11.XInternAtom.restype = ctypes.c_ulong
            x11.XSendEvent.argtypes = [
                ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long,
                ctypes.POINTER(XEvent),
            ]
            x11.XSendEvent.restype = ctypes.c_int
            x11.XFlush.argtypes = [ctypes.c_void_p]
            x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
            display = x11.XOpenDisplay(None)
            if not display:
                raise RuntimeError("Cannot open the active X11 display")
            try:
                protocols = x11.XInternAtom(display, b"WM_PROTOCOLS", 0)
                delete = x11.XInternAtom(display, b"WM_DELETE_WINDOW", 0)
                event = XEvent()
                event.xclient.type = 33  # ClientMessage
                event.xclient.send_event = 1
                event.xclient.display = display
                event.xclient.window = window_id
                event.xclient.message_type = protocols
                event.xclient.format = 32
                event.xclient.data.l[0] = delete
                event.xclient.data.l[1] = 0  # CurrentTime
                if not x11.XSendEvent(display, window_id, 0, 0, ctypes.byref(event)):
                    raise RuntimeError("Cannot send WM_DELETE_WINDOW to the retained host")
                x11.XFlush(display)
            finally:
                x11.XCloseDisplay(display)

        host_sheltered = False
        try:
            if receive(reply_parent, 1) != b"H":
                raise RuntimeError("Real watch host did not send H")
            request_parent.sendall(b"A")
            wait_for_event(1)
            window_id = wait_for_window(True)
            request_parent.sendall(b"R")
            if receive(reply_parent, 1) != b"R":
                raise RuntimeError("Real watch host did not acknowledge retirement")
            retired = receive(reply_parent, 3)
            host_sheltered = True
            if retired[0] != ord("C") or retired[2] != 1:
                raise RuntimeError(f"Real watch host did not retain its window: {retired!r}")

            # Model a retirement byte that was already in flight when C won the
            # supervisor race. No S is sent during this interval.
            request_parent.sendall(b"R")
            time.sleep(0.15)
            send_wm_delete(window_id)
            wait_for_window(False, timeout=2)

            argument = os.fsencode(late_script)
            request_parent.sendall(b"S" + (1).to_bytes(4, "little")
                                   + len(argument).to_bytes(4, "little") + argument)
            if receive(reply_parent, 1) != b"B":
                raise RuntimeError("Real watch host did not become ready after the deferred S")
            host_sheltered = False
            request_parent.sendall(b"G")
            wait_for_event(2)
            wait_for_window(True)
        finally:
            request_parent.close()
            reply_parent.close()
            if host.poll() is None:
                if host_sheltered:
                    host.terminate()
                else:
                    try:
                        os.killpg(host.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        host.terminate()
                try:
                    host.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    if host_sheltered:
                        host.kill()
                    else:
                        try:
                            os.killpg(host.pid, signal.SIGKILL)
                        except ProcessLookupError:
                            host.kill()
                    host.wait(timeout=5)


def check_native_projects(args, sdk, cli, work, env):
    project = work / "Managed C"
    run(cli, "new", "--lang", "c", project, cwd=work, env=env)
    run(cli, "new", "--lang", "c", project, cwd=work, env=env, code=1)
    templates = Path(__file__).resolve().parents[1] / "tools" / "cli" / "templates"
    for name in ("main.c", "CMakeLists.txt"):
        if (project / name).read_text(encoding="utf-8") != (templates / (name + ".in")).read_text(encoding="utf-8"):
            raise RuntimeError(f"The C template differs for {name}")
    write(project / "malvado.toml", '''schema_version = 1
[project]
name = "Managed café 🐈"
version = "2 beta"
id = "org.example.cafe"
''')

    write(project / "CMakeLists.txt", """
cmake_minimum_required(VERSION 3.20)
project(game C)
find_package(Malvado CONFIG REQUIRED COMPONENTS core)
add_executable(game main.c)
target_link_libraries(game PRIVATE Malvado::core)
add_custom_target(unrelated ALL COMMAND "${CMAKE_COMMAND}" -E false)
""")
    write(project / "main.c", """
#include <malvado/malvado.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    MvContext *context = mv_context_create(60, 5);
    if (!context) return 2;
    MvGameInfo info = {0};
    if (mv_game_info(context, &info) != MV_OK) return 5;
    if (getenv("EXPECT_NATIVE_INFO")) {
        if (!info.name || strcmp(info.name, "Managed café 🐈") ||
            !info.version || strcmp(info.version, "2 beta") ||
            !info.id || strcmp(info.id, "org.example.cafe")) return 6;
    } else if (info.name || info.version || info.id) return 7;
    char path[4096];
    int result = mv_resolve_asset_path(context, "asset.txt", path, sizeof(path), NULL);
    mv_context_destroy(context);
    const char *root = getenv("MALVADO_GAME_DIR");
    const char *auto_install = getenv("RUSTUP_AUTO_INSTALL");
    if (result != MV_OK || !root || !*root || !auto_install || strcmp(auto_install, "0")) return 3;
    FILE *asset = fopen("asset.txt", "rb");
    if (!asset) return 4;
    fclose(asset);
    puts("native game ran");
    return 29;
}
""")
    write(project / "asset.txt", "project asset")
    tools = dict(env, PATH=os.environ["PATH"])
    suffix = ".exe" if os.name == "nt" else ""
    marker = project / ".malvado" / "build" / ".malvado-owner"
    marker.parent.mkdir(parents=True)
    sentinel = marker.parent / "unmanaged.txt"
    write(sentinel, "keep")
    result = run(cli, "build", project, cwd=work, env=tools, code=1)
    if "not managed" not in result.stderr or sentinel.read_text() != "keep":
        raise RuntimeError("An unmanaged build was accepted or modified")
    sentinel.unlink()
    marker.parent.rmdir()
    if os.name == "posix":
        foreign = work / "Foreign build"
        foreign.mkdir()
        marker.parent.symlink_to(foreign, target_is_directory=True)
        result = run(cli, "build", project, cwd=work, env=tools, code=1)
        if "not a link or file" not in result.stderr or list(foreign.iterdir()):
            raise RuntimeError("A linked build directory was modified")
        marker.parent.unlink()
        launcher = sdk / args.libexecdir / "malvado" / "malvado-native-game"
        mode = launcher.stat().st_mode
        launcher.chmod(mode & ~0o111)
        try:
            result = run(cli, "build", project, cwd=work, env=tools, code=1)
            if "installed graphical SDK" not in result.stderr or marker.parent.exists():
                raise RuntimeError("A non-executable SDK launcher was accepted")
        finally:
            launcher.chmod(mode)

    package = sdk / args.libdir / "cmake" / "Malvado" / "MalvadoConfig.cmake"
    saved_package = package.with_suffix(".saved")
    package.rename(saved_package)
    try:
        result = run(cli, "build", project, cwd=work, env=tools, code=1)
        if "MalvadoConfig.cmake is missing" not in result.stderr or marker.parent.exists():
            raise RuntimeError("The CLI accepted an SDK without its CMake package")
    finally:
        saved_package.rename(package)

    if os.name == "posix":
        result = run(cli, "build", project, cwd=work, env=env, code=1)
        if "Cannot launch cmake" not in result.stderr:
            raise RuntimeError("The CLI did not detect missing CMake")
    if not marker.exists():
        marker.parent.mkdir(parents=True)
        marker.write_bytes(b"malvado-c-build-v1\n")
    if marker.read_bytes() != b"malvado-c-build-v1\n":
        raise RuntimeError("The managed C marker differs from the C CLI format")
    output = run(cli, "check", project, cwd=work, env=tools, timeout=90)
    executable = marker.parent / f"game{suffix}"
    if "native game ran" in output.stdout or not executable.is_file():
        raise RuntimeError("C check did not compile without running")
    run(cli, "build", cwd=project, env=tools, timeout=90)
    output = run(cli, "run", project, cwd=work,
                 env=dict(tools, EXPECT_NATIVE_INFO="1"), code=29, timeout=90)
    if "native game ran" not in output.stdout:
        raise RuntimeError("The native game did not execute")
    manifest_path = project / "malvado.toml"
    saved_manifest = manifest_path.with_suffix(".saved")
    manifest_path.rename(saved_manifest)
    try:
        run(cli, "run", project, cwd=work,
            env=dict(tools, MALVADO_PROJECT_INFO="v1;n=7374616c65"), code=29)
    finally:
        saved_manifest.rename(manifest_path)
    result = run(cli, "run", "--log-level", "info", "--headless", project,
                 cwd=work, env=tools, code=2)
    if ("mv_diagnostic_set_level(context, level)" not in result.stderr or
            "MALVADO_LOG_LEVEL only configures the graphics backend logger" not in result.stderr):
        raise RuntimeError("C runner did not reject log-level overrides before headless validation")
    run(cli, "run", "--headless", project, cwd=work, env=tools, code=2)

    marker.write_bytes(b"wrong marker\n")
    output = run(cli, "build", project, cwd=work, env=tools, code=1)
    if "Invalid Malvado build marker" not in output.stderr:
        raise RuntimeError("The CLI accepted a mismatched build marker")
    marker.write_bytes(b"malvado-c-build-v1\n")
    source = project / "main.c"
    write(source, "#error invalid C source")
    # Ensure generators with second-resolution dependency checks rebuild this file.
    mtime = max(source.stat().st_mtime_ns, executable.stat().st_mtime_ns) + 1_000_000_000
    os.utime(source, ns=(mtime, mtime))
    output = run(cli, "run", project, cwd=work, env=tools, code=1, timeout=90)
    if "invalid C source" not in output.stdout + output.stderr or "native game ran" in output.stdout:
        raise RuntimeError("The CLI did not report the failed build without running the old game")


def check_sdk(args, work):
    staged = work / "stage"
    subprocess.run(
        [args.cmake, "--install", args.build, "--config", args.config, "--prefix", staged],
        check=True, timeout=60,
    )
    sdk = staged.rename(work / "SDK déplacé")
    suffix = ".exe" if os.name == "nt" else ""
    cli = sdk / args.bindir / f"malvado{suffix}"
    if (cli.parent / "malvado-build-info.txt").exists():
        raise RuntimeError("The SDK packaged a build-tree marker")
    runner = sdk / args.libexecdir / "malvado" / f"malvado-run{suffix}"
    metadata = sdk / args.datadir / "malvado" / "malvado-sdk-info.txt"

    env = dict(os.environ, PATH="", MALVADO_INSTALLED_CLI_TEST="inherited")
    if args.asset_reload_only:
        if not args.graphics:
            raise RuntimeError("The live image reload fixture requires --graphics")
        if os.name == "nt" and "MALVADO_MESA_DIR" in os.environ:
            sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
            from windows_graphics import deploy

            deploy(runner.parent)
            # Match the Windows SDK graphics tests: keep system DLLs available
            # without exposing authoring tools, and select the Mesa CPU driver.
            env["PATH"] = str(Path(os.environ["SystemRoot"]) / "System32")
            env["GALLIUM_DRIVER"] = "llvmpipe"
        check_graphical_asset_reload(cli, work, env, args.fpg_fixture)
        return
    project = check_scaffolding(args, work, sdk, cli, env)
    if not args.graphics:
        check_diagnostics(args, sdk, cli, work, env)
        check_fpg(args, cli, work, env)
        check_android_export(args, cli, work, env)
    run(cli, "check", project / "main.lua", cwd=work, env=env)
    write(project / "main.lua", 'return {init = function() print("declarative entry") end}')
    run(cli, "run", "--headless", project, cwd=work, env=env)
    check_manifest(args, cli, work, env)
    check_log_levels(cli, project, work, env)
    check_debug_layer_mapping(cli, work, env)
    check_watch_settings(cli, work, env)
    check_watch_game_info(cli, work, env)

    # Verify the installed CLI applies native-preset and layer overrides after startup options.
    for flags, expected in (
        (("--debug",), "fps=true,stats=true,colliders=true,world=true"),
        (("--debug=fps,colliders",), "fps=true,stats=false,colliders=true,world=false"),
        (("--no-debug",), "fps=false,stats=false,colliders=false,world=false"),
    ):
        write(project / "main.lua", f"""
return {{debug = false, init = function()
    local c = require("malvado").debug.config()
    assert(c.fps == {str("fps=true" in expected).lower()})
    assert(c.stats == {str("stats=true" in expected).lower()})
    assert(c.colliders == {str("colliders=true" in expected).lower()})
    assert(c.world == {str("world=true" in expected).lower()})
end}}
""")
        run(cli, "run", "--headless", *flags, project, cwd=work, env=env)
    for flags in (("--debug", "--no-debug"), ("--debug=fps,fps",), ("--debug=FPS",)):
        run(cli, "run", "--headless", *flags, project, cwd=work, env=env, code=2)


    write(project / "local_module.lua", 'return "from the script directory"')
    write(work / "caller.txt", "caller")
    write(project / "caller.txt", "project")
    write(project / "main.lua", """
assert(require("local_module") == "from the script directory")
assert(os.getenv("MALVADO_INSTALLED_CLI_TEST") == "inherited")
local f = assert(io.open("caller.txt"))
print(f:read("a"))
f:close()
local mv = require("malvado")
mv.start(function() end)
""")
    cases = (
        (work, ("Jeu café/main.lua",), "caller"),
        (work, ("Jeu café",), "project"),
        (project, (), "project"),
    )
    for cwd, paths, expected in cases:
        output = run(cli, "run", "--headless", *paths, cwd=cwd, env=env)
        if output.stdout.strip() != expected:
            raise RuntimeError(f"Unexpected Lua working directory: {output.stdout}")

    script = project / "check me.lua"
    write(script, 'assert(io.open("executed", "w")):close()\nos.exit(37)')
    run(cli, "check", script, cwd=work, env=env)
    if (work / "executed").exists():
        raise RuntimeError("Syntax checking executed a Lua script")
    marker = cli.parent / "malvado-build-info.txt"
    write(marker, "version=wrong\n")
    run(cli, "check", script, cwd=work, env=env)
    marker.unlink()
    run(cli, "run", "--headless", script, cwd=work, env=env, code=37)
    result = run(runner, "--sdk-version", "wrong", "--check-lua", script, cwd=work, env=env, code=1)
    if "Incompatible Lua runner" not in result.stderr:
        raise RuntimeError("The native companion accepted a mismatched CLI version")
    write(script, "function invalid(")
    run(cli, "check", script, cwd=work, env=env, code=1)
    run(cli, "check", project, script, cwd=work, env=env, code=2)
    write(script, "for i = 1, 3 do i = i + 1 end")
    for command in (("check",), ("run", "--headless")):
        result = run(cli, *command, script, cwd=work, env=env, code=1)
        if "attempt to assign to const variable 'i'" not in result.stderr:
            raise RuntimeError(f"A loop variable assignment was not reported: {result.stderr}")
    # Header of a chunk compiled by Lua 5.4.
    script.write_bytes(b"\x1bLua\x54\x00\x19\x93\r\n\x1a\n")
    result = run(cli, "run", "--headless", script, cwd=work, env=env, code=1)
    if "version mismatch" not in result.stderr:
        raise RuntimeError(f"Lua 5.4 bytecode was not rejected: {result.stderr}")

    original = metadata.read_bytes()
    write(metadata, "version=wrong\n")
    result = run(cli, "check", script, cwd=work, env=env, code=1)
    if "Incompatible SDK metadata" not in result.stderr:
        raise RuntimeError(result.stderr)
    metadata.unlink()
    result = run(cli, "check", script, cwd=work, env=env, code=1)
    if "Cannot read" not in result.stderr:
        raise RuntimeError(result.stderr)
    metadata.write_bytes(original)
    other_path = work / "unrelated tools"
    other_path.mkdir()
    runner.rename(other_path / runner.name)
    write(script, "return true")
    result = run(cli, "check", script, cwd=work, env=dict(env, PATH=str(other_path)), code=1)
    if "Cannot launch" not in result.stderr:
        raise RuntimeError(result.stderr)
    (other_path / runner.name).rename(runner)

    check_directory_commands(args, cli, project, work, env)
    check_run_arguments(cli, work, env)
    check_game_info(cli, work, env)
    if args.native_projects and not args.graphics:
        check_native_projects(args, sdk, cli, work, env)
        rust_work = work / "Cargo projects"
        rust_work.mkdir()
        game = rust_cli.creation(cli, rust_work, visual=False)
        rust_cli.commands(cli, rust_work, game)
        rust_cli.exports(cli, rust_work, game)
        check_desktop_exports(args, cli, work, env)
    elif not args.native_projects:
        rust_project = work / "Unavailable Rust project"
        run(cli, "new", "--lang", "rust", rust_project, cwd=work, env=env, code=1)
        if rust_project.exists():
            raise RuntimeError("The headless SDK scaffolded a managed Rust project")
        run(cli, "export", cwd=project, env=env, code=1)
        if (project / "dist").exists():
            raise RuntimeError("The headless SDK created a desktop export")
    if os.name == "posix":
        check_interruption(cli, project, env)
    elif os.name == "nt":
        check_windows_interruption(cli, project, env)
    check_watch(cli, work, env)
    if args.graphics:
        if (args.native_projects and sys.platform.startswith("linux") and
                all(shutil.which(command)
                    for command in ("xvfb-run", "openbox", "xdotool", "xprop"))):
            fixtures = Path(__file__).resolve().parent
            subprocess.run(
                ["sh", fixtures / "run_window_resize_wm.sh", sys.executable,
                 fixtures / "export_window_policy.py", cli],
                cwd=work, env=dict(env, PATH=os.environ["PATH"]), check=True, timeout=60,
            )
        write(project / "main.lua", """
local mv = require("malvado")
local expected = os.getenv("EXPECTED_CONTEXT_LEVEL") or "info"
assert(mv.log_level() == expected)
mv.log("info", "context-before-callback")
if expected == "trace" then mv.log("trace", "cli-startup-threshold") end
local game = mv.process(function()
    mv.draw_text {text = "Installed CLI", x = 5, y = 5, size = 16}
    mv.frame()
end)
mv.start(function()
    mv.set_log_level("info")
    assert(mv.log_level() == "info")
    mv.log("info", "callback-visible")
    mv.log("debug", "callback-muted")
    game()
end)
""")
        output = run(cli, "run", project, cwd=work, env=dict(env, MALVADO_LOG_LEVEL="info"))
        if "raylib: Initializing raylib" not in output.stderr or "context-before-callback" not in output.stderr:
            raise RuntimeError(f"The installed runner did not log window/context startup:\n{output.stderr}")
        if "callback-visible" not in output.stderr or "callback-muted" in output.stderr:
            raise RuntimeError("The runtime callback did not change the graphical log threshold")
        quiet = run(cli, "run", project, cwd=work, env=dict(env, MALVADO_LOG_LEVEL="error"))
        if "raylib: Initializing raylib" in quiet.stderr:
            raise RuntimeError("MALVADO_LOG_LEVEL did not set the backend threshold")
        if ("context-before-callback" not in quiet.stderr or
                "callback-visible" not in quiet.stderr):
            raise RuntimeError("MALVADO_LOG_LEVEL changed the Lua context or its runtime setter")
        output = run(cli, "run", "--log-level", "trace", project, cwd=work,
                     env=dict(env, MALVADO_LOG_LEVEL="error", EXPECTED_CONTEXT_LEVEL="trace"))
        if ("raylib: Initializing raylib" not in output.stderr or
                "cli-startup-threshold" not in output.stderr or
                "callback-visible" not in output.stderr):
            raise RuntimeError("The CLI level was not active before Lua and graphical startup")
        native = run(cli, "run", "--log-level=trace", project, cwd=work,
                     env=dict(env, MALVADO_LOG_LEVEL="native", EXPECTED_CONTEXT_LEVEL="trace"))
        if ("cli-startup-threshold" not in native.stderr or "[backend]" in native.stderr or
                "INFO: Initializing raylib" not in native.stdout + native.stderr):
            raise RuntimeError("The native opt-out did not preserve Raylib output and the Lua context")
        if args.null_audio:
            fixtures = Path(__file__).resolve().parent / "fixtures"
            (project / "startup.wav").write_bytes((fixtures / "silence.wav").read_bytes())
            write(project / "main.lua", """
local mv = require("malvado")
assert(mv.load_sound("startup.wav"))
local game = mv.process(function()
    mv.draw_text {text = "Installed CLI audio", x = 5, y = 5, size = 16}
    mv.frame()
end)
mv.start(function() game() end)
""")
            output = run(cli, "run", "--log-level", "info", project, cwd=work,
                         env=dict(env, MALVADO_LOG_LEVEL="error"))
            if "AUDIO:" not in output.stderr:
                raise RuntimeError(f"The null-audio test did not log audio startup:\n{output.stderr}")
        check_graphical_watch_retained(cli, runner, work, env)
        if sys.platform == "darwin":
            check_graphical_cli_modes(cli, work, env)


def main():
    parser = argparse.ArgumentParser(description="Verify a relocated Installed CLI SDK")
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--bindir", default="bin")
    parser.add_argument("--libdir", default="lib")
    parser.add_argument("--libexecdir", default="libexec")
    parser.add_argument("--datadir", default="share")
    parser.add_argument("--native-projects", action="store_true")
    parser.add_argument("--has-graphics", action="store_true")
    parser.add_argument("--fpg-fixture", type=Path)
    parser.add_argument("--graphics", action="store_true")
    parser.add_argument("--asset-reload-only", action="store_true")
    parser.add_argument("--null-audio", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="malvado-cli-") as directory:
        check_sdk(args, Path(directory).resolve())


if __name__ == "__main__":
    main()
