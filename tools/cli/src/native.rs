// SPDX-License-Identifier: Apache-2.0

use std::env;
use std::ffi::OsString;
use std::fs::{self, DirBuilder, File};
use std::io::{self, Read};
use std::path::{Path, PathBuf};
use std::process::{Command, ExitStatus};

use crate::project::{is_link, native_project, regular_entry, write_exclusive};
use crate::sdk::{NATIVE_PROJECTS, Sdk, canonical_path};

const BUILD_DIR: &str = ".malvado/build";
const MARKER: &[u8] = b"malvado-c-build-v1\n";

pub(crate) fn build(sdk: &Sdk, directory: &Path) -> Result<PathBuf, String> {
    if !NATIVE_PROJECTS {
        return Err("C builds require a graphical SDK".to_owned());
    }
    let directory =
        canonical_path(directory).map_err(|error| format!("{}: {error}", directory.display()))?;
    if !native_project(&directory) {
        return Err("C project needs main.c and CMakeLists.txt".to_owned());
    }
    let prefix = sdk
        .graphical_prefix()
        .map_err(|error| format!("C builds require an installed graphical SDK: {error}"))?;
    let package = prefix.join(env!("MALVADO_CLI_CMAKE_PACKAGE_REL"));
    if !package.join("MalvadoConfig.cmake").is_file() {
        return Err(format!(
            "C builds require an installed graphical SDK: MalvadoConfig.cmake is missing from {}",
            package.display()
        ));
    }
    prepare_build(&directory, BUILD_DIR, MARKER)?;

    let mut configure = cmake(&directory);
    configure
        .args(["-S", ".", "-B", BUILD_DIR])
        .arg(path_option("-DCMAKE_PREFIX_PATH=", &prefix))
        .arg(path_option("-DMalvado_DIR=", &package))
        .args([
            "-DCMAKE_BUILD_TYPE=Debug",
            "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL",
        ])
        .arg(path_option(
            "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG=",
            &directory.join(BUILD_DIR),
        ));
    if !status(&mut configure)?.success() {
        return Err("CMake configure failed".to_owned());
    }
    let mut compile = cmake(&directory);
    compile.args([
        "--build", BUILD_DIR, "--config", "Debug", "--target", "game",
    ]);
    if !status(&mut compile)?.success() {
        return Err("CMake build failed".to_owned());
    }
    Ok(directory)
}

pub(crate) fn run(sdk: &Sdk, directory: &Path, args: &[OsString]) -> Result<i32, String> {
    let directory = build(sdk, directory)?;
    let loaded = crate::manifest::Loaded::read(&directory)?;
    run_game(&directory, &binary(&directory), loaded.as_ref(), args)
}

pub(crate) fn binary(directory: &Path) -> PathBuf {
    directory
        .join(BUILD_DIR)
        .join(format!("game{}", env::consts::EXE_SUFFIX))
}

pub(crate) fn run_game(
    directory: &Path,
    executable: &Path,
    manifest: Option<&crate::manifest::Loaded>,
    args: &[OsString],
) -> Result<i32, String> {
    let mut command = Command::new(executable);
    command
        .current_dir(directory)
        .env("MALVADO_GAME_DIR", directory)
        .env("RUSTUP_AUTO_INSTALL", "0");
    if let Some(manifest) = manifest {
        command.env("MALVADO_PROJECT_INFO", manifest.game_info_packet());
    } else {
        command.env_remove("MALVADO_PROJECT_INFO");
    }
    command.args(args);
    if let Some(assets) = manifest
        .and_then(|loaded| loaded.manifest.assets.as_ref())
        .and_then(|assets| assets.directory.as_deref())
    {
        command.env("MALVADO_ASSETS_DIR", assets);
    } else {
        command.env_remove("MALVADO_ASSETS_DIR");
    }
    let code = status(&mut command)?.code().unwrap_or(1);
    Ok(if code < 0 { 1 } else { code })
}

fn cmake(directory: &Path) -> Command {
    let mut command = Command::new("cmake");
    command
        .current_dir(directory)
        .env("RUSTUP_AUTO_INSTALL", "0");
    command
}

fn path_option(prefix: &str, path: &Path) -> OsString {
    let mut option = OsString::from(prefix);
    #[cfg(windows)]
    let path = path.to_string_lossy().replace('\\', "/");
    option.push(path);
    option
}

pub(crate) fn status(command: &mut Command) -> Result<ExitStatus, String> {
    command
        .status()
        .map_err(|error| crate::launch_error_message(command, error))
}

pub(crate) fn prepare_build(directory: &Path, build_dir: &str, owner: &[u8]) -> Result<(), String> {
    ensure_directory(&directory.join(".malvado"))?;
    let build = directory.join(build_dir);
    let created = ensure_directory(&build)?;
    let marker = build.join(".malvado-owner");
    if created {
        if let Err(error) = write_exclusive(&marker, owner) {
            let _ = fs::remove_dir(&build);
            return Err(error);
        }
    } else {
        if !regular_entry(&marker) {
            return Err("Existing build directory is not managed by Malvado".to_owned());
        }
        let mut content = Vec::new();
        File::open(&marker)
            .and_then(|file| file.take(64).read_to_end(&mut content))
            .map_err(|error| format!("{}: {error}", marker.display()))?;
        if content != owner {
            return Err("Invalid Malvado build marker".to_owned());
        }
    }
    Ok(())
}

pub(crate) fn ensure_directory(path: &Path) -> Result<bool, String> {
    let mut builder = DirBuilder::new();
    #[cfg(unix)]
    {
        use std::os::unix::fs::DirBuilderExt;
        builder.mode(0o755);
    }
    match builder.create(path) {
        Ok(()) => Ok(true),
        Err(error) if error.kind() == io::ErrorKind::AlreadyExists => {
            let info = fs::symlink_metadata(path)
                .map_err(|error| format!("{}: {error}", path.display()))?;
            if info.is_dir() && !is_link(&info) {
                Ok(false)
            } else {
                Err(format!(
                    "{} must be a directory, not a link or file",
                    path.display()
                ))
            }
        }
        Err(error) => Err(format!("{}: {error}", path.display())),
    }
}
