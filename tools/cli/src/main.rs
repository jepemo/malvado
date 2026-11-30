// SPDX-License-Identifier: Apache-2.0

mod cargo_project;
mod desktop_export;
mod doctor;
mod native;
mod project;
mod publication;
mod sdk;

use std::env;
use std::ffi::OsString;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{self, Command};

use project::Language;
use sdk::{HAS_ASSETS, NATIVE_PROJECTS, Sdk, VERSION};

fn usage() -> String {
    let fpg = if HAS_ASSETS {
        "  fpg-export [--transparent-zero] INPUT OUTPUT  Export FPG to PNG and JSON\n"
    } else {
        ""
    };
    format!(
        "Usage: malvado COMMAND [OPTIONS]\n\n  new [--lang lua|c|rust] PATH  Create a project\n  build [PATH]  Build a C or Rust project\n  run [--headless] [PATH]  Run a game\n  check [PATH]  Check Lua syntax or a C/Rust project\n  export [PATH]  Export a game for this host\n  export --target android-arm64 --format apk|aab [--release] --runtime-sdk SDK --android-sdk SDK --output FILE\n  export --app [--id ID] [PATH]  Export a macOS app\n{fpg}  doctor  Show runtime capabilities\n  --version  Show the version"
    )
}

enum Request {
    Help,
    Version,
    Doctor,
    Export(desktop_export::Export),
    ExportAndroid(Vec<OsString>),
    Fpg {
        input: PathBuf,
        output: PathBuf,
        transparent: bool,
    },
    New {
        path: PathBuf,
        language: Language,
    },
    Build(Option<PathBuf>),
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
            [command] if command == "doctor" => Some(Self::Doctor),
            [command, target, options @ ..] if command == "export" && target == "--target" => {
                let mut arguments = vec![target.clone()];
                arguments.extend_from_slice(options);
                Some(Self::ExportAndroid(arguments))
            }
            [command, options @ ..] if command == "export" => {
                desktop_export::Export::parse(options).map(Self::Export)
            }
            [command, input, output] if HAS_ASSETS && command == "fpg-export" => {
                Self::fpg(input, output, false)
            }
            [command, flag, input, output]
                if HAS_ASSETS && command == "fpg-export" && flag == "--transparent-zero" =>
            {
                Self::fpg(input, output, true)
            }
            [command, path] if command == "new" && !path.as_encoded_bytes().starts_with(b"-") => {
                Some(Self::New {
                    path: path.into(),
                    language: Language::Lua,
                })
            }
            [command, flag, language, path] if command == "new" && flag == "--lang" => {
                let language = match language.to_str() {
                    Some("lua") => Language::Lua,
                    Some("c") => Language::C,
                    Some("rust") => Language::Rust,
                    _ => return None,
                };
                Some(Self::New {
                    path: path.into(),
                    language,
                })
            }
            [command] if command == "build" => Some(Self::Build(None)),
            [command, path] if command == "build" => Some(Self::Build(Some(path.into()))),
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

    fn fpg(input: &OsString, output: &OsString, transparent: bool) -> Option<Self> {
        if input.as_encoded_bytes().starts_with(b"-") || output.as_encoded_bytes().starts_with(b"-")
        {
            return None;
        }
        Some(Self::Fpg {
            input: input.into(),
            output: output.into(),
            transparent,
        })
    }
}

fn detect(directory: &Path) -> Result<Language, i32> {
    project::detect(directory, NATIVE_PROJECTS).map_err(|error| fail(2, error))
}

fn build_c(sdk: &Sdk, directory: &Path) -> Result<i32, i32> {
    native::build(sdk, directory)
        .map(|_| 0)
        .map_err(|error| fail(1, error))
}

fn build_rust(sdk: &Sdk, directory: &Path, action: cargo_project::Action) -> Result<i32, i32> {
    cargo_project::build(sdk, directory, action)
        .map(|_| 0)
        .map_err(|error| fail(1, error))
}

fn run(sdk: &Sdk, path: Option<PathBuf>, headless: bool) -> Result<i32, i32> {
    let implicit = path.is_none();
    let path = path.unwrap_or_else(|| PathBuf::from("main.lua"));
    let (directory, script) = if path.is_dir() {
        (Some(path.as_path()), Path::new("main.lua"))
    } else {
        (None, path.as_path())
    };
    if let Some(root) = directory.or_else(|| implicit.then(|| Path::new("."))) {
        match detect(root)? {
            Language::Lua => {}
            Language::C if headless => {
                return Err(fail(2, "Headless mode is not available for C projects"));
            }
            Language::C => return native::run(sdk, root).map_err(|error| fail(1, error)),
            Language::Rust if headless => {
                return Err(fail(
                    2,
                    "--headless is only available for Lua projects; Rust owns its host loop",
                ));
            }
            Language::Rust => return cargo_project::run(sdk, root).map_err(|error| fail(1, error)),
        }
    }
    let mut command = sdk.runner();
    if headless {
        command.arg("--headless");
    }
    if let Some(directory) = directory {
        command.current_dir(directory);
    }
    command.arg(script);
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
    match detect(&directory)? {
        Language::Lua => {}
        Language::C => return build_c(sdk, &directory),
        Language::Rust => return build_rust(sdk, &directory, cargo_project::Action::Check),
    }
    check_lua_tree(sdk, &directory, false)
}

fn check_lua_tree(sdk: &Sdk, directory: &Path, for_export: bool) -> Result<i32, i32> {
    let mut found = false;
    let mut launch_error = None;
    let ok = project::visit_lua_files(directory, Path::new("."), 0, for_export, &mut |path| {
        found = true;
        if launch_error.is_some() {
            return false;
        }
        let mut command = sdk.runner();
        command.current_dir(directory).arg("--check-lua").arg(path);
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

fn export_desktop(export: desktop_export::Export) -> Result<i32, i32> {
    export.validate_host().map_err(|error| fail(1, error))?;
    let directory = sdk::canonical_path(Path::new(".")).map_err(|error| fail(1, error))?;
    let language = detect(&directory)?;
    let sdk = Sdk::load().map_err(|error| fail(1, error))?;
    let binary = match language {
        Language::Lua => {
            if check_lua_tree(&sdk, &directory, true)? != 0 {
                return Err(1);
            }
            None
        }
        Language::C => {
            let built = native::build(&sdk, &directory).map_err(|error| fail(1, error))?;
            Some(native::binary(&built))
        }
        Language::Rust => {
            Some(cargo_project::binary(&sdk, &directory).map_err(|error| fail(1, error))?)
        }
    };
    export
        .publish(&sdk, &directory, language, binary.as_deref())
        .map_err(|error| fail(1, error))?;
    Ok(0)
}

fn export_android(arguments: Vec<OsString>) -> Result<i32, i32> {
    let directory = sdk::canonical_path(Path::new(".")).map_err(|error| fail(1, error))?;
    let language = detect(&directory)?;
    let sdk = Sdk::load().map_err(|error| fail(1, error))?;
    if matches!(language, Language::Lua) && check_lua_tree(&sdk, &directory, true)? != 0 {
        return Err(1);
    }
    if !NATIVE_PROJECTS {
        return Err(fail(
            1,
            "Android export requires an installed graphical SDK",
        ));
    }
    if cfg!(windows) {
        return Err(fail(1, "Android export authoring requires macOS or Linux"));
    }
    let packager = sdk
        .android_packager()
        .ok_or_else(|| fail(1, "Android export requires an installed graphical SDK"))?;
    let mut command = Command::new("python3");
    command
        .current_dir(directory)
        .env("RUSTUP_AUTO_INSTALL", "0")
        .arg(packager)
        .args(arguments)
        // The internal option must identify this CLI even if it was also supplied by a caller.
        .args(["--engine-version", VERSION]);
    command
        .status()
        .map(|status| status.code().unwrap_or(1))
        .map_err(|error| fail(127, launch_error_message(&command, error)))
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
        Request::Help => println!("{}", usage()),
        Request::Version => println!("malvado {VERSION}"),
        Request::Doctor => doctor::report(),
        Request::Export(options) => return export_desktop(options),
        Request::ExportAndroid(options) => return export_android(options),
        Request::Fpg {
            input,
            output,
            transparent,
        } => {
            let sdk = Sdk::load().map_err(|error| fail(1, error))?;
            let mut command = sdk.runner();
            command
                .arg("--fpg-export")
                .arg(if transparent { "1" } else { "0" })
                .arg(input)
                .arg(output);
            return launch(command);
        }
        Request::New { path, language } => {
            if !project::project_path(&path) {
                return Err(fail(2, "Invalid project path"));
            }
            match language {
                Language::Lua => {
                    let types = Sdk::load().ok().and_then(|sdk| sdk.lua_types());
                    project::scaffold_lua(&path, types.as_deref())
                }
                Language::C => project::scaffold_c(&path),
                Language::Rust => Sdk::load().and_then(|sdk| cargo_project::scaffold(&sdk, &path)),
            }
            .map_err(|error| fail(1, error))?;
        }
        Request::Build(path) => {
            let directory = path.as_deref().unwrap_or_else(|| Path::new("."));
            let language = detect(directory)?;
            let sdk = Sdk::load().map_err(|error| fail(1, error))?;
            return match language {
                Language::Rust => build_rust(&sdk, directory, cargo_project::Action::Build),
                Language::C | Language::Lua => build_c(&sdk, directory),
            };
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
        process::exit(fail(2, usage()));
    };
    match execute(request) {
        Ok(code) | Err(code) => process::exit(code),
    }
}
