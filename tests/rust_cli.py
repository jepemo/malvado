#!/usr/bin/env python3
"""Exercise Rust projects through an installed CLI, outside the source tree."""
# Malvado 2; SPDX-License-Identifier: Apache-2.0
import argparse
import os
from pathlib import Path
import subprocess
import shutil
import shlex
import sys
import tomllib
import uuid


def run(cli, *args, cwd, env=None, code=0):
    result = subprocess.run([str(cli), *map(str, args)], cwd=cwd, env=env,
                            text=True, errors="replace", capture_output=True, timeout=120)
    if result.returncode != code:
        raise AssertionError(f"{args}: expected {code}, got {result.returncode}\n"
                             f"{result.stdout}\n{result.stderr}")
    return result.stdout + result.stderr


def creation(cli, work, visual):
    game = work / "Rust game"
    run(cli, "new", "--lang", "rust", game, cwd=work)
    manifest = tomllib.loads((game / "Cargo.toml").read_text(encoding="utf-8"))
    assert manifest["package"]["name"] == "game"
    assert manifest["bin"] == [{"name": "game", "path": "main.rs"}]
    assert manifest["lib"] == {"name": "game", "path": "android.rs", "crate-type": ["staticlib"]}
    bridge = (game / "android.rs").read_text()
    assert 'include!("main.rs");' in bridge and "malvado::android_entry!(main);" in bridge
    dependency = manifest["dependencies"]["malvado"]
    assert Path(dependency["path"]).is_dir()
    assert dependency["features"] == ["graphics"]
    assert tomllib.loads((game / "malvado.toml").read_text(encoding="utf-8")) == {
        "schema_version": 1, "project": {"language": "rust"},
    }
    before = (game / "main.rs").read_bytes()
    assert b"Game::windowed(" in before and b"game.spawn(hello)?" in before
    assert b"game.run()" in before and b"Window::open(" not in before
    run(cli, "new", "--lang", "rust", game, cwd=work, code=1)
    assert (game / "main.rs").read_bytes() == before
    run(cli, "check", game, cwd=work)
    assert (game / ".malvado/rust/.malvado-owner").read_bytes() == b"malvado-rust-build-v1\n"
    if visual:
        # Let the starter process finish after presenting three frames.
        bounded = before.decode().replace("    loop {", "    for _ in 0..3 {")
        bounded = bounded.replace("    }\n}\n\nfn main", "    }\n    Ok(())\n}\n\nfn main")
        (game / "main.rs").write_text(bounded)
        run(cli, "run", game, cwd=work)
        run(cli, "export", work / "starter player", cwd=game)
        run(work / "starter player/game", cwd=work, env=dict(os.environ, PATH=""))
        (game / "main.rs").write_bytes(before)
    print("PASS: Rust template compiles against installed SDK; existing project preserved", flush=True)
    return game



def commands(cli, work, game):
    app_id = "org.example.rust-" + uuid.uuid4().hex
    runtime_env = dict(
        os.environ,
        MALVADO_TEST_GAME_DIR=str(game.resolve()),
        MALVADO_TEST_STORAGE_DIR=str((work / "cli-save-root").resolve()),
        MALVADO_TEST_APP_ID=app_id,
    )
    doctor = run(cli, "doctor", cwd=work)
    assert "Cargo: found" in doctor and "Rust SDK: " in doctor
    (game / "malvado.toml").write_text('''schema_version = 1
[project]
name = "Rust café 🐈"
version = "2 beta"
id = "org.example.rust"
'''.replace('org.example.rust', app_id), encoding="utf-8")
    (game / "assets").mkdir()
    (game / "assets/value.txt").write_text("asset")
    (game / "main.rs").write_text('''use malvado::{Game, GameInfo, Error, StorageError};
use std::{cell::RefCell, rc::Rc};
fn main() -> Result<(), Error> {
    let expected_dir = std::fs::canonicalize(
        std::env::var_os("MALVADO_TEST_GAME_DIR").unwrap(),
    )
    .unwrap();
    std::env::set_current_dir(&expected_dir).unwrap();
    assert_eq!(std::fs::read_to_string("assets/value.txt").unwrap(), "asset");
    std::fs::write("executed", "yes").unwrap();
    std::env::set_current_dir("assets").unwrap();
    let save_root = std::path::PathBuf::from(std::env::var_os("MALVADO_TEST_STORAGE_DIR").unwrap());
    let _ = std::fs::remove_dir_all(&save_root);
    let mut game = Game::with_options(malvado::GameOptions {
        storage: Some(malvado::StorageOptions::new("org.example.rust-cli-test")
            .directory(&save_root)),
        ..Default::default()
    })?;
    assert_eq!(game.game_dir()?.canonicalize().unwrap(), expected_dir);
    assert_eq!(game.assets_dir()?.canonicalize().unwrap(), expected_dir);
    assert_eq!(game.game_info()?, GameInfo {
        name: Some("Rust café 🐈".to_owned()),
        version: Some("2 beta".to_owned()),
        id: Some(std::env::var("MALVADO_TEST_APP_ID").unwrap()),
    });
    game.set_assets_dir("assets")?;
    assert_eq!(std::fs::read_to_string(game.resolve_asset_path("value.txt")?).unwrap(), "asset");
    let retained = Rc::new(RefCell::new(None));
    let retained_process = retained.clone();
    game.spawn(move |p| async move {
        let process_storage = p.storage()?.unwrap();
        process_storage.write("state.bin", b"saved").map_err(Error::Storage)?;
        *retained_process.borrow_mut() = Some(p.clone());
        println!("rust: first");
        p.frame().await;
        println!("rust: second");
        Ok(())
    })?;
    game.tick()?;
    game.tick()?;
    assert_eq!(game.process_count(), 0);
    let storage = game.storage()?.unwrap();
    assert_eq!(storage.read("state.bin").unwrap().as_deref(), Some(&b"saved"[..]));
    drop(storage);
    let process = retained.borrow_mut().take().unwrap();
    let process_storage = process.storage()?.unwrap();
    drop(game);
    assert_eq!(process_storage.read("state.bin"), Err(StorageError::Closed));
    drop(process_storage);
    drop(process);
    if let Some(phase) = std::env::var_os("MALVADO_TEST_MANIFEST_SAVE") {
        let game = Game::new()?;
        let storage = game.storage()?.unwrap();
        let root = storage.dir().unwrap();
        assert_eq!(root.file_name().unwrap(), std::env::var_os("MALVADO_TEST_APP_ID").unwrap());
        if phase == "write" {
            assert!(!root.exists());
            storage.write("state.bin", b"manifest save").map_err(Error::Storage)?;
        } else {
            assert_eq!(storage.read("state.bin").unwrap().as_deref(), Some(&b"manifest save"[..]));
            assert!(storage.delete("state.bin").unwrap());
            drop(storage);
            drop(game);
            std::fs::remove_dir(root).unwrap();
        }
    }
    if std::env::var_os("MALVADO_TEST_ARGS").is_some() {
        assert_eq!(std::env::args().skip(1).collect::<Vec<_>>(),
            vec!["--help", "two words", "🚀"]);
    }
    if std::env::var_os("MALVADO_TEST_EXIT").is_some() { std::process::exit(7); }
    if std::env::var_os("MALVADO_TEST_MANAGED").is_some() {
        assert_eq!(std::env::var("RUSTUP_AUTO_INSTALL").as_deref(), Ok("0"));
    }
    Ok(())
}
''', encoding="utf-8")
    (game / ".cargo").mkdir()
    (game / ".cargo/config.toml").write_text('[build]\ntarget = "unsupported-target"\n')
    # The native host target overrides ambient cross-target configuration.
    run(cli, "check", game, cwd=work)
    assert not (game / "executed").exists()
    ambient_target = work / "ambient cargo target"
    run(cli, "build", game, cwd=work, env=dict(
        os.environ, CARGO_TARGET_DIR=str(ambient_target), MALVADO_SDK_PREFIX=str(work / "wrong SDK"),
    ))
    assert not ambient_target.exists()
    host = subprocess.check_output(["rustc", "-vV"], cwd=game, text=True).split("host: ")[1].splitlines()[0]
    binary = game / ".malvado/rust" / host / "debug" / ("game.exe" if os.name == "nt" else "game")
    assert binary.is_file() and not (game / "executed").exists()
    timestamp = binary.stat().st_mtime_ns
    run(cli, "build", game, cwd=work)
    assert binary.stat().st_mtime_ns == timestamp
    output = run(cli, "run", game, "--", "--help", "two words", "🚀", cwd=work,
                 env=dict(runtime_env, MALVADO_TEST_MANAGED="yes", MALVADO_TEST_ARGS="yes"))
    assert "rust: first\nrust: second" in output
    for phase in ("write", "read"):
        run(cli, "run", game, cwd=work, env=dict(runtime_env, MALVADO_TEST_MANIFEST_SAVE=phase))
    assert (game / "executed").read_text() == "yes"
    output = run(cli, "run", "--log-level", "info", game, cwd=work, code=2)
    assert "Game::set_log_level(level)" in output
    assert "MALVADO_LOG_LEVEL only configures the graphics backend logger" in output
    assert "rust: first" not in output
    run(cli, "run", game, cwd=work, env=dict(runtime_env, MALVADO_TEST_EXIT="yes"), code=7)
    (game / "executed").unlink()
    run(cli, "run", "--headless", game, cwd=work, code=2)
    project_manifest = game / "malvado.toml"
    saved_project_manifest = project_manifest.with_suffix(".saved")
    project_manifest.rename(saved_project_manifest)
    try:
        # Without a manifest selecting Rust, mixed-language projects are ambiguous.
        for entry in ("main.lua", "main.c"):
            (game / entry).write_text("invalid mixed project")
            if entry == "main.c":
                (game / "CMakeLists.txt").write_text("project(other C)")
            for command in ("run", "build", "check"):
                output = run(cli, command, game, cwd=work, code=2)
                assert "Ambiguous project" in output
            if entry == "main.lua":
                (game / entry).write_text('print("explicit Lua script")')
                assert "explicit Lua script" in run(cli, "run", "--headless", "main.lua", cwd=game)
                run(cli, "check", "main.lua", cwd=game)
            (game / entry).unlink()
            if entry == "main.c":
                (game / "CMakeLists.txt").unlink()
    finally:
        saved_project_manifest.rename(project_manifest)
    empty_path = dict(os.environ, PATH="")
    output = run(cli, "doctor", cwd=work, env=empty_path)
    assert "Cargo: not found" in output and "Rust compiler: not found" in output
    run(cli, "build", game, cwd=work, env=empty_path, code=1)
    if os.name == "posix":
        check_missing_cargo(cli, work, game)
    manifest_path = game / "Cargo.toml"
    manifest = manifest_path.read_text(encoding="utf-8")
    manifest_path.write_text("invalid manifest [", encoding="utf-8")
    run(cli, "check", game, cwd=work, code=1)
    manifest_path.write_text(manifest.replace('name = "game"', 'name = "other"'), encoding="utf-8")
    run(cli, "build", game, cwd=work, code=1)
    manifest_path.write_text(manifest, encoding="utf-8")
    source = (game / "main.rs").read_text(encoding="utf-8")
    (game / "main.rs").write_text("compile_error!(\"invalid source\");")
    run(cli, "check", game, cwd=work, code=1)
    run(cli, "run", game, cwd=work, code=1)
    assert not (game / "executed").exists()
    (game / "main.rs").write_text(source, encoding="utf-8")
    # The Visual Studio generator chooses its compiler from the toolset.
    setting, value = (
        ("CMAKE_GENERATOR", "malvado-no-such-generator") if os.name == "nt"
        else ("CC", "malvado-no-such-compiler")
    )
    output = run(cli, "check", game, cwd=work, env=dict(os.environ, **{setting: value}), code=1)
    expected = "specified generator doesn't exist" if os.name == "nt" else value
    assert expected in output
    # A corrected environment must recover without deleting Cargo outputs.
    run(cli, "check", game, cwd=work)
    protected = work / "unmanaged"
    protected.mkdir()
    shutil.copy(game / "Cargo.toml", protected)
    (protected / ".malvado/rust").mkdir(parents=True)
    (protected / ".malvado/rust/user-file").write_text("keep")
    run(cli, "build", protected, cwd=work, code=1)
    assert (protected / ".malvado/rust/user-file").read_text() == "keep"
    dependency = Path(tomllib.loads(manifest)["dependencies"]["malvado"]["path"])
    sdk_manifest = dependency / "Cargo.toml"
    saved = sdk_manifest.with_suffix(".saved")
    sdk_manifest.rename(saved)
    try:
        run(cli, "new", "--lang", "rust", work / "missing SDK", cwd=work, code=1)
        assert not (work / "missing SDK").exists()
        run(cli, "build", game, cwd=work, code=1)
        assert "Rust SDK: not found" in run(cli, "doctor", cwd=work)
    finally:
        saved.rename(sdk_manifest)
    print("PASS: Rust CLI check/build/run, scheduler trace, incremental build and diagnostics", flush=True)


def check_missing_cargo(cli, work, game):
    tools = work / "rustc only"
    tools.mkdir()
    # Keep the compiler proxy's own PATH without exposing Cargo to the CLI.
    compiler = shutil.which("rustc")
    assert compiler is not None
    wrapper = tools / "rustc"
    wrapper.write_text("#!/bin/sh\nexport PATH=" + shlex.quote(os.environ["PATH"]) +
                       "\nexec " + shlex.quote(compiler) + ' "$@"\n')
    wrapper.chmod(0o755)
    restricted = dict(os.environ, PATH=str(tools))
    assert shutil.which("cargo", path=restricted["PATH"]) is None
    subprocess.run([str(wrapper), "-vV"], env=restricted, check=True,
                   stdout=subprocess.DEVNULL, timeout=30)
    output = run(cli, "build", game, cwd=work, env=restricted, code=1)
    assert "cargo" in output



def exports(cli, work, game):
    app_id = tomllib.loads((game / "malvado.toml").read_text(encoding="utf-8"))["project"]["id"]
    # Cargo owns source layout. Export must not assume a root main.rs.
    (game / "src").mkdir()
    (game / "main.rs").rename(game / "src/custom.rs")
    manifest = game / "Cargo.toml"
    manifest.write_text(
        manifest.read_text(encoding="utf-8").replace('path = "main.rs"', 'path = "src/custom.rs"'),
        encoding="utf-8",
    )
    (game / "target").mkdir()
    (game / "target/not-an-asset").write_text("skip")
    (game / "assets/ignored.rs").write_text("source")
    (game / "assets/directory.rs").mkdir()
    (game / "assets/directory.rs/pixel.dat").write_text("asset")
    run(cli, "export", cwd=game)
    output = game / "dist/game"
    suffix = ".exe" if os.name == "nt" else ""
    launcher = f"game{suffix}"
    payload = f"game-bin{suffix}"
    for name in (launcher, payload, "assets/value.txt", "assets/directory.rs/pixel.dat"):
        assert (output / name).is_file(), name
    for name in ("Cargo.toml", "Cargo.lock", "target", ".cargo", ".malvado", "assets/ignored.rs"):
        assert not (output / name).exists(), name
    assert not list(output.rglob("*.rs")) or all(p.is_dir() for p in output.rglob("*.rs"))
    assert (output / "src").is_dir() and not list((output / "src").iterdir())
    for notice in ("LICENSE", "Lua-readme.html", "raylib-LICENSE", "raylib-NOTICES.txt"):
        assert (output / "licenses" / notice).is_file(), notice
    if os.name == "posix":
        inspect = ["otool", "-L"] if sys.platform == "darwin" else ["ldd"]
        dependencies = subprocess.check_output([*inspect, str(output / payload)], text=True)
        # otool includes the inspected filename on its first line.
        if sys.platform == "darwin":
            dependencies = "\n".join(dependencies.splitlines()[1:])
        assert str(cli.parent.parent) not in dependencies and "not found" not in dependencies
    original = (output / payload).read_bytes()
    run(cli, "export", cwd=game, code=1)
    assert (output / payload).read_bytes() == original
    moved = work / "moved player"
    shutil.copytree(output, moved)
    # The player needs neither the SDK nor authoring tools on PATH.
    prefix = cli.parent.parent
    hidden = prefix.with_name(prefix.name + " hidden")
    prefix.rename(hidden)
    try:
        player = run(moved / launcher, cwd=work, env=dict(
            os.environ, PATH="", MALVADO_TEST_GAME_DIR=str(moved.resolve()),
            MALVADO_TEST_STORAGE_DIR=str((work / "player-save-root").resolve()),
            MALVADO_TEST_APP_ID=app_id,
        ))
        assert "rust: first\nrust: second" in player
        assert (moved / "executed").read_text() == "yes"
    finally:
        hidden.rename(prefix)
    if sys.platform == "darwin":
        run(cli, "export", "--app", cwd=game)
        app = game / "dist/game.app/Contents/MacOS"
        assert "rust: first\nrust: second" in run(app / "game", cwd=work, env=dict(
            os.environ, PATH="", MALVADO_TEST_GAME_DIR=str(app.resolve()),
            MALVADO_TEST_STORAGE_DIR=str((work / "app-save-root").resolve()),
            MALVADO_TEST_APP_ID=app_id,
        ))
    else:
        run(cli, "export", "--app", cwd=game, code=1)
    if os.name == "posix":
        symlink = game / "assets/link.rs"
        symlink.symlink_to(game / "assets/value.txt")
        try:
            run(cli, "export", work / "rejected link", cwd=game, code=1)
            assert not (work / "rejected link").exists()
        finally:
            symlink.unlink()
    (game / "game-bin").write_text("keep")
    run(cli, "export", work / "reserved", cwd=game, code=1)
    assert (game / "game-bin").read_text() == "keep" and not (work / "reserved").exists()
    (game / "game-bin").unlink()
    source = game / "src/custom.rs"
    original_source = source.read_text(encoding="utf-8")
    source.write_text('compile_error!("no stale exports");')
    run(cli, "export", work / "failed build", cwd=game, code=1)
    assert not (work / "failed build").exists()
    source.write_text(original_source, encoding="utf-8")
    assert not list(work.glob(".malvado-export-*"))
    print("PASS: Rust folder/app export, custom Cargo entry, assets, source exclusion and player without SDK/tools", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--visual", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=False)
    cli = args.cli.resolve()
    game = creation(cli, work, args.visual)
    commands(cli, work, game)
    exports(cli, work, game)


if __name__ == "__main__":
    main()
