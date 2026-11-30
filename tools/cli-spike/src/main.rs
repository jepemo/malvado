// SPDX-License-Identifier: Apache-2.0

mod project;

use std::env;
use std::ffi::OsString;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{self, Command};

const VERSION: &str = env!("MALVADO_SPIKE_VERSION");
const USAGE: &str = "Usage: malvado-cli-spike COMMAND [OPTIONS]\n\n  new [--lang lua] PATH  Create a Lua project\n  run [--headless] [PATH]  Run a Lua game\n  check [PATH]  Check Lua syntax\n  --version  Show the version";

enum Request {
    Help,
    Version,
    New(PathBuf),
    Run {
        path: Option<PathBuf>,
        headless: bool,
    },
    Check(Option<PathBuf>),
}

impl Request {
    fn parse(args: &[OsString]) -> Option<Self> {
        match args {
            [flag] if flag == "help" || flag == "-h" || flag == "--help" => Some(Self::Help),
            [flag] if flag == "--version" => Some(Self::Version),
            [command, path] if command == "new" && !path.as_encoded_bytes().starts_with(b"-") => {
                Some(Self::New(path.into()))
            }
            [command, flag, language, path]
                if command == "new" && flag == "--lang" && language == "lua" =>
            {
                Some(Self::New(path.into()))
            }
            [command] if command == "check" => Some(Self::Check(None)),
            [command, path] if command == "check" => Some(Self::Check(Some(path.into()))),
            [command, flag, path] if command == "run" && flag == "--headless" => Some(Self::Run {
                path: Some(path.into()),
                headless: true,
            }),
            [command, flag] if command == "run" && flag == "--headless" => Some(Self::Run {
                path: None,
                headless: true,
            }),
            [command, path] if command == "run" => Some(Self::Run {
                path: Some(path.into()),
                headless: false,
            }),
            [command] if command == "run" => Some(Self::Run {
                path: None,
                headless: false,
            }),
            _ => None,
        }
    }
}

struct Sdk {
    directory: PathBuf,
}

impl Sdk {
    fn load() -> Result<Self, String> {
        let executable = env::current_exe().map_err(|error| error.to_string())?;
        let directory = executable
            .parent()
            .ok_or_else(|| format!("Cannot locate the directory of {}", executable.display()))?;
        let metadata_path = directory.join(env!("MALVADO_SPIKE_METADATA_REL"));
        let metadata = fs::read_to_string(&metadata_path)
            .map_err(|error| format!("Cannot read {}: {error}", metadata_path.display()))?;
        let mut versions = metadata
            .lines()
            .filter_map(|line| line.strip_prefix("version="));
        if versions.next() != Some(VERSION) || versions.next().is_some() {
            return Err(format!(
                "Incompatible SDK metadata in {} (expected version {VERSION})",
                metadata_path.display()
            ));
        }
        Ok(Self {
            directory: directory.to_path_buf(),
        })
    }

    fn runner(&self) -> Command {
        Command::new(self.directory.join(env!("MALVADO_SPIKE_RUNNER_REL")))
    }

    fn lua_types(&self) -> Option<PathBuf> {
        native_projects().then(|| self.directory.join(env!("MALVADO_SPIKE_TYPES_REL")))
    }
}

fn native_projects() -> bool {
    env!("MALVADO_SPIKE_NATIVE_PROJECTS") == "1"
}

fn require_lua(directory: &Path, headless: bool) -> Result<(), i32> {
    let language = project::detect(directory, native_projects()).map_err(|error| fail(2, error))?;
    match language {
        project::Language::Lua => Ok(()),
        project::Language::C if headless => {
            Err(fail(2, "Headless mode is not available for C projects"))
        }
        project::Language::Rust if headless => Err(fail(
            2,
            "--headless is only available for Lua projects; Rust owns its host loop",
        )),
        project::Language::C | project::Language::Rust => {
            Err(fail(1, "This prototype only runs or checks Lua projects"))
        }
    }
}

fn run(sdk: &Sdk, path: Option<PathBuf>, headless: bool) -> Result<i32, i32> {
    let implicit = path.is_none();
    let path = path.unwrap_or_else(|| PathBuf::from("main.lua"));
    let mut command = sdk.runner();
    if headless {
        command.arg("--headless");
    }
    if path.is_dir() {
        require_lua(&path, headless)?;
        command.current_dir(path).arg("main.lua");
    } else {
        if implicit {
            require_lua(Path::new("."), headless)?;
        }
        command.arg(path);
    }
    launch(command)
}

fn check(sdk: &Sdk, path: Option<PathBuf>) -> Result<i32, i32> {
    let directory = match path {
        Some(path) if !path.is_dir() => {
            let mut command = sdk.runner();
            command.arg("--check-lua").arg(path);
            return launch(command);
        }
        Some(path) => path,
        None => PathBuf::from("."),
    };
    require_lua(&directory, false)?;
    let mut found = false;
    let mut launch_error = None;
    let ok = project::visit_lua_files(&directory, Path::new("."), 0, &mut |path| {
        found = true;
        if launch_error.is_some() {
            return false;
        }
        let mut command = sdk.runner();
        command.current_dir(&directory).arg("--check-lua").arg(path);
        match command.status() {
            Ok(status) => status.success(),
            Err(error) => {
                launch_error = Some(launch_error_message(&command, error));
                false
            }
        }
    });
    if let Some(error) = launch_error {
        return Err(fail(1, error));
    }
    if !found {
        return Err(fail(1, "No Lua files found"));
    }
    Ok(i32::from(!ok))
}

fn launch_error_message(command: &Command, error: io::Error) -> String {
    let runner = Path::new(command.get_program());
    format!("Cannot launch {}: {error}", runner.display())
}

#[cfg(unix)]
fn launch(mut command: Command) -> Result<i32, i32> {
    use std::os::unix::process::CommandExt;

    // Replace the CLI in the same process so signals and exit status reach its caller.
    let error = command.exec();
    Err(fail(1, launch_error_message(&command, error)))
}

#[cfg(windows)]
fn launch(mut command: Command) -> Result<i32, i32> {
    command
        .status()
        .map(|status| status.code().unwrap_or(1))
        .map_err(|error| fail(1, launch_error_message(&command, error)))
}

fn fail(status: i32, message: impl std::fmt::Display) -> i32 {
    eprintln!("{message}");
    status
}

fn execute(request: Request) -> Result<i32, i32> {
    match request {
        Request::Help => println!("{USAGE}"),
        Request::Version => println!("malvado {VERSION}"),
        Request::New(path) => {
            if !project::project_path(&path) {
                return Err(fail(2, "Invalid project path"));
            }
            let types = Sdk::load().ok().and_then(|sdk| sdk.lua_types());
            project::scaffold(&path, types.as_deref()).map_err(|error| fail(1, error))?;
        }
        Request::Run { path, headless } => {
            let sdk = Sdk::load().map_err(|error| fail(1, error))?;
            return run(&sdk, path, headless);
        }
        Request::Check(path) => {
            let sdk = Sdk::load().map_err(|error| fail(1, error))?;
            return check(&sdk, path);
        }
    }
    Ok(0)
}

fn main() {
    let args: Vec<_> = env::args_os().skip(1).collect();
    let Some(request) = Request::parse(&args) else {
        process::exit(fail(2, USAGE));
    };
    match execute(request) {
        Ok(code) | Err(code) => process::exit(code),
    }
}
