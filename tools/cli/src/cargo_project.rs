// SPDX-License-Identifier: Apache-2.0

use std::env;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use crate::native::{prepare_build, run_game, status};
use crate::project::{regular_entry, scaffold_files};
use crate::sdk::{Sdk, canonical_path};

const TARGET_DIR: &str = ".malvado/rust";
const GRAPHICAL_SDK: &str =
    "Rust builds require an installed graphical SDK with Rust crate sources";

#[derive(Clone, Copy)]
pub(crate) enum Action {
    Build,
    Check,
}

pub(crate) fn scaffold(sdk: &Sdk, path: &Path) -> Result<(), String> {
    let dependency = sdk
        .rust_sources()
        .ok_or("Rust projects require an installed SDK with Rust crate sources")?;
    let dependency = dependency.to_str().ok_or("SDK path is not valid Unicode")?;
    // The downstream native CMake probe also limits SDK paths.
    if dependency
        .chars()
        .any(|character| character.is_ascii_control() || matches!(character, '"' | ';'))
    {
        return Err(
            "Unsupported character in SDK path (control character, quotation mark or semicolon)"
                .to_owned(),
        );
    }
    let manifest = include_str!("../templates/Cargo.toml.in")
        .replace("@MALVADO_PATH@", &dependency.replace('\\', "\\\\"));
    scaffold_files(
        path,
        &[
            ("android.rs", include_str!("../templates/android.rs")),
            ("main.rs", include_str!("../templates/main.rs")),
            ("Cargo.toml", &manifest),
            (
                "malvado.toml",
                "schema_version = 1\n\n[project]\nlanguage = \"rust\"\n",
            ),
        ],
    )?;
    println!(
        "Created {}. Enter the directory and run: malvado run",
        path.display()
    );
    Ok(())
}

pub(crate) fn build(sdk: &Sdk, directory: &Path, action: Action) -> Result<(), String> {
    let directory = project_directory(directory)?;
    compile(sdk, &directory, action)?;
    Ok(())
}

pub(crate) fn run(sdk: &Sdk, directory: &Path, args: &[std::ffi::OsString]) -> Result<i32, String> {
    let directory = project_directory(directory)?;
    let executable = binary(sdk, &directory)?;
    let loaded = crate::manifest::Loaded::read(&directory)?;
    run_game(&directory, &executable, loaded.as_ref(), args)
}

// The caller supplies an absolute, already selected Rust project directory.
pub(crate) fn binary(sdk: &Sdk, directory: &Path) -> Result<PathBuf, String> {
    let executable = compile(sdk, directory, Action::Build)?;
    if !regular_entry(&executable) {
        return Err("Cargo did not produce the game executable".to_owned());
    }
    Ok(executable)
}

fn project_directory(directory: &Path) -> Result<PathBuf, String> {
    let directory =
        canonical_path(directory).map_err(|error| format!("{}: {error}", directory.display()))?;
    if !regular_entry(&directory.join("Cargo.toml")) {
        return Err("Rust project needs Cargo.toml and a binary target named game".to_owned());
    }
    Ok(directory)
}

fn compile(sdk: &Sdk, directory: &Path, action: Action) -> Result<PathBuf, String> {
    if sdk.rust_sources().is_none() {
        return Err(GRAPHICAL_SDK.to_owned());
    }
    let prefix = sdk
        .graphical_prefix()
        .map_err(|error| format!("{GRAPHICAL_SDK}\n{error}"))?;
    let host = rust_host(directory)?;
    prepare_build(directory, TARGET_DIR, b"malvado-rust-build-v1\n")?;
    let action = match action {
        Action::Build => "build",
        Action::Check => "check",
    };
    let mut cargo = Command::new("cargo");
    cargo
        .current_dir(directory)
        .env("RUSTUP_AUTO_INSTALL", "0")
        .env("MALVADO_SDK_PREFIX", prefix)
        .args([
            action,
            "--bin",
            "game",
            "--target",
            &host,
            "--target-dir",
            TARGET_DIR,
        ]);
    if !status(&mut cargo)?.success() {
        return Err(format!("Cargo {action} failed"));
    }
    Ok(directory
        .join(TARGET_DIR)
        .join(host)
        .join("debug")
        .join(format!("game{}", env::consts::EXE_SUFFIX)))
}

fn rust_host(directory: &Path) -> Result<String, String> {
    let mut command = Command::new("rustc");
    command
        .current_dir(directory)
        .env("RUSTUP_AUTO_INSTALL", "0")
        .arg("-vV")
        .stderr(Stdio::inherit());
    let output = command
        .output()
        .map_err(|error| crate::launch_error_message(&command, error))?;
    if !output.status.success() {
        return Err("rustc -vV failed".to_owned());
    }
    let output = std::str::from_utf8(&output.stdout)
        .map_err(|_| "rustc -vV did not report a valid host target".to_owned())?;
    let mut hosts = output
        .lines()
        .filter_map(|line| line.strip_prefix("host: "));
    let target = hosts
        .next()
        .filter(|host| {
            !host.is_empty()
                && host.len() < 128
                && host
                    .bytes()
                    .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_'))
        })
        .filter(|_| hosts.next().is_none())
        .ok_or("rustc -vV did not report a valid host target")?;
    Ok(target.to_owned())
}
