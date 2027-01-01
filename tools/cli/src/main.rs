// SPDX-License-Identifier: Apache-2.0

mod cargo_project;
mod desktop_export;
mod diagnostics;
mod doctor;
mod help;
mod manifest;
mod native;
mod project;
mod publication;
mod sdk;
mod watch;
mod watch_child;

use std::env;
use std::ffi::OsString;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{self, Command, Stdio};

use project::Language;
use sdk::{HAS_ASSETS, NATIVE_PROJECTS, Sdk, VERSION};

enum Request {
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
        watch: bool,
        watch_assets: bool,
        headless: bool,
        window_mode: Option<WindowMode>,
        debug: Option<DebugSetting>,
        log_level: Option<&'static str>,
        game_args: Vec<OsString>,
    },
    Check(Option<PathBuf>),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum ParseError {
    Usage,
    RunLogLevel(&'static str),
    WindowModeHeadless,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum DebugSetting {
    Default,
    Clear,
    Mask(u32),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum WindowMode {
    Windowed,
    Borderless,
    Fullscreen,
}

impl WindowMode {
    fn as_str(self) -> &'static str {
        match self {
            Self::Windowed => "windowed",
            Self::Borderless => "borderless",
            Self::Fullscreen => "fullscreen",
        }
    }
}

impl Request {
    fn parse(args: &[OsString]) -> Result<Self, ParseError> {
        if let [command, options @ ..] = args
            && command == "run"
        {
            return Self::run_request(options);
        }
        Self::parse_other(args).ok_or(ParseError::Usage)
    }

    fn parse_other(args: &[OsString]) -> Option<Self> {
        if matches!(
            args.first().and_then(|arg| arg.to_str()),
            Some("build" | "check")
        ) && args
            .iter()
            .any(|arg| arg == "--watch" || arg == "--watch=assets")
        {
            return None;
        }
        match args {
            [flag] if flag == "--version" || flag == "-V" => Some(Self::Version),
            [command] if command == "doctor" => Some(Self::Doctor),
            [command, option, target, options @ ..]
                if command == "export"
                    && option == "--target"
                    && target == help::ANDROID_TARGET =>
            {
                // Standalone help is handled by the CLI, never by the packager.
                if options.iter().any(|arg| help::is_help(arg)) {
                    return None;
                }
                Some(Self::ExportAndroid(args[1..].to_vec()))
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
            [command, path]
                if command == "build" && !is_log_level_option(path.as_encoded_bytes()) =>
            {
                Some(Self::Build(Some(path.into())))
            }
            [command] if command == "check" => Some(Self::Check(None)),
            [command, path]
                if command == "check" && !is_log_level_option(path.as_encoded_bytes()) =>
            {
                Some(Self::Check(Some(path.into())))
            }
            _ => None,
        }
    }

    fn run_request(options: &[OsString]) -> Result<Self, ParseError> {
        let separator = options.iter().position(|option| option == "--");
        let (options, game_args) = match separator {
            Some(index) => (&options[..index], options[index + 1..].to_vec()),
            None => (options, Vec::new()),
        };
        let mut path = None;
        let mut watch = false;
        let mut watch_assets = false;
        let mut headless = false;
        let mut window_mode = None;
        let mut debug = None;
        let mut debug_seen = false;
        let mut log_level = None;
        let mut log_level_seen = false;
        let mut index = 0;
        while index < options.len() {
            let option = &options[index];
            if option == "--watch" && !watch {
                watch = true;
            } else if option == "--watch=assets" && !watch {
                watch = true;
                watch_assets = true;
            } else if option == "--headless" && !headless {
                headless = true;
            } else if let Some(mode) = option.to_str().and_then(|value| match value {
                "--windowed" => Some(WindowMode::Windowed),
                "--borderless" => Some(WindowMode::Borderless),
                "--fullscreen" => Some(WindowMode::Fullscreen),
                _ => None,
            }) {
                if window_mode.replace(mode).is_some() {
                    return Err(ParseError::Usage);
                }
            } else if option == "--no-debug" && !debug_seen {
                debug = Some(DebugSetting::Clear);
                debug_seen = true;
            } else if option == "--debug" && !debug_seen {
                debug = Some(DebugSetting::Default);
                debug_seen = true;
            } else if let Some(value) = option.to_str().and_then(|s| s.strip_prefix("--debug=")) {
                if debug_seen {
                    return Err(ParseError::Usage);
                }
                let mut mask = 0u32;
                for name in value.split(',') {
                    let bit = diagnostics::DEBUG_LAYERS
                        .iter()
                        .find_map(|&(layer, bit)| (layer == name).then_some(bit))
                        .ok_or(ParseError::Usage)?;
                    if mask & bit != 0 {
                        return Err(ParseError::Usage);
                    }
                    mask |= bit;
                }
                if mask == 0 {
                    return Err(ParseError::Usage);
                }
                debug = Some(DebugSetting::Mask(mask));
                debug_seen = true;
            } else if option == "--log-level" {
                if log_level_seen {
                    return Err(ParseError::RunLogLevel(
                        "--log-level may only be specified once",
                    ));
                }
                if index + 1 >= options.len() {
                    return Err(ParseError::RunLogLevel(
                        "--log-level requires a value: trace, debug, info, warn, error, or off",
                    ));
                }
                index += 1;
                let level = options[index]
                    .to_str()
                    .and_then(parse_log_level)
                    .ok_or(ParseError::RunLogLevel(
                        "invalid --log-level value; expected trace, debug, info, warn, error, or off",
                    ))?;
                log_level = Some(level);
                log_level_seen = true;
            } else if let Some(value) = option.as_encoded_bytes().strip_prefix(b"--log-level=") {
                if log_level_seen {
                    return Err(ParseError::RunLogLevel(
                        "--log-level may only be specified once",
                    ));
                }
                let level = std::str::from_utf8(value)
                    .ok()
                    .and_then(parse_log_level)
                    .ok_or(ParseError::RunLogLevel(
                        "invalid --log-level value; expected trace, debug, info, warn, error, or off",
                    ))?;
                log_level = Some(level);
                log_level_seen = true;
            } else if option.as_encoded_bytes().starts_with(b"-") || path.is_some() {
                return Err(ParseError::Usage);
            } else {
                path = Some(option.into());
            }
            index += 1;
        }
        if (window_mode.is_some() || watch_assets) && headless {
            return Err(ParseError::WindowModeHeadless);
        }
        Ok(Self::Run {
            path,
            watch,
            watch_assets,
            headless,
            window_mode,
            debug,
            log_level,
            game_args,
        })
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

fn parse_log_level(value: &str) -> Option<&'static str> {
    diagnostics::LOG_LEVELS
        .into_iter()
        .find(|&level| level == value)
}

fn is_log_level_option(bytes: &[u8]) -> bool {
    bytes == b"--log-level" || bytes.starts_with(b"--log-level=")
}

fn detect(directory: &Path) -> Result<Language, i32> {
    manifest::Loaded::resolve(directory)
        .map(|(_, language)| language)
        .map_err(|error| fail(2, error))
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

struct RunOptions<'a> {
    headless: bool,
    window_mode: Option<WindowMode>,
    debug: Option<DebugSetting>,
    log_level: Option<&'a str>,
    game_args: &'a [OsString],
}

fn run(
    sdk: &Sdk,
    path: Option<PathBuf>,
    watch: bool,
    watch_assets: bool,
    options: RunOptions<'_>,
) -> Result<i32, i32> {
    let RunOptions {
        headless,
        window_mode,
        debug,
        log_level,
        game_args,
    } = options;
    let implicit = path.is_none();
    let path = path.unwrap_or_else(|| PathBuf::from("main.lua"));
    let (directory, script) = if path.is_dir() {
        (Some(path.as_path()), Path::new("main.lua"))
    } else {
        (None, path.as_path())
    };
    if window_mode.is_some() && headless {
        return Err(fail(
            2,
            "Window mode options require a graphical Lua game; remove --headless",
        ));
    }
    if (window_mode.is_some() || watch_assets) && !sdk::DESKTOP_GLFW {
        return Err(fail(
            2,
            if watch_assets {
                "--watch=assets requires an installed graphical desktop SDK"
            } else {
                "Window mode options require an installed graphical SDK"
            },
        ));
    }
    if watch {
        let project_root = directory.map(Path::to_path_buf).unwrap_or_else(|| {
            script
                .parent()
                .filter(|p| !p.as_os_str().is_empty())
                .unwrap_or(Path::new("."))
                .to_path_buf()
        });
        return watch::run(
            sdk,
            &project_root,
            script,
            directory.is_some() || implicit,
            watch_assets,
            options,
        );
    }
    let startup_manifest = if let Some(root) =
        directory.or_else(|| implicit.then(|| Path::new(".")))
    {
        let (loaded, selected_language) =
            manifest::Loaded::resolve(root).map_err(|error| fail(2, error))?;
        match selected_language {
            Language::Lua => {}
            Language::C if log_level.is_some() => {
                return Err(fail(
                    2,
                    "CLI log-level overrides are only supported for Lua; use mv_diagnostic_set_level(context, level). MALVADO_LOG_LEVEL only configures the graphics backend logger",
                ));
            }
            Language::Rust if log_level.is_some() => {
                return Err(fail(
                    2,
                    "CLI log-level overrides are only supported for Lua; use Game::set_log_level(level). MALVADO_LOG_LEVEL only configures the graphics backend logger",
                ));
            }
            Language::C if debug.is_some() => {
                return Err(fail(
                    2,
                    "CLI debug overrides are only supported for Lua; configure debug layers in C game code",
                ));
            }
            Language::C if headless => {
                return Err(fail(2, "Headless mode is not available for C projects"));
            }
            Language::C if window_mode.is_some() => {
                return Err(fail(
                    2,
                    "CLI window mode overrides are only supported for Lua; configure window mode in C game code",
                ));
            }
            Language::C => {
                return native::run(sdk, root, game_args).map_err(|error| fail(1, error));
            }
            Language::Rust if debug.is_some() => {
                return Err(fail(
                    2,
                    "CLI debug overrides are only supported for Lua; configure debug layers with Game::set_debug",
                ));
            }
            Language::Rust if headless => {
                return Err(fail(
                    2,
                    "--headless is only available for Lua projects; Rust owns its host loop",
                ));
            }
            Language::Rust if window_mode.is_some() => {
                return Err(fail(
                    2,
                    "CLI window mode overrides are only supported for Lua; configure window mode in Rust game code",
                ));
            }
            Language::Rust => {
                return cargo_project::run(sdk, root, game_args).map_err(|error| fail(1, error));
            }
        }
        loaded
    } else {
        explicit_script_manifest(script)?
    };
    launch(
        lua_launch_command(
            sdk,
            LaunchOptions {
                startup_manifest: startup_manifest.as_ref(),
                directory,
                script,
                implicit,
                headless,
                window_mode,
                debug,
                log_level,
                game_args,
                watch_gate: false,
                watch_asset_root: None,
            },
        )
        .map_err(|error| fail(2, error))?,
    )
}

fn lua_launch_command(sdk: &Sdk, options: LaunchOptions<'_>) -> Result<Command, String> {
    let LaunchOptions {
        startup_manifest,
        directory,
        script,
        implicit,
        headless,
        window_mode,
        debug,
        log_level,
        game_args,
        watch_gate,
        watch_asset_root,
    } = options;
    let mut command = sdk.runner();
    if let Some(loaded) = &startup_manifest {
        let root = sdk::canonical_path(&loaded.root).map_err(|error| error.to_string())?;
        let mut argument = OsString::from("--project-root=");
        argument.push(root);
        command.arg(argument);
    }
    if let Some(root) = watch_asset_root {
        let mut argument = OsString::from("--watch-assets-root=");
        argument.push(root);
        command.arg(argument);
    }
    if headless {
        command.arg("--headless");
    }
    if let Some(mode) = window_mode {
        command.arg(format!("--authoring-window-mode={}", mode.as_str()));
    }
    if let Some(setting) = debug {
        // The named preset is resolved by the native companion, which owns its value.
        let value = match setting {
            DebugSetting::Default => "default".to_owned(),
            DebugSetting::Clear => "clear".to_owned(),
            DebugSetting::Mask(mask) => format!("mask:{mask}"),
        };
        command.arg(format!("--authoring-debug={value}"));
    }
    if let Some(level) = log_level {
        command.arg(format!("--authoring-log-level={level}"));
    } else if let Some(level) = startup_manifest
        .as_ref()
        .and_then(|loaded| loaded.manifest.logging.as_ref())
        .and_then(|logging| logging.level.as_deref())
    {
        command.arg(format!("--authoring-log-level={level}"));
    }
    if let Some(loaded) = &startup_manifest {
        command.arg(format!("--project-startup={}", loaded.startup_packet(true)));
    }
    if let Some(directory) = directory {
        command.current_dir(directory);
    }
    command.arg(
        startup_manifest
            .as_ref()
            .and_then(|loaded| loaded.entry.as_deref())
            .filter(|_| directory.is_some() || implicit)
            .unwrap_or(script),
    );
    if watch_gate {
        command.arg("--watch-startup-gate");
    }
    if !game_args.is_empty() {
        command.arg("--").args(game_args);
    }
    Ok(command)
}

pub(crate) struct LaunchOptions<'a> {
    pub(crate) startup_manifest: Option<&'a manifest::Loaded>,
    pub(crate) directory: Option<&'a Path>,
    pub(crate) script: &'a Path,
    pub(crate) implicit: bool,
    pub(crate) headless: bool,
    pub(crate) window_mode: Option<WindowMode>,
    pub(crate) debug: Option<DebugSetting>,
    pub(crate) log_level: Option<&'a str>,
    pub(crate) game_args: &'a [OsString],
    pub(crate) watch_gate: bool,
    pub(crate) watch_asset_root: Option<&'a Path>,
}

fn explicit_script_manifest(script: &Path) -> Result<Option<manifest::Loaded>, i32> {
    let parent = script
        .parent()
        .filter(|p| !p.as_os_str().is_empty())
        .unwrap_or(Path::new("."));
    let loaded = manifest::Loaded::resolve_script(parent).map_err(|error| fail(2, error))?;
    match loaded {
        Some((_, Language::C | Language::Rust)) => Err(fail(
            2,
            "An explicit Lua script cannot use a native project manifest",
        )),
        Some((manifest, Language::Lua)) => Ok(Some(manifest)),
        None => Ok(None),
    }
}

fn check(sdk: &Sdk, path: Option<PathBuf>) -> Result<i32, i32> {
    let directory = match path {
        Some(path) if !path.is_dir() => {
            explicit_script_manifest(&path)?;
            let mut command = sdk.runner();
            command.arg("--check-lua").arg(path);
            return launch(command);
        }
        Some(path) => path,
        None => PathBuf::from("."),
    };
    let (_, language) = manifest::Loaded::resolve(&directory).map_err(|error| fail(2, error))?;
    match language {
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
        if for_export {
            // Keep stdout for the export result; syntax errors still go to stderr.
            command.stdout(Stdio::null());
        }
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
    export.validate_arguments().map_err(|error| {
        fail(
            2,
            format!("{error}. Run 'malvado export --app --help' for usage."),
        )
    })?;
    export.validate_host().map_err(|error| fail(1, error))?;
    let directory = sdk::canonical_path(Path::new(".")).map_err(|error| fail(1, error))?;
    let (loaded, language) =
        manifest::Loaded::resolve(&directory).map_err(|error| fail(2, error))?;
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
        .publish(
            &sdk,
            &directory,
            language,
            loaded.as_ref(),
            binary.as_deref(),
        )
        .map_err(|error| fail(1, error))?;
    Ok(0)
}

fn export_android(arguments: Vec<OsString>) -> Result<i32, i32> {
    let directory = sdk::canonical_path(Path::new(".")).map_err(|error| fail(1, error))?;
    let (loaded, language) =
        manifest::Loaded::resolve(&directory).map_err(|error| fail(2, error))?;
    validate_android_window_mode(loaded.as_ref()).map_err(|error| fail(2, error))?;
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
        .args(&arguments)
        .arg("--project-language")
        .arg(match language {
            Language::Lua => "lua",
            Language::C => "c",
            Language::Rust => "rust",
        });
    if matches!(language, Language::Lua) {
        let entry = loaded
            .as_ref()
            .and_then(|loaded| loaded.entry.as_deref())
            .unwrap_or(Path::new("main.lua"));
        if entry.as_os_str().as_encoded_bytes().len() > 1023 {
            return Err(fail(
                2,
                "project.entry: Android export paths must be at most 1023 UTF-8 bytes",
            ));
        }
        command.arg("--project-entry").arg(entry);
        if let Some(loaded) = &loaded {
            command
                .arg("--project-startup")
                .arg(loaded.startup_packet(false));
        }
    }
    if matches!(language, Language::C | Language::Rust)
        && let Some(loaded) = &loaded
    {
        command.arg("--project-info").arg(loaded.game_info_packet());
    }
    if let Some(directory) = loaded
        .as_ref()
        .and_then(|loaded| loaded.manifest.assets.as_ref())
        .and_then(|assets| assets.directory.as_deref())
    {
        command.arg("--project-assets").arg(directory);
    }
    if let Some(manifest) = loaded
        .as_ref()
        .and_then(|loaded| loaded.manifest.project.as_ref())
    {
        for (option, value) in [
            ("--id", manifest.id.as_deref()),
            ("--title", manifest.name.as_deref()),
            ("--version-name", manifest.version.as_deref()),
        ] {
            let explicitly_set = arguments.iter().any(|argument| {
                argument == option
                    || argument
                        .as_encoded_bytes()
                        .starts_with(format!("{option}=").as_bytes())
            });
            if !explicitly_set && let Some(value) = value {
                command.arg(option).arg(value);
            }
        }
    }
    command
        // The internal option must identify this CLI even if it was also supplied by a caller.
        .args(["--engine-version", VERSION]);
    command
        .status()
        .map(|status| status.code().unwrap_or(1))
        .map_err(|error| fail(127, launch_error_message(&command, error)))
}

fn validate_android_window_mode(loaded: Option<&manifest::Loaded>) -> Result<(), String> {
    if loaded
        .and_then(|loaded| loaded.manifest.window.as_ref())
        .and_then(|window| window.mode.as_deref())
        .is_some_and(|mode| mode != "windowed")
    {
        return Err("Android export does not support authored non-windowed modes yet; set window.mode = 'windowed' or omit it".to_owned());
    }
    if loaded
        .and_then(|loaded| loaded.manifest.window.as_ref())
        .and_then(|window| window.resizable)
        == Some(false)
    {
        return Err("Android export does not support window.resizable = false".to_owned());
    }
    if loaded.is_some_and(|loaded| {
        loaded
            .manifest
            .game
            .as_ref()
            .is_some_and(|game| game.width.is_some())
    }) {
        return Err("Android export does not support virtual game resolutions yet; remove game.width and game.height".to_owned());
    }
    Ok(())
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
        Request::Version => println!("malvado {VERSION}"),
        Request::Doctor => {
            doctor::report();
            if let Some((loaded, _)) = manifest::Loaded::resolve_present(Path::new("."), false)
                .map_err(|error| fail(2, error))?
            {
                println!("Project manifest: {} (schema 1)", loaded.path.display());
            }
        }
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
                return Err(fail(
                    2,
                    "Invalid project path. Run 'malvado new --help' for usage.",
                ));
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
        Request::Run {
            path,
            watch,
            watch_assets,
            headless,
            window_mode,
            debug,
            log_level,
            game_args,
        } => {
            let sdk = Sdk::load().map_err(|error| fail(1, error))?;
            return run(
                &sdk,
                path,
                watch,
                watch_assets,
                RunOptions {
                    headless,
                    window_mode,
                    debug,
                    log_level,
                    game_args: &game_args,
                },
            );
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
    let help_args = if args.first().is_some_and(|arg| arg == "run") {
        args.split(|arg| arg == "--").next().unwrap_or(&args)
    } else {
        &args
    };
    if let Some(page) = help::dispatch(help_args) {
        match page {
            Ok(text) => println!("{text}"),
            Err(message) => process::exit(fail(2, message)),
        }
        return;
    }
    let request = match Request::parse(&args) {
        Ok(request) => request,
        Err(ParseError::Usage) => process::exit(fail(2, help::hint(&args))),
        Err(ParseError::RunLogLevel(message)) => process::exit(fail(
            2,
            format!("{message}. Run 'malvado run --help' for usage."),
        )),
        Err(ParseError::WindowModeHeadless) => process::exit(fail(
            2,
            "Window mode options and --watch=assets require a graphical Lua game; remove --headless or omit the incompatible option",
        )),
    };
    match execute(request) {
        Ok(code) | Err(code) => process::exit(code),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn args(values: &[&str]) -> Vec<OsString> {
        values.iter().map(OsString::from).collect()
    }

    #[test]
    fn run_debug_options_are_exact_and_exclusive() {
        assert!(matches!(
            Request::parse(&args(&["run", "--debug"])),
            Ok(Request::Run {
                debug: Some(DebugSetting::Default),
                ..
            })
        ));
        assert!(matches!(
            Request::parse(&args(&["run", "--debug=fps,colliders", "my game.lua"])),
            Ok(Request::Run {
                path: Some(_),
                debug: Some(DebugSetting::Mask(5)),
                ..
            })
        ));
        assert!(matches!(
            Request::parse(&args(&["run", "--no-debug"])),
            Ok(Request::Run {
                debug: Some(DebugSetting::Clear),
                ..
            })
        ));
        for invalid in [
            "--debug=",
            "--debug,",
            "--debug=fps,",
            "--debug=fps,fps",
            "--debug=unknown",
        ] {
            assert!(
                Request::parse(&args(&["run", invalid])).is_err(),
                "{invalid}"
            );
        }
        assert!(Request::parse(&args(&["run", "--debug", "--no-debug"])).is_err());
        assert!(Request::parse(&args(&["run", "--debug=fps", "--debug=stats"])).is_err());
    }

    #[test]
    fn asset_watch_is_opt_in_and_requires_graphics() {
        assert!(matches!(
            Request::parse(&args(&["run", "--watch=assets", "game"])),
            Ok(Request::Run {
                watch: true,
                watch_assets: true,
                ..
            })
        ));
        assert!(matches!(
            Request::parse(&args(&["run", "--watch", "game"])),
            Ok(Request::Run {
                watch: true,
                watch_assets: false,
                ..
            })
        ));
        assert!(matches!(
            Request::parse(&args(&["run", "--watch=assets", "--headless"])),
            Err(ParseError::WindowModeHeadless)
        ));
        assert!(Request::parse(&args(&["run", "--watch", "--watch=assets"])).is_err());
    }

    #[test]
    fn cli_and_manifest_use_native_debug_bits() {
        // Expected values are the native ABI in malvado.h, independent of help order.
        for (layer, bit) in [
            ("fps", 1),
            ("stats", 2),
            ("colliders", 4),
            ("world", 8),
            ("bounds", 16),
            ("pivots", 32),
            ("process_ids", 64),
        ] {
            assert!(
                matches!(
                    Request::parse(&args(&["run", &format!("--debug={layer}")])),
                    Ok(Request::Run { debug: Some(DebugSetting::Mask(mask)), .. }) if mask == bit
                ),
                "{layer}"
            );
            for enabled in [true, false] {
                let loaded = manifest::Loaded {
                    manifest: toml::from_str(&format!("[debug]\n{layer}={enabled}")).unwrap(),
                    path: PathBuf::from("malvado.toml"),
                    root: PathBuf::from("."),
                    entry: None,
                };
                let active = if enabled { bit } else { 0 };
                assert_eq!(
                    loaded.startup_packet(true),
                    format!("v1;d=0,{bit},{active}"),
                    "{layer}"
                );
                assert_eq!(loaded.startup_packet(false), "v1");
            }
        }
    }

    #[test]
    fn normal_and_watch_launches_packet_game_resolution_and_cli_window_override() {
        let root = std::env::temp_dir().join(format!("malvado-launch-packet-{}", process::id()));
        let _ = std::fs::remove_dir_all(&root);
        std::fs::create_dir_all(&root).unwrap();
        std::fs::write(root.join("main.lua"), "return {}\n").unwrap();
        std::fs::write(
            root.join("malvado.toml"),
            "[project]\nlanguage='lua'\n[window]\nmode='fullscreen'\n[game]\nwidth=160\nheight=90\nscale_mode='fit'\n",
        )
        .unwrap();
        let loaded = manifest::Loaded::read(&root).unwrap().unwrap();
        let sdk = Sdk::locate().unwrap();
        for watch_gate in [false, true] {
            let command = lua_launch_command(
                &sdk,
                LaunchOptions {
                    startup_manifest: Some(&loaded),
                    directory: Some(&root),
                    script: Path::new("main.lua"),
                    implicit: true,
                    headless: false,
                    window_mode: Some(WindowMode::Windowed),
                    debug: None,
                    log_level: None,
                    game_args: &[],
                    watch_gate,
                    watch_asset_root: None,
                },
            )
            .unwrap();
            let arguments: Vec<_> = command
                .get_args()
                .map(|value| value.to_string_lossy().into_owned())
                .collect();
            assert!(
                arguments
                    .iter()
                    .any(|arg| arg == "--authoring-window-mode=windowed")
            );
            assert!(
                arguments
                    .iter()
                    .any(|arg| arg == "--project-startup=v1;m=fullscreen;q=160,90,f")
            );
            assert_eq!(
                arguments.iter().any(|arg| arg == "--watch-startup-gate"),
                watch_gate
            );
        }
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn asset_watch_metadata_precedes_forwarded_game_arguments() {
        let root = std::env::temp_dir().join(format!("malvado-watch-assets-{}", process::id()));
        std::fs::create_dir_all(&root).unwrap();
        let sdk = Sdk::locate().unwrap();
        let game_args = args(&["--watch-assets-root=game-value", "plain-value"]);
        let command = lua_launch_command(
            &sdk,
            LaunchOptions {
                startup_manifest: None,
                directory: Some(&root),
                script: Path::new("main.lua"),
                implicit: true,
                headless: false,
                window_mode: None,
                debug: None,
                log_level: None,
                game_args: &game_args,
                watch_gate: false,
                watch_asset_root: Some(&root),
            },
        )
        .unwrap();
        let arguments: Vec<_> = command
            .get_args()
            .map(|value| value.to_string_lossy().into_owned())
            .collect();
        let metadata = arguments
            .iter()
            .position(|arg| arg.starts_with("--watch-assets-root="))
            .unwrap();
        let separator = arguments.iter().position(|arg| arg == "--").unwrap();
        assert!(metadata < separator);
        assert_eq!(
            &arguments[separator + 1..],
            &["--watch-assets-root=game-value", "plain-value"]
        );
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn run_log_level_options_are_exact_and_preserve_paths() {
        for level in ["trace", "debug", "info", "warn", "error", "off"] {
            for option in ["--log-level", "--log-level="] {
                let parsed = if option.ends_with('=') {
                    Request::parse(&args(&["run", &format!("{option}{level}")]))
                } else {
                    Request::parse(&args(&["run", option, level]))
                };
                assert!(
                    matches!(
                        parsed,
                        Ok(Request::Run {
                            log_level: Some(_),
                            ..
                        })
                    ),
                    "{level}"
                );
            }
        }
        assert!(matches!(
            Request::parse(&args(&["run", "--headless", "--debug=fps", "--log-level", "info", "my game/main.lua"])),
            Ok(Request::Run { path: Some(path), headless: true, debug: Some(DebugSetting::Mask(1)), log_level: Some("info"), .. }) if path == Path::new("my game/main.lua")
        ));
        for invalid in [
            args(&["run", "--log-level"]),
            args(&["run", "--log-level="]),
            args(&["run", "--log-level", "INFO"]),
            args(&["run", "--log-level", "verbose"]),
            args(&["run", "--log-level", "info", "--log-level=warn"]),
        ] {
            assert!(Request::parse(&invalid).is_err(), "{invalid:?}");
        }
        for invalid in [
            args(&["run", "--log-level"]),
            args(&["run", "--log-level="]),
            args(&["run", "--log-level", "info", "--log-level=warn"]),
        ] {
            assert!(matches!(
                Request::parse(&invalid),
                Err(ParseError::RunLogLevel(_))
            ));
        }
        #[cfg(unix)]
        {
            use std::os::unix::ffi::OsStringExt;
            let invalid_level = OsString::from_vec([b"--log-level=".as_slice(), &[0xff]].concat());
            assert!(matches!(
                Request::parse(&[OsString::from("run"), invalid_level]),
                Err(ParseError::RunLogLevel(_))
            ));
        }
        for form in ["--log-level", "--log-level=debug"] {
            assert!(matches!(
                Request::parse(&args(&["build", form])),
                Err(ParseError::Usage)
            ));
            assert!(matches!(
                Request::parse(&args(&["check", form])),
                Err(ParseError::Usage)
            ));
            assert!(matches!(
                Request::parse(&args(&["build", &format!("./{form}")])),
                Ok(Request::Build(Some(path))) if path == PathBuf::from(format!("./{form}"))
            ));
            assert!(matches!(
                Request::parse(&args(&["check", &format!("./{form}")])),
                Ok(Request::Check(Some(path))) if path == PathBuf::from(format!("./{form}"))
            ));
        }
    }

    #[test]
    fn run_watch_flag_is_unique_and_keeps_path() {
        assert!(matches!(Request::parse(&args(&["run", "--watch", "game"])),
            Ok(Request::Run { watch: true, path: Some(path), .. }) if path == Path::new("game")));
        assert!(Request::parse(&args(&["run", "--watch", "--watch"])).is_err());
        assert!(Request::parse(&args(&["check", "--watch"])).is_err());
        assert!(Request::parse(&args(&["build", "--watch"])).is_err());
    }

    #[test]
    fn run_window_mode_options_are_unique_and_usable_with_watch() {
        for (option, mode) in [
            ("--windowed", WindowMode::Windowed),
            ("--borderless", WindowMode::Borderless),
            ("--fullscreen", WindowMode::Fullscreen),
        ] {
            assert!(matches!(
                Request::parse(&args(&["run", option, "game"])),
                Ok(Request::Run { window_mode: Some(value), path: Some(path), .. })
                    if value == mode && path == Path::new("game")
            ));
            assert!(matches!(
                Request::parse(&args(&["run", "--watch", option, "game"])),
                Ok(Request::Run { watch: true, window_mode: Some(value), .. }) if value == mode
            ));
        }
        for invalid in [
            args(&["run", "--windowed", "--windowed"]),
            args(&["run", "--windowed", "--borderless"]),
            args(&["run", "--fullscreen", "--headless"]),
            args(&["run", "--window-mode=fullscreen"]),
        ] {
            assert!(Request::parse(&invalid).is_err(), "{invalid:?}");
        }
        let text = help::dispatch(&args(&["run", "--help"])).unwrap().unwrap();
        assert!(
            text.contains("--windowed")
                && text.contains("--borderless")
                && text.contains("--fullscreen")
        );
    }

    #[test]
    fn android_export_accepts_only_windowed_authored_mode() {
        assert!(validate_android_window_mode(None).is_ok());
        for mode in ["windowed", "borderless", "fullscreen"] {
            let loaded = manifest::Loaded {
                manifest: toml::from_str(&format!("[window]\nmode='{mode}'")).unwrap(),
                path: PathBuf::from("malvado.toml"),
                root: PathBuf::from("."),
                entry: None,
            };
            assert_eq!(
                validate_android_window_mode(Some(&loaded)).is_ok(),
                mode == "windowed",
                "{mode}"
            );
        }
        let loaded = manifest::Loaded {
            manifest: toml::from_str("[game]\nwidth=320\nheight=200").unwrap(),
            path: PathBuf::from("malvado.toml"),
            root: PathBuf::from("."),
            entry: None,
        };
        assert!(
            validate_android_window_mode(Some(&loaded))
                .unwrap_err()
                .contains("virtual game resolutions")
        );
        let loaded = manifest::Loaded {
            manifest: toml::from_str("[window]\nresizable=false").unwrap(),
            path: PathBuf::from("malvado.toml"),
            root: PathBuf::from("."),
            entry: None,
        };
        assert!(
            validate_android_window_mode(Some(&loaded))
                .unwrap_err()
                .contains("resizable")
        );
    }

    #[test]
    fn run_separator_preserves_game_arguments_and_ends_option_parsing() {
        let parsed = Request::parse(&args(&[
            "run",
            "--headless",
            "game",
            "--",
            "--help",
            "--watch",
            "--watch-startup-gate",
            "",
            "two words",
            "*;$(x)",
            "🚀",
        ]))
        .unwrap();
        assert!(matches!(parsed, Request::Run {
            headless: true,
            watch: false,
            game_args,
            ..
        } if game_args == args(&["--help", "--watch", "--watch-startup-gate", "", "two words", "*;$(x)", "🚀"])));
        assert!(matches!(
            Request::parse(&args(&["run", "--watch", "game", "--", "--watch"])),
            Ok(Request::Run { watch: true, game_args, .. }) if game_args == args(&["--watch"])
        ));
        assert!(matches!(
            Request::parse(&args(&["run", "--", "--headless", "game"])),
            Ok(Request::Run { game_args, .. }) if game_args == args(&["--headless", "game"])
        ));
    }
}
