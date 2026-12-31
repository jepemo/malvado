// SPDX-License-Identifier: Apache-2.0

use std::ffi::{OsStr, OsString};
use std::fmt::Write as _;

use crate::diagnostics::{DEBUG_LAYERS, LOG_LEVELS};
use crate::sdk::{HAS_ASSETS, NATIVE_PROJECTS};

pub(crate) const ANDROID_TARGET: &str = "android-arm64";

struct Topic {
    name: &'static str,
    description: &'static str,
    details: &'static str,
}

const TOPICS: &[Topic] = &[
    Topic {
        name: "new",
        description: "Create a game project",
        details: "Usage: malvado new [OPTIONS] PATH

Arguments:
  PATH                New project directory (must not exist)

Options:
  --lang <LANG>       lua, c, or rust [default: lua]; put before PATH
  -h, --help          Show help

Rust scaffolding requires an installed graphical SDK.

Examples:
  malvado new my-game
  malvado new --lang c my-game",
    },
    Topic {
        name: "run",
        description: "Run a game project or Lua script",
        details: "Usage: malvado run [OPTIONS] [PATH] [-- GAME_ARGS...]

Arguments:
  [PATH]              Project directory or Lua script [default: .]
                      An explicit script keeps your working directory.
  GAME_ARGS           Arguments passed to the game after the first exact --

Options:
  --headless          Run without graphics (Lua only)
  --windowed          Start in a decorated window (Lua, graphical SDK only)
  --borderless         Start in a borderless window (Lua, graphical SDK only)
  --fullscreen         Start in fullscreen (Lua, graphical SDK only)
  --watch             Restart Lua games when project files change
  --watch=assets      Reload simple PNG images in a graphical desktop Lua game
  --debug[=LAYERS]    Enable visual debugging (Lua only)
  --no-debug          Disable visual debugging (Lua only)
  --log-level <LEVEL> Set initial logging (Lua only); also --log-level=LEVEL
  -h, --help          Show help

Put the first exact -- after the optional path to end CLI option parsing.
All following values are passed unchanged, including empty values, repeated
values, and later -- values. Engine options only work before this boundary.
Watch mode starts every restart with the same initial game arguments.

Debug layers:
  {layers}
  Bare --debug enables fps, stats, colliders and world.
  --debug=LAYERS selects exactly the listed layers. Do not repeat a layer.
  --debug and --no-debug are mutually exclusive.

Log levels:
  {levels}
  Logging is independent of visual debugging. With no level selected,
  the Lua context defaults to info and the graphics backend to warn.

Running C or Rust requires a graphical SDK and the language's build tools.

Examples:
  malvado run
  malvado run --debug
  malvado run --debug=colliders,bounds
  malvado run --log-level debug
  malvado run --fullscreen",
    },
    Topic {
        name: "build",
        description: "Build a C or Rust project",
        details: "Usage: malvado build [PATH]

Arguments:
  [PATH]              Project directory [default: .]

Options:
  -h, --help          Show help

Requires an installed graphical SDK. C requires CMake and a C compiler.
Rust requires Cargo, rustc and a native linker.

Examples:
  malvado build
  malvado build my-game",
    },
    Topic {
        name: "check",
        description: "Validate a project or Lua script",
        details: "Usage: malvado check [PATH]

Arguments:
  [PATH]              Project directory or Lua file [default: .]

Options:
  -h, --help          Show help

Checks Lua syntax without running the script. Checks directories recursively.
For C, builds the game without running it. For Rust, runs Cargo check.
C and Rust require an installed graphical SDK and their build tools.

Examples:
  malvado check
  malvado check main.lua",
    },
    Topic {
        name: "export",
        description: "Export a game",
        details: "Usage: malvado export [OUTPUT]
       malvado export --app [--id ID] [OUTPUT]
       malvado export --target android-arm64 [OPTIONS]

Run from the project directory with an installed graphical SDK.

Arguments:
  [OUTPUT]            New desktop output folder [default: dist/game]
                      With --app, new .app bundle [default: dist/game.app]

Options:
  --app               Export a macOS application bundle (macOS only)
  --target android-arm64
                      Export an APK or AAB (macOS or Linux only)
  -h, --help          Show help

Android needs --format, --runtime-sdk, --android-sdk and --output.
Put --app or --target android-arm64 first when using those modes.

Examples:
  malvado export ../my-game-export
  malvado export --app --help
  malvado export --target android-arm64 --help",
    },
    Topic {
        name: "fpg-export",
        description: "Convert FPG files to PNG and JSON",
        details: "Usage: malvado fpg-export [OPTIONS] INPUT OUTPUT

Arguments:
  INPUT               8-bit FPG file
  OUTPUT              New output directory (must not exist)

Options:
  --transparent-zero  Treat palette index zero as transparent
  -h, --help          Show help

Requires an SDK with asset support. No window is needed.

Examples:
  malvado fpg-export --transparent-zero sprites.fpg sprites",
    },
    Topic {
        name: "doctor",
        description: "Check SDK and runtime capabilities",
        details: "Usage: malvado doctor

Options:
  -h, --help          Show help

Reports Lua, graphics, tool availability and installed SDK components.
Checks the current project manifest if present. Does not open a window or
verify compilers, drivers or target SDKs.

Examples:
  malvado doctor",
    },
    Topic {
        name: "help",
        description: "Show help for a command",
        details: "Usage: malvado help [COMMAND]

Arguments:
  [COMMAND]           Command name [default: show the command list]

Options:
  -h, --help          Show help for the help command

Examples:
  malvado help run",
    },
];

const APP: &str = "Export a macOS application bundle

Usage: malvado export --app [OPTIONS] [OUTPUT]

Run from the project directory on macOS with an installed graphical SDK.

Arguments:
  [OUTPUT]            New .app bundle [default: dist/game.app]

Options:
  --id <ID>           Bundle ID [default: project ID or org.malvado.game]
                      Use dot-separated letters, digits or hyphens.
                      No component may start or end with a hyphen.
  -h, --help          Show help

The bundle is unsigned and not notarized.

Examples:
  malvado export --app --id org.example.game ../MyGame.app";

const ANDROID: &str = r#"Export an Android arm64 APK or AAB

Usage: malvado export --target android-arm64 --format <apk|aab>
       --runtime-sdk <DIR> --android-sdk <DIR> --output <FILE> [OPTIONS]

Run from the project directory on macOS or Linux with an installed graphical
SDK, Python 3, a JDK, Android Build Tools 34.0.0 and platform 34.

Required options:
  --target android-arm64  Target architecture; put this option first
  --format <apk|aab>      Package format (AAB needs --release and --bundle-tools)
  --runtime-sdk <DIR>     Matching Android runtime SDK
  --android-sdk <DIR>     Android SDK directory
  --output <FILE>         New file with the matching .apk or .aab extension

Packaging options:
  --bundle-tools <DIR>    Tools for AAB packaging
  --ndk <DIR>             Android NDK for C or Rust builds
  --probe-runner <FILE>   Rust exports require an executable ABI probe runner.
                         Set it here or via MALVADO_ANDROID_RUNNER.
  --id <ID>               App ID [default: project ID or org.malvado.game]
  --title <TEXT>          App title [default: project name or Malvado game]
  --version-code <INT>    Version code, 1 to 2100000000 [default: 1]
  --version-name <TEXT>   Version [default: project version, debug or release]
  --orientation <MODE>    landscape, portrait or sensor [default: landscape]
  --min-api <INT>         Minimum API, 28 to 34 [default: 28]
  -h, --help              Show help

Signing options:
  --release                  Use a Release runtime SDK
  --keystore <FILE>          Existing keystore outside the project
  --key-alias <ALIAS>        Key in the keystore
  --store-password-env <VAR> Environment variable with the keystore password
  --key-password-env <VAR>   Environment variable with a separate key password

With no signing options, debug packages use a temporary key (requires Java
and keytool), and release packages are unsigned. To sign with your own key,
provide --keystore, --key-alias and --store-password-env together.

Examples:
  malvado export --target android-arm64 --format apk \
    --runtime-sdk ../runtime --android-sdk "$ANDROID_SDK_ROOT" --output ../game.apk"#;

fn topics() -> impl Iterator<Item = &'static Topic> {
    TOPICS
        .iter()
        .filter(|topic| HAS_ASSETS || topic.name != "fpg-export")
}

fn topic(name: &OsStr) -> Option<&'static Topic> {
    topics().find(|topic| name == topic.name)
}

fn overview() -> String {
    let mut text = String::from(
        "Malvado - A process-based game engine\n\nUsage: malvado <COMMAND>\n\nCommands:\n",
    );
    for topic in topics() {
        let applicability = match topic.name {
            "build" | "export" if !NATIVE_PROJECTS => " (requires a graphical SDK)",
            _ => "",
        };
        writeln!(
            text,
            "  {:<12} {}{applicability}",
            topic.name, topic.description
        )
        .unwrap();
    }
    text.push_str(
        "\nOptions:\n  -h, --help      Show help\n  -V, --version   Show version\n\n\
         Run 'malvado <command> --help' for more information.",
    );
    text
}

fn page(name: &OsStr) -> Result<String, String> {
    let topic = topic(name).ok_or_else(|| {
        format!("Unknown help topic {name:?}. Run 'malvado --help' to list commands.")
    })?;
    let details = if topic.name == "run" {
        let layers: Vec<_> = DEBUG_LAYERS.iter().map(|&(name, _)| name).collect();
        topic
            .details
            .replace("{layers}", &layers.join(", "))
            .replace("{levels}", &LOG_LEVELS.join(", "))
    } else {
        topic.details.to_owned()
    };
    Ok(format!("{}\n\n{details}", topic.description))
}

pub(crate) fn is_help(arg: &OsStr) -> bool {
    arg == "--help" || arg == "-h"
}

/// Match complete help forms so paths and option values are not scanned.
pub(crate) fn dispatch(args: &[OsString]) -> Option<Result<String, String>> {
    match args {
        [arg] if is_help(arg) || arg == "help" => Some(Ok(overview())),
        [command, flag] if is_help(flag) && topic(command).is_some() => Some(page(command)),
        [command, name] if command == "help" => Some(page(name)),
        [command, mode, flag] if command == "export" && mode == "--app" && is_help(flag) => {
            Some(Ok(APP.to_owned()))
        }
        [command, option, target, flag]
            if command == "export"
                && option == "--target"
                && target == ANDROID_TARGET
                && is_help(flag) =>
        {
            Some(Ok(ANDROID.to_owned()))
        }
        _ => None,
    }
}

pub(crate) fn hint(args: &[OsString]) -> String {
    match args {
        [] => "Usage: malvado <COMMAND>. Run 'malvado --help' to list commands.".to_owned(),
        [cmd, option, target, ..]
            if cmd == "export" && option == "--target" && target == ANDROID_TARGET =>
        {
            "Invalid Android export arguments. Run 'malvado export --target android-arm64 --help'."
                .to_owned()
        }
        [cmd, option, ..] if cmd == "export" && option == "--app" => {
            "Invalid app export arguments. Run 'malvado export --app --help'.".to_owned()
        }
        [cmd, ..] if topic(cmd).is_some() => {
            format!(
                "Invalid arguments. Run 'malvado {} --help' for usage.",
                topic(cmd).unwrap().name
            )
        }
        [cmd, ..] if cmd.as_encoded_bytes().starts_with(b"-") => {
            "Invalid global arguments. Run 'malvado --help' for usage.".to_owned()
        }
        [cmd, ..] => format!("Unknown command {cmd:?}. Run 'malvado --help' to list commands."),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn help(args: &[&str]) -> Option<Result<String, String>> {
        dispatch(&args.iter().map(OsString::from).collect::<Vec<_>>())
    }

    #[test]
    fn aliases_and_capabilities_match() {
        let global = help(&["--help"]).unwrap().unwrap();
        assert_eq!(global, help(&["-h"]).unwrap().unwrap());
        assert_eq!(global, help(&["help"]).unwrap().unwrap());
        assert!(!global.contains("--log-level"));
        for cmd in [
            "new",
            "run",
            "build",
            "check",
            "export",
            "doctor",
            "help",
            "fpg-export",
        ] {
            if cmd == "fpg-export" && !HAS_ASSETS {
                assert!(!global.contains(cmd));
                assert!(help(&["help", cmd]).unwrap().is_err());
                assert!(help(&[cmd, "--help"]).is_none());
            } else {
                let expected = help(&[cmd, "--help"]).unwrap().unwrap();
                assert!(expected.contains("Usage:"));
                assert_eq!(expected, help(&[cmd, "-h"]).unwrap().unwrap());
                assert_eq!(expected, help(&["help", cmd]).unwrap().unwrap());
            }
        }
        assert!(help(&["help", "missing"]).unwrap().is_err());
    }

    #[test]
    fn export_help_is_targeted_and_does_not_swallow_extra_arguments() {
        let android = help(&["export", "--target", ANDROID_TARGET, "--help"])
            .unwrap()
            .unwrap();
        assert!(android.contains("--keystore"));
        assert!(!android.contains("--engine-version"));
        let app = help(&["export", "--app", "-h"]).unwrap().unwrap();
        assert!(app.contains("dist/game.app"));
        assert!(!app.contains("--keystore"));
        for args in [
            &["new", "--lang", "lua", "--help"][..],
            &["export", "--app", "--id", "--help"],
            &["run", "./--help"],
            &["run", "--help", "--typo"],
            &["export", "--target", ANDROID_TARGET, "--bogus", "--help"],
        ] {
            assert!(help(args).is_none(), "{args:?}");
        }
    }
}
