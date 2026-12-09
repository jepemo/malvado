// SPDX-License-Identifier: Apache-2.0

use std::env;
use std::ffi::{OsStr, OsString};
use std::fs::{self, DirBuilder, File, OpenOptions};
use std::io;
use std::path::{Path, PathBuf};

use crate::manifest::Loaded;
use crate::project::{Language, is_link, regular_entry, write_exclusive};
use crate::publication;
use crate::sdk::{Sdk, canonical_path};

enum Format {
    Folder,
    App { id: Option<OsString> },
}

const INVALID_APP_ID: &str = "App ID must use dot-separated letters, digits, and hyphens";

pub(crate) struct Export {
    format: Format,
    destination: Option<PathBuf>,
}

impl Export {
    pub(crate) fn parse(mut args: &[OsString]) -> Option<Self> {
        let app = args.first().is_some_and(|arg| arg == "--app");
        if app {
            args = &args[1..];
        }
        let mut destination = None;
        let mut id = None;
        let mut args = args.iter();
        while let Some(arg) = args.next() {
            if app && arg == "--id" {
                if id.is_some() {
                    return None;
                }
                id = Some(args.next()?.clone());
            } else if destination.is_none() && !arg.as_encoded_bytes().starts_with(b"-") {
                destination = Some(PathBuf::from(arg));
            } else {
                return None;
            }
        }
        Some(Self {
            format: if app {
                Format::App { id }
            } else {
                Format::Folder
            },
            destination,
        })
    }

    pub(crate) fn validate_host(&self) -> Result<(), &'static str> {
        if !cfg!(target_os = "macos") && matches!(self.format, Format::App { .. }) {
            return Err("App export requires macOS");
        }
        Ok(())
    }

    pub(crate) fn validate_arguments(&self) -> Result<(), &'static str> {
        if let Format::App { id: Some(id) } = &self.format {
            let id = id.to_str().ok_or("App ID must be valid UTF-8")?;
            if !valid_bundle_id(id) {
                return Err(INVALID_APP_ID);
            }
        }
        Ok(())
    }

    pub(crate) fn publish(
        self,
        sdk: &Sdk,
        project: &Path,
        language: Language,
        loaded: Option<&Loaded>,
        binary: Option<&Path>,
    ) -> Result<(), String> {
        let entry = match language {
            Language::Lua => loaded
                .and_then(|loaded| loaded.entry.as_deref())
                .unwrap_or(Path::new("main.lua")),
            Language::C => Path::new("main.c"),
            Language::Rust => Path::new("Cargo.toml"),
        };
        if !regular_entry(&project.join(entry)) {
            return Err(format!("Project needs a regular {} file", entry.display()));
        }
        if matches!(language, Language::Rust)
            && loaded.is_some_and(|loaded| {
                loaded
                    .manifest
                    .assets
                    .as_ref()
                    .and_then(|assets| assets.directory.as_deref())
                    .is_some_and(|path| path.split('/').any(|part| part == "target"))
            })
        {
            return Err(
                "malvado.toml: assets.directory: directory is excluded from Rust exports (target)"
                    .to_owned(),
            );
        }
        sdk.graphical_prefix().map_err(|error| {
            format!("Export requires an installed SDK with game launchers and licenses: {error}")
        })?;
        let dist = project.join("dist");
        let destination = match self.destination {
            Some(path) => path,
            None => {
                crate::native::ensure_directory(&dist)?;
                PathBuf::from(if matches!(self.format, Format::App { .. }) {
                    "dist/game.app"
                } else {
                    "dist/game"
                })
            }
        };
        let bundle = match self.format {
            Format::Folder => None,
            Format::App { ref id } => {
                let metadata = loaded.and_then(|loaded| {
                    let project = loaded.manifest.project.as_ref()?;
                    Some((
                        project.id.clone(),
                        project.name.clone(),
                        project.version.clone(),
                    ))
                });
                let (manifest_id, name, version) = metadata.unwrap_or_default();
                let explicit_id = id
                    .as_deref()
                    .map(|value| {
                        value
                            .to_str()
                            .ok_or_else(|| "App ID must be valid UTF-8".to_owned())
                    })
                    .transpose()?;
                Some(bundle_info(
                    &destination,
                    explicit_id.or(manifest_id.as_deref()),
                    name.as_deref().unwrap_or("Malvado game"),
                    version.as_deref().unwrap_or("1.0"),
                )?)
            }
        };
        let parent = destination
            .parent()
            .filter(|path| !path.as_os_str().is_empty())
            .unwrap_or(Path::new("."));
        let parent = canonical_path(parent).map_err(|error| path_error(parent, error))?;
        if project.parent().is_none() || (parent.starts_with(project) && parent != dist) {
            return Err(
                "Export destination must be in dist or outside the project directory".to_owned(),
            );
        }
        let name = destination
            .file_name()
            .filter(|_| valid_destination(&destination))
            .ok_or("Invalid export destination")?;
        let output = parent.join(name);
        copy_tree(project, None, 0, language)?;
        match fs::symlink_metadata(&output) {
            Ok(_) => {
                return Err(format!(
                    "Export destination already exists: {}",
                    destination.display()
                ));
            }
            Err(error) if error.kind() == io::ErrorKind::NotFound => {}
            Err(error) => return Err(path_error(&output, error)),
        }
        let stage = publication::stage(&parent)
            .map_err(|error| format!("Cannot create export staging directory: {error}"))?;
        let files = ExportFiles {
            project,
            language,
            assets: if matches!(language, Language::C | Language::Rust) {
                loaded.and_then(|loaded| {
                    loaded
                        .manifest
                        .assets
                        .as_ref()
                        .and_then(|assets| assets.directory.as_deref().map(PathBuf::from))
                })
            } else {
                None
            },
            startup: if matches!(language, Language::Lua) {
                loaded.map(|loaded| {
                    let entry = loaded
                        .entry
                        .clone()
                        .unwrap_or_else(|| PathBuf::from("main.lua"));
                    (entry, loaded.startup_packet(false))
                })
            } else {
                None
            },
            game_info: if matches!(language, Language::C | Language::Rust) {
                loaded.map(Loaded::game_info_packet)
            } else {
                None
            },
            binary,
            launcher: sdk.game_launcher(binary.is_some()),
            notices: sdk.notices_directory(),
        };
        let result = files.assemble(&stage, bundle.as_deref()).and_then(|()| {
            set_executable(&stage)?;
            publication::publish(&stage, &output).map_err(|error| {
                format!(
                    "Cannot publish export to {}: {error}",
                    destination.display()
                )
            })
        });
        if let Err(error) = result {
            if let Err(cleanup) = fs::remove_dir_all(&stage) {
                eprintln!(
                    "Cannot remove incomplete export {}: {cleanup}",
                    stage.display()
                );
            }
            return Err(error);
        }
        println!("Exported game to {}", destination.display());
        Ok(())
    }
}

struct ExportFiles<'a> {
    project: &'a Path,
    language: Language,
    startup: Option<(PathBuf, String)>,
    game_info: Option<String>,
    assets: Option<PathBuf>,
    binary: Option<&'a Path>,
    launcher: PathBuf,
    notices: PathBuf,
}

impl ExportFiles<'_> {
    fn assemble(&self, stage: &Path, bundle: Option<&str>) -> Result<(), String> {
        let payload = if let Some(plist) = bundle {
            let contents = stage.join("Contents");
            let payload = contents.join("MacOS");
            create_dir(&contents)?;
            create_dir(&payload)?;
            write_exclusive(&contents.join("Info.plist"), plist.as_bytes())?;
            payload
        } else {
            stage.to_path_buf()
        };
        copy_file(&self.launcher, &payload.join(game_name("game")), true)?;
        if let Some(binary) = self.binary {
            copy_file(binary, &payload.join(game_name("game-bin")), true)?;
        }
        let notices = payload.join("licenses");
        create_dir(&notices)?;
        copy_tree(&self.notices, Some(&notices), 1, Language::Lua)?;
        copy_tree(self.project, Some(&payload), 0, self.language).and_then(|()| {
            if let Some((entry, packet)) = &self.startup {
                let contents = format!("{}\n{}\n", entry.to_string_lossy(), packet);
                write_exclusive(&payload.join(".malvado-runtime"), contents.as_bytes())?;
            }
            if let Some(packet) = &self.game_info {
                write_exclusive(&payload.join(".malvado-game-info"), packet.as_bytes())?;
            }
            if let Some(directory) = &self.assets {
                write_exclusive(
                    &payload.join(".malvado-assets"),
                    format!("{}\n", directory.to_string_lossy()).as_bytes(),
                )?;
            }
            Ok(())
        })
    }
}

fn valid_destination(path: &Path) -> bool {
    let final_part = path
        .as_os_str()
        .as_encoded_bytes()
        .rsplit(|byte| *byte == b'/' || (cfg!(windows) && *byte == b'\\'))
        .next()
        .unwrap_or_default();
    !matches!(final_part, b"" | b"." | b"..")
}

fn copy_tree(
    source: &Path,
    destination: Option<&Path>,
    depth: u32,
    language: Language,
) -> Result<(), String> {
    if depth > 64 {
        return Err("Project is too deep".to_owned());
    }
    for entry in fs::read_dir(source).map_err(|error| path_error(source, error))? {
        let entry = entry.map_err(|error| path_error(source, error))?;
        let name = entry.file_name();
        let name_bytes = name.as_encoded_bytes();
        if depth == 0 && name_equals(name_bytes, b".malvado-runtime") {
            return Err("Reserved project name: .malvado-runtime".to_owned());
        }
        if depth == 0 && name_equals(name_bytes, b".malvado-assets") {
            return Err("Reserved project name: .malvado-assets".to_owned());
        }
        if depth == 0 && name_equals(name_bytes, b".malvado-game-info") {
            return Err("Reserved project name: .malvado-game-info".to_owned());
        }
        if name_bytes.starts_with(b".") {
            continue;
        }
        if depth == 0
            && ["game", "game-bin", "licenses", "game.exe", "game-bin.exe"]
                .iter()
                .take(if cfg!(windows) { 5 } else { 3 })
                .any(|reserved| name_equals(name_bytes, reserved.as_bytes()))
        {
            return Err(format!("Reserved project name: {}", name.to_string_lossy()));
        }
        let from = entry.path();
        let metadata = fs::symlink_metadata(&from).map_err(|error| path_error(&from, error))?;
        if is_link(&metadata) || (!metadata.is_dir() && !metadata.is_file()) {
            return Err(format!("Unsupported project entry: {}", from.display()));
        }
        if metadata.is_dir() {
            if name_equals(name_bytes, b"build")
                || name_equals(name_bytes, b"dist")
                || (matches!(language, Language::Rust) && name_equals(name_bytes, b"target"))
            {
                continue;
            }
            let to = destination.map(|directory| directory.join(&name));
            if let Some(path) = &to {
                create_dir(path)?;
            }
            copy_tree(&from, to.as_deref(), depth + 1, language)?;
        } else if name_equals(name_bytes, b"malvado.toml") {
            continue;
        } else if let Some(directory) = destination
            && !source_file(name_bytes, language)
        {
            copy_file(&from, &directory.join(&name), false)?;
        }
    }
    Ok(())
}

fn source_file(name: &[u8], language: Language) -> bool {
    let extension = name
        .iter()
        .rposition(|byte| *byte == b'.')
        .map(|index| &name[index + 1..]);
    !matches!(language, Language::Lua)
        && (name_equals(name, b"CMakeLists.txt")
            || extension.is_some_and(|extension| {
                name_equals(extension, b"c") || name_equals(extension, b"h")
            })
            || (matches!(language, Language::Rust)
                && (name_equals(name, b"Cargo.toml")
                    || name_equals(name, b"Cargo.lock")
                    || extension.is_some_and(|extension| name_equals(extension, b"rs")))))
}

fn name_equals(name: &[u8], expected: &[u8]) -> bool {
    if cfg!(windows) {
        name.eq_ignore_ascii_case(expected)
    } else {
        name == expected
    }
}

fn game_name(stem: &str) -> String {
    format!("{stem}{}", env::consts::EXE_SUFFIX)
}

fn copy_file(source: &Path, destination: &Path, executable: bool) -> Result<(), String> {
    let mut input = File::open(source).map_err(|error| path_error(source, error))?;
    let mut output = OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(destination)
        .map_err(|error| path_error(destination, error))?;
    io::copy(&mut input, &mut output).map_err(|error| path_error(source, error))?;
    if executable {
        set_executable(destination)?;
    }
    Ok(())
}

fn create_dir(path: &Path) -> Result<(), String> {
    let mut builder = DirBuilder::new();
    #[cfg(unix)]
    {
        use std::os::unix::fs::DirBuilderExt;
        builder.mode(0o755);
    }
    builder
        .create(path)
        .map_err(|error| path_error(path, error))
}

#[cfg(unix)]
fn set_executable(path: &Path) -> Result<(), String> {
    use std::os::unix::fs::PermissionsExt;
    fs::set_permissions(path, fs::Permissions::from_mode(0o755))
        .map_err(|error| path_error(path, error))
}

#[cfg(windows)]
fn set_executable(_path: &Path) -> Result<(), String> {
    Ok(())
}

fn path_error(path: &Path, error: io::Error) -> String {
    format!("{}: {error}", path.display())
}

fn bundle_info(
    destination: &Path,
    id: Option<&str>,
    display_name: &str,
    version: &str,
) -> Result<String, String> {
    if !destination
        .as_os_str()
        .as_encoded_bytes()
        .ends_with(b".app")
    {
        return Err("App export destination must end in .app".to_owned());
    }
    let name = destination
        .file_name()
        .and_then(OsStr::to_str)
        .and_then(|name| name.strip_suffix(".app"))
        .filter(|name| {
            !name.is_empty()
                && !name
                    .chars()
                    .any(|ch| ch < ' ' || matches!(ch, '\u{fffe}' | '\u{ffff}'))
        })
        .ok_or("App name must be non-empty valid UTF-8 without control characters")?;
    let id = id.unwrap_or("org.malvado.game");
    let id = Some(id)
        .filter(|id| valid_bundle_id(id))
        .ok_or(INVALID_APP_ID)?;
    let display_name = xml_escape(if display_name == "Malvado game" {
        name
    } else {
        display_name
    });
    let version = xml_escape(version);
    Ok(format!(
        r#"<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>game</string>
<key>CFBundleIdentifier</key><string>{id}</string>
<key>CFBundleName</key><string>{display_name}</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>{version}</string>
<key>CFBundleShortVersionString</key><string>{version}</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
"#
    ))
}

fn xml_escape(value: &str) -> String {
    value
        .replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
}

fn valid_bundle_id(id: &str) -> bool {
    id.len() <= 255
        && id.contains('.')
        && id.split('.').all(|component| {
            !component.is_empty()
                && !component.starts_with('-')
                && !component.ends_with('-')
                && component
                    .bytes()
                    .all(|byte| byte.is_ascii_alphanumeric() || byte == b'-')
        })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn export_scan_ignores_excluded_paths_and_rejects_links() {
        let root = env::temp_dir().join(format!("malvado-export-paths-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("build")).unwrap();
        fs::create_dir_all(root.join("dist")).unwrap();
        fs::create_dir_all(root.join(".hidden")).unwrap();
        fs::write(root.join("build/ignored"), "").unwrap();
        fs::write(root.join("dist/ignored"), "").unwrap();
        fs::write(root.join(".hidden/ignored"), "").unwrap();
        fs::write(root.join("space and ünicode"), "").unwrap();
        assert!(copy_tree(&root, None, 0, Language::Lua).is_ok());

        #[cfg(unix)]
        {
            std::os::unix::fs::symlink(root.join("space and ünicode"), root.join("link")).unwrap();
            assert!(
                copy_tree(&root, None, 0, Language::Lua)
                    .unwrap_err()
                    .contains("Unsupported project entry")
            );
        }
        fs::remove_dir_all(root).unwrap();
    }
}
