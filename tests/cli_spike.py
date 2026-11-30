# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time


def write(path, source):
    path.write_text(source, encoding="utf-8")


def run(executable, *args, cwd, env, code=0):
    result = subprocess.run(
        [executable, *args], cwd=cwd, env=env, capture_output=True, timeout=20,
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
            deadline = time.monotonic() + 10
            while not (project / "ready").exists():
                if child.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError("Lua runner did not reach the wait loop")
                time.sleep(0.02)
            child.send_signal(signal.SIGINT)
            if child.wait(timeout=10) != -signal.SIGINT:
                raise RuntimeError("Interruption did not reach the Lua runner")
        finally:
            if child.poll() is None:
                child.kill()


def check_scaffolding(args, work, sdk, c_cli, cli, env):
    reference = work / "C starter"
    project = work / "Jeu café"
    explicit = work / "Explicit Lua"
    run(c_cli, "new", reference, cwd=work, env=env)
    run(cli, "new", project, cwd=work, env=env)
    run(cli, "new", "--lang", "lua", explicit, cwd=work, env=env)
    starter = (reference / "main.lua").read_bytes()
    for target in (project, explicit):
        if (target / "main.lua").read_bytes() != starter:
            raise RuntimeError("Generated Lua starter differs from the C CLI")
        config = target / ".luarc.json"
        if args.native_projects:
            expected = json.loads((reference / config.name).read_text(encoding="utf-8"))
            if json.loads(config.read_text(encoding="utf-8")) != expected:
                raise RuntimeError("Generated LuaLS configuration differs from the C CLI")
        elif config.exists():
            raise RuntimeError("The headless SDK generated LuaLS configuration")

    for flags in (("--c",), ("--lang=lua",), ("--lang", "unknown"), ("--lang", "lua", "--")):
        run(cli, "new", *flags, work / "invalid", cwd=work, env=env, code=2)
    run(cli, "new", "invalid", "--lang", "lua", cwd=work, env=env, code=2)
    if (work / "invalid").exists():
        raise RuntimeError("An invalid command created a project")
    run(cli, "new", project, cwd=work, env=env, code=1)
    if (project / "main.lua").read_bytes() != starter:
        raise RuntimeError("The CLI overwrote an existing project")
    version = run(cli, "--version", cwd=work, env=env)
    baseline = run(c_cli, "--version", cwd=work, env=env)
    if version.stdout != baseline.stdout:
        raise RuntimeError("The Rust and C CLI versions differ")
    for flag in ("--help", "-h", "help"):
        help_text = run(cli, flag, cwd=work, env=env).stdout
        if "new [--lang lua] PATH" not in help_text or "check [PATH]" not in help_text:
            raise RuntimeError("The CLI help omitted a supported command")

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
        finally:
            quoted.rename(sdk)
    return project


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

    write(project / "Cargo.toml", "[package]")
    for command in (("check",), ("run", "--headless")):
        output = run(cli, *command, project, cwd=work, env=env, code=2)
        if "Ambiguous project" not in output.stderr:
            raise RuntimeError("Project language conflict was ignored")
    run(cli, "check", project / "main.lua", cwd=work, env=env)
    run(cli, "run", "--headless", project / "main.lua", cwd=project, env=env)
    (project / "Cargo.toml").unlink()

    write(project / "main.c", "invalid C source")
    write(project / "CMakeLists.txt", "invalid CMake source")
    run(cli, "check", cwd=project, env=env)
    run(cli, "run", "--headless", cwd=project, env=env)
    native = work / "native files"
    native.mkdir()
    for file in ("main.c", "CMakeLists.txt"):
        write(native / file, "invalid source")
    write(native / "script.lua", "return true")
    run(cli, "check", native, cwd=work, env=env, code=1 if args.native_projects else 0)


def check_sdk(args, work):
    staged = work / "stage"
    subprocess.run(
        [args.cmake, "--install", args.build, "--config", args.config, "--prefix", staged],
        check=True, timeout=60,
    )
    sdk = staged.rename(work / "SDK déplacé")
    suffix = ".exe" if os.name == "nt" else ""
    c_cli = sdk / args.bindir / f"malvado{suffix}"
    cli = sdk / args.bindir / f"malvado-cli-spike{suffix}"
    runner = sdk / args.libexecdir / "malvado" / f"malvado-run{suffix}"
    metadata = sdk / args.datadir / "malvado" / "malvado-sdk-info.txt"

    env = dict(os.environ, PATH="", MALVADO_SPIKE_TEST="inherited")
    project = check_scaffolding(args, work, sdk, c_cli, cli, env)
    run(cli, "check", project / "main.lua", cwd=work, env=env)
    write(project / "main.lua", 'return {init = function() print("declarative entry") end}')
    run(cli, "run", "--headless", project, cwd=work, env=env)

    write(project / "local_module.lua", 'return "from the script directory"')
    write(work / "caller.txt", "caller")
    write(project / "caller.txt", "project")
    write(project / "main.lua", """
assert(require("local_module") == "from the script directory")
assert(os.getenv("MALVADO_SPIKE_TEST") == "inherited")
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
    run(cli, "run", "--headless", script, cwd=work, env=env, code=37)
    write(script, "function invalid(")
    run(cli, "check", script, cwd=work, env=env, code=1)
    run(cli, "check", project, script, cwd=work, env=env, code=2)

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
    if os.name == "posix":
        check_interruption(cli, project, env)
    if args.graphics:
        write(project / "main.lua", """
local mv = require("malvado")
local game = mv.process(function()
    mv.draw_text {text = "CLI spike", x = 5, y = 5, size = 16}
    mv.frame()
end)
mv.start(function() game() end)
""")
        output = run(cli, "run", project, cwd=work, env=env)
        if "Initializing raylib" not in output.stdout + output.stderr:
            raise RuntimeError("The installed runner did not initialize graphics")


def main():
    parser = argparse.ArgumentParser(description="Verify a relocated CLI spike SDK")
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--bindir", default="bin")
    parser.add_argument("--libexecdir", default="libexec")
    parser.add_argument("--datadir", default="share")
    parser.add_argument("--native-projects", action="store_true")
    parser.add_argument("--graphics", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="malvado-cli-") as directory:
        check_sdk(args, Path(directory).resolve())


if __name__ == "__main__":
    main()
