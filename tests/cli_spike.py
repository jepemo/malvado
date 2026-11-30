# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

import argparse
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
    project = work / "Jeu café"
    run(c_cli, "new", project, cwd=work, env=env)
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
    run(cli, "check", cwd=work, env=env, code=2)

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
    parser.add_argument("--graphics", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="malvado-cli-") as directory:
        check_sdk(args, Path(directory).resolve())


if __name__ == "__main__":
    main()
