// SPDX-License-Identifier: Apache-2.0

use std::env;
use std::ffi::OsString;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{self, Command};

enum Request {
    Run { path: PathBuf, headless: bool },
    Check(PathBuf),
}

impl Request {
    fn parse(args: &[OsString]) -> Option<Self> {
        match args {
            [command, path] if command == "check" => Some(Self::Check(path.into())),
            [command, flag, path] if command == "run" && flag == "--headless" => Some(Self::Run {
                path: path.into(),
                headless: true,
            }),
            [command, argument] if command == "run" => {
                let headless = argument == "--headless";
                let path = if headless {
                    PathBuf::from("main.lua")
                } else {
                    argument.into()
                };
                Some(Self::Run { path, headless })
            }
            [command] if command == "run" => Some(Self::Run {
                path: PathBuf::from("main.lua"),
                headless: false,
            }),
            _ => None,
        }
    }

    fn configure(self, runner: &Path) -> Command {
        let mut command = Command::new(runner);
        match self {
            Self::Check(path) => {
                command.arg("--check-lua").arg(path);
            }
            Self::Run { path, headless } => {
                if headless {
                    command.arg("--headless");
                }
                if path.is_dir() {
                    command.current_dir(path).arg("main.lua");
                } else {
                    command.arg(path);
                }
            }
        }
        command
    }
}

fn installed_runner() -> Result<PathBuf, String> {
    let executable = env::current_exe().map_err(|error| error.to_string())?;
    let directory = executable
        .parent()
        .ok_or_else(|| format!("Cannot locate the directory of {}", executable.display()))?;
    let metadata_path = directory.join(env!("MALVADO_SPIKE_METADATA_REL"));
    let metadata = fs::read_to_string(&metadata_path)
        .map_err(|error| format!("Cannot read {}: {error}", metadata_path.display()))?;
    let expected = env!("MALVADO_SPIKE_VERSION");
    let mut versions = metadata
        .lines()
        .filter_map(|line| line.strip_prefix("version="));
    if versions.next() != Some(expected) || versions.next().is_some() {
        return Err(format!(
            "Incompatible SDK metadata in {} (expected version {expected})",
            metadata_path.display()
        ));
    }
    Ok(directory.join(env!("MALVADO_SPIKE_RUNNER_REL")))
}

#[cfg(unix)]
fn launch(mut command: Command) -> io::Result<i32> {
    use std::os::unix::process::CommandExt;

    // Replace the CLI in the same process so signals and exit status reach its caller.
    Err(command.exec())
}

#[cfg(windows)]
fn launch(mut command: Command) -> io::Result<i32> {
    command.status().map(|status| status.code().unwrap_or(1))
}

fn main() {
    let args: Vec<_> = env::args_os().skip(1).collect();
    let Some(request) = Request::parse(&args) else {
        eprintln!("Usage: malvado-cli-spike run [--headless] [PATH] | check FILE");
        process::exit(2);
    };
    let result = installed_runner().and_then(|runner| {
        launch(request.configure(&runner))
            .map_err(|error| format!("Cannot launch {}: {error}", runner.display()))
    });
    match result {
        Ok(code) => process::exit(code),
        Err(message) => {
            eprintln!("{message}");
            process::exit(1);
        }
    }
}
