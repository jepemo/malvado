// SPDX-License-Identifier: Apache-2.0

use std::collections::BTreeMap;
use std::fs::{self, Metadata};
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::thread;
use std::time::{Duration, Instant, SystemTime};

use crate::manifest;
use crate::project::Language;
use crate::sdk::{self, Sdk};
use crate::watch_child::{self, ManagedChild};
use crate::{LaunchOptions, RunOptions, fail, lua_launch_command};

const POLL: Duration = Duration::from_millis(100);
const DEBOUNCE: Duration = Duration::from_millis(200);
const CHECK_TIMEOUT: Duration = Duration::from_secs(5);
const MAX_CHANGED_PATHS: usize = 8;

type Snapshot = BTreeMap<PathBuf, FileStamp>;

#[derive(Debug, PartialEq, Eq)]
struct FileStamp {
    length: u64,
    modified: Option<SystemTime>,
    identity: u128,
    changed: u128,
}

#[derive(Default)]
struct WatchPolicy {
    files: Vec<PathBuf>,
    directories: Vec<PathBuf>,
}

pub(crate) fn run(
    sdk: &Sdk,
    root: &Path,
    script: &Path,
    project_mode: bool,
    live_assets: bool,
    options: RunOptions<'_>,
) -> Result<i32, i32> {
    let root = sdk::canonical_path(root).map_err(|error| fail(2, error))?;
    // The parent is already canonical. Keep the entry name even when the file
    // is missing, and keep the original argument for standalone launches.
    let default_entry = if project_mode {
        root.join("main.lua")
    } else {
        root.join(
            script
                .file_name()
                .ok_or_else(|| fail(2, "Expected a Lua script path"))?,
        )
    };
    watch_child::install_interrupt_handler().map_err(|error| fail(1, error))?;
    reject_initial_native(&root, project_mode, options.window_mode.is_some())?;
    eprintln!("[watch] Watching {}", root.display());
    eprintln!("[watch] Press Ctrl+C to stop.");
    let mut policy = policy_for(&root, &default_entry, None);
    let mut previous = snapshot(&root, &policy);
    let mut child: Option<ManagedChild> = None;
    let mut restart_requested = false;
    let mut pending = Some(Instant::now());
    let mut changed_paths = std::collections::BTreeSet::new();
    let mut ever_started = false;

    loop {
        if watch_child::interrupted() {
            eprintln!("[watch] Stopping...");
            if let Some(mut old) = child.take()
                && !old.stop()
            {
                eprintln!("[watch] Could not confirm game cleanup.");
                return Err(1);
            }
            return Ok(0);
        }
        if let Some(running) = child.as_mut() {
            // Retained hosts report natural close, completion and Lua failure
            // through their private channel while the host itself remains alive.
            running.take_generation_exit();
        }
        if let Some(running) = child.as_mut()
            && let Some(status) = running.try_wait().map_err(|error| fail(1, error))?
        {
            let result = if status.success() {
                "normally"
            } else {
                "with an error"
            };
            eprintln!("[watch] Game process exited {result} ({status}). Waiting for changes...");
            child = None;
        }

        thread::sleep(POLL);
        note_snapshot(
            &mut previous,
            snapshot(&root, &policy),
            &mut pending,
            &mut changed_paths,
        );
        if !pending.is_some_and(|time| time.elapsed() >= DEBOUNCE) {
            continue;
        }
        pending = None;
        if !changed_paths.is_empty() {
            let listed: Vec<_> = changed_paths
                .iter()
                .take(MAX_CHANGED_PATHS)
                .map(|path| path.display().to_string())
                .collect();
            let omitted = changed_paths.len().saturating_sub(listed.len());
            let suffix = if omitted > 0 {
                format!(" (+{omitted} more)")
            } else {
                String::new()
            };
            eprintln!("[watch] Changed: {}{suffix}", listed.join(", "));
            if changed_paths.iter().any(|path| {
                !path
                    .extension()
                    .is_some_and(|extension| extension.eq_ignore_ascii_case("png"))
            }) {
                restart_requested = true;
            }
        }

        if live_assets
            && !restart_requested
            && !changed_paths.is_empty()
            && changed_paths.iter().all(|path| {
                path.extension()
                    .is_some_and(|extension| extension.eq_ignore_ascii_case("png"))
            })
        {
            let can_reload = child
                .as_ref()
                .is_some_and(|running| running.is_retained() && !running.is_idle());
            if can_reload {
                let paths: Vec<_> = changed_paths.iter().cloned().collect();
                let mut completed = true;
                for path in paths {
                    if let Some(running) = child.as_mut()
                        && let Err(error) = running.request_image(&path)
                    {
                        eprintln!(
                            "[watch] Live image channel failed: {error}; using the restart policy."
                        );
                        completed = false;
                        break;
                    }
                }
                if completed {
                    changed_paths.clear();
                    note_snapshot(
                        &mut previous,
                        snapshot(&root, &policy),
                        &mut pending,
                        &mut changed_paths,
                    );
                    continue;
                }
            }
        }
        changed_paths.clear();

        let resolved = resolve_generation(&root, &default_entry, project_mode);
        let (loaded, entry, launch_root) = match resolved {
            Ok(value) => value,
            Err(error) => {
                eprintln!(
                    "[watch] Project validation failed: {error}. {}",
                    validation_state(child.as_ref().is_some_and(|running| !running.is_idle()))
                );
                note_snapshot(
                    &mut previous,
                    snapshot(&root, &policy),
                    &mut pending,
                    &mut changed_paths,
                );
                continue;
            }
        };

        policy = policy_for(&root, &entry, loaded.as_ref());
        if note_snapshot(
            &mut previous,
            snapshot(&root, &policy),
            &mut pending,
            &mut changed_paths,
        ) {
            if changed_paths.iter().any(|path| {
                !path
                    .extension()
                    .is_some_and(|extension| extension.eq_ignore_ascii_case("png"))
            }) {
                restart_requested = true;
            }
            continue;
        }

        let files = lua_sources(&previous, &root, &entry);
        if !check_generation(sdk, files).map_err(|error| fail(1, error))? {
            if watch_child::interrupted() {
                eprintln!("[watch] Stopping...");
                if let Some(mut old) = child.take()
                    && !old.stop()
                {
                    eprintln!("[watch] Could not confirm game cleanup.");
                    return Err(1);
                }
                return Ok(0);
            }
            eprintln!(
                "[watch] Lua syntax check failed. {}",
                validation_state(child.as_ref().is_some_and(|running| !running.is_idle()))
            );
            note_snapshot(
                &mut previous,
                snapshot(&root, &policy),
                &mut pending,
                &mut changed_paths,
            );
            continue;
        }

        // Build before stopping the current game. If the source changed during
        // validation, keep the old game and debounce the newer snapshot instead.
        let retain = retained_window(loaded.as_ref(), &options);
        if live_assets && !retain {
            eprintln!(
                "[watch] Asset reload is unavailable for this window mode; PNG changes use full game restarts."
            );
        }
        let mut command = match lua_launch_command(
            sdk,
            LaunchOptions {
                startup_manifest: loaded.as_ref(),
                directory: launch_root.as_deref(),
                script: if project_mode { &entry } else { script },
                implicit: project_mode,
                headless: options.headless,
                window_mode: options.window_mode,
                debug: options.debug,
                log_level: options.log_level,
                game_args: options.game_args,
                watch_gate: !retain,
                watch_asset_root: (live_assets && retain).then_some(root.as_path()),
            },
        ) {
            Ok(command) => command,
            Err(error) => {
                eprintln!(
                    "[watch] Cannot prepare game launch: {error}. {}",
                    validation_state(child.as_ref().is_some_and(|running| !running.is_idle()))
                );
                continue;
            }
        };
        if note_snapshot(
            &mut previous,
            snapshot(&root, &policy),
            &mut pending,
            &mut changed_paths,
        ) {
            continue;
        }
        if watch_child::interrupted() {
            eprintln!("[watch] Stopping...");
            if let Some(mut old) = child.take()
                && !old.stop()
            {
                eprintln!("[watch] Could not confirm game cleanup.");
                return Err(1);
            }
            return Ok(0);
        }
        let mut reused_host = false;
        if let Some(running) = child.as_mut()
            && running.is_retained()
            && retain
        {
            eprintln!("[watch] Restarting game in the retained window...");
            match running.request_retire() {
                Ok(true) => {
                    reused_host = true;
                    // Teardown may take time. Never start the stale command if
                    // another save arrived while cleanup was in progress.
                    if note_snapshot(
                        &mut previous,
                        snapshot(&root, &policy),
                        &mut pending,
                        &mut changed_paths,
                    ) {
                        continue;
                    }
                    if watch_child::interrupted() {
                        eprintln!("[watch] Stopping...");
                        if !running.stop() {
                            eprintln!("[watch] Could not confirm game cleanup.");
                            return Err(1);
                        }
                        return Ok(0);
                    }
                    if let Err(error) = running.start_generation(&command) {
                        let may_have_executed = error.may_have_executed;
                        eprintln!(
                            "[watch] Cannot confirm retained generation start ({error}). {}",
                            if may_have_executed {
                                "The revision will not be replayed; waiting for a new change..."
                            } else {
                                "The generation was not authorized; using a full process restart."
                            }
                        );
                        if !running.stop() {
                            eprintln!(
                                "[watch] Could not confirm game cleanup. No replacement was started."
                            );
                            return Err(1);
                        }
                        child = None;
                        // Only a failed G write is ambiguous. A packet or B
                        // failure is known to precede authorization and is safe
                        // to retry after the old host's containment is confirmed.
                        reused_host = may_have_executed;
                    } else {
                        restart_requested = false;
                    }
                }
                Ok(false) => {
                    eprintln!(
                        "[watch] Retained-window retirement timed out or failed; using a full process restart."
                    );
                    if !running.stop() {
                        eprintln!(
                            "[watch] Could not confirm game cleanup. No replacement was started."
                        );
                        return Err(1);
                    }
                    child = None;
                }
                Err(error) => {
                    eprintln!("[watch] Cannot retire retained generation: {error}");
                    if !running.stop() {
                        eprintln!(
                            "[watch] Could not confirm game cleanup. No replacement was started."
                        );
                        return Err(1);
                    }
                    child = None;
                }
            }
        }
        if !reused_host {
            if let Some(mut old) = child.take() {
                if old.is_retained() {
                    eprintln!(
                        "[watch] Window mode is incompatible with retention; using a full process restart."
                    );
                }
                eprintln!("[watch] Restarting game...");
                if !old.stop() {
                    eprintln!(
                        "[watch] Could not confirm game cleanup. No replacement was started."
                    );
                    return Err(1);
                }
            }
            if watch_child::interrupted() {
                eprintln!("[watch] Stopping...");
                return Ok(0);
            }
            if note_snapshot(
                &mut previous,
                snapshot(&root, &policy),
                &mut pending,
                &mut changed_paths,
            ) {
                continue;
            }
            let spawned = if retain {
                ManagedChild::spawn_retained(&mut command)
            } else {
                ManagedChild::spawn(&mut command, true)
            };
            match spawned {
                Ok(running) => {
                    child = Some(running);
                    restart_requested = false;
                }
                Err(error @ watch_child::SpawnError::CleanupUnconfirmed(_)) => {
                    eprintln!("[watch] Cannot spawn game process: {error}. Stopping watcher.");
                    return Err(1);
                }
                Err(error) => {
                    eprintln!("[watch] Cannot spawn game process: {error}. Waiting for changes...")
                }
            }
        }
        if child.is_some() {
            let kind = if ever_started { "Restarted" } else { "Started" };
            eprintln!(
                "[watch] {kind} game process: {}",
                entry.strip_prefix(&root).unwrap_or(&entry).display()
            );
            ever_started = true;
        }
        // Edits during stop/start remain visible to the next polling pass.
        note_snapshot(
            &mut previous,
            snapshot(&root, &policy),
            &mut pending,
            &mut changed_paths,
        );
    }
}

fn retained_window(loaded: Option<&manifest::Loaded>, options: &RunOptions<'_>) -> bool {
    if options.headless || !sdk::DESKTOP_GLFW {
        return false;
    }
    let mode = options.window_mode.or_else(|| {
        loaded
            .and_then(|loaded| loaded.manifest.window.as_ref())
            .and_then(|window| window.mode.as_deref())
            .and_then(|mode| match mode {
                "windowed" => Some(crate::WindowMode::Windowed),
                "borderless" => Some(crate::WindowMode::Borderless),
                "fullscreen" => Some(crate::WindowMode::Fullscreen),
                _ => None,
            })
    });
    // The retained host applies title, authored size, resizability and virtual
    // resolution in place. Other native window modes use the existing full
    // process restart instead of risking a second execution of game Lua.
    !matches!(
        mode,
        Some(crate::WindowMode::Borderless | crate::WindowMode::Fullscreen)
    )
}

fn validation_state(has_game: bool) -> &'static str {
    if has_game {
        "Keeping current game. Waiting for changes..."
    } else {
        "Waiting for changes..."
    }
}

fn reject_initial_native(root: &Path, project_mode: bool, mode_override: bool) -> Result<(), i32> {
    let language = if project_mode {
        manifest::Loaded::resolve(root)
            .ok()
            .map(|(_, language)| language)
    } else {
        manifest::Loaded::resolve_script(root)
            .ok()
            .flatten()
            .map(|(_, language)| language)
    };
    if let Some(Language::C | Language::Rust) = language {
        return Err(fail(
            2,
            if mode_override {
                "Window mode flags and --watch support Lua only; configure the window with the native API and run without these flags"
            } else {
                "--watch supports Lua only; run this native project without --watch"
            },
        ));
    }
    Ok(())
}

fn resolve_generation(
    root: &Path,
    default_entry: &Path,
    project_mode: bool,
) -> Result<(Option<manifest::Loaded>, PathBuf, Option<PathBuf>), String> {
    if project_mode {
        let (loaded, language) = manifest::Loaded::resolve(root)?;
        if !matches!(language, Language::Lua) {
            return Err(format!(
                "watch mode supports Lua only; this project is {language:?}. Run it without --watch"
            ));
        }
        let entry = loaded
            .as_ref()
            .and_then(|loaded| loaded.entry.as_deref())
            .map_or_else(|| default_entry.to_path_buf(), |entry| root.join(entry));
        Ok((loaded, entry, Some(root.to_path_buf())))
    } else {
        let manifest = manifest::Loaded::resolve_script(root)?;
        if let Some((_, language)) = &manifest
            && !matches!(language, Language::Lua)
        {
            return Err("watch mode supports Lua only; this directory has a native manifest. Run it without --watch".to_owned());
        }
        Ok((
            manifest.map(|(loaded, _)| loaded),
            default_entry.to_path_buf(),
            None,
        ))
    }
}

fn policy_for(root: &Path, entry: &Path, loaded: Option<&manifest::Loaded>) -> WatchPolicy {
    let mut policy = WatchPolicy {
        files: vec![entry.to_path_buf(), root.join("malvado.toml")],
        directories: Vec::new(),
    };
    if let Some(directory) = loaded
        .and_then(|loaded| loaded.manifest.assets.as_ref())
        .and_then(|assets| assets.directory.as_deref())
    {
        let directory = root.join(directory);
        if directory.starts_with(root)
            && !directory
                .strip_prefix(root)
                .unwrap_or(Path::new(".."))
                .components()
                .any(|component| matches!(component, std::path::Component::ParentDir))
        {
            policy.directories.push(directory);
        }
    }
    policy
}

fn lua_sources(snapshot: &Snapshot, root: &Path, entry: &Path) -> Vec<PathBuf> {
    let mut files: Vec<_> = snapshot
        .keys()
        .filter(|path| path.as_os_str().as_encoded_bytes().ends_with(b".lua"))
        .map(|path| root.join(path))
        .collect();
    files.push(entry.to_path_buf()); // Validate the entry even when it is missing from the snapshot.
    files.sort();
    files.dedup();
    files
}

fn check_generation(sdk: &Sdk, files: Vec<PathBuf>) -> Result<bool, String> {
    for file in files {
        if watch_child::interrupted() {
            return Ok(false);
        }
        let Ok(file) = fs::canonicalize(&file) else {
            eprintln!("[watch] Cannot access Lua source: {}", file.display());
            return Ok(false);
        };
        let mut command = sdk.runner();
        command
            .arg("--check-lua")
            .arg(&file)
            .arg("--watch-startup-gate")
            .stdout(Stdio::null());
        let mut check = match ManagedChild::spawn(&mut command, true) {
            Ok(check) => check,
            Err(error @ watch_child::SpawnError::CleanupUnconfirmed(_)) => {
                return Err(format!("Cannot start Lua syntax checker: {error}"));
            }
            Err(error) => {
                eprintln!("[watch] Cannot start Lua syntax checker: {error}");
                return Ok(false);
            }
        };
        match check.wait_checker_bounded(CHECK_TIMEOUT) {
            Ok(Some(status)) if status.success() => {}
            Ok(Some(_)) => return Ok(false),
            Ok(None) if watch_child::interrupted() => return Ok(false),
            Ok(None) => {
                eprintln!(
                    "[watch] Lua syntax checker timed out after {} seconds: {}",
                    CHECK_TIMEOUT.as_secs(),
                    file.display()
                );
                return Ok(false);
            }
            Err(error) => return Err(error.to_string()),
        }
    }
    Ok(true)
}

fn note_snapshot(
    previous: &mut Snapshot,
    current: Snapshot,
    pending: &mut Option<Instant>,
    changed_paths: &mut std::collections::BTreeSet<PathBuf>,
) -> bool {
    if *previous == current {
        return false;
    }
    for path in previous.keys().chain(current.keys()) {
        if previous.get(path) != current.get(path) {
            changed_paths.insert(path.clone());
        }
    }
    *previous = current;
    *pending = Some(Instant::now());
    true
}

fn ignored_file(name: &[u8]) -> bool {
    name == b".DS_Store"
        || name.ends_with(b"~")
        || [
            b".swp".as_slice(),
            b".swo",
            b".tmp",
            b".temp",
            b".bak",
            b".orig",
            b".part",
        ]
        .iter()
        .any(|suffix| name.ends_with(suffix))
        || (name.starts_with(b"#") && name.ends_with(b"#"))
        || name.starts_with(b".#")
        || [
            b".log".as_slice(),
            b".sav",
            b".save",
            b".screenshot",
            b".shot",
        ]
        .iter()
        .any(|suffix| name.to_ascii_lowercase().ends_with(suffix))
}

fn always_excluded_directory(name: &[u8]) -> bool {
    matches!(
        name,
        b".git"
            | b".hg"
            | b".svn"
            | b"tmp"
            | b"temp"
            | b"logs"
            | b"saves"
            | b"screenshots"
            | b"output"
            | b"outputs"
            | b"out"
    )
}

fn watched_asset_extension(name: &[u8]) -> bool {
    let Some(index) = name.iter().rposition(|byte| *byte == b'.') else {
        return false;
    };
    matches!(
        name[index + 1..].to_ascii_lowercase().as_slice(),
        b"lua"
            | b"png"
            | b"jpg"
            | b"jpeg"
            | b"bmp"
            | b"gif"
            | b"webp"
            | b"svg"
            | b"dds"
            | b"tga"
            | b"fpg"
            | b"ogg"
            | b"wav"
            | b"mp3"
            | b"flac"
            | b"mid"
            | b"midi"
            | b"mp4"
            | b"webm"
            | b"ttf"
            | b"otf"
            | b"bin"
            | b"dat"
            | b"data"
            | b"json"
            | b"json5"
            | b"txt"
            | b"text"
            | b"md"
            | b"csv"
            | b"tsv"
            | b"xml"
            | b"yaml"
            | b"yml"
            | b"ini"
            | b"cfg"
            | b"atlas"
            | b"fnt"
            | b"glsl"
            | b"vert"
            | b"frag"
            | b"vs"
            | b"fs"
    )
}

fn snapshot(root: &Path, policy: &WatchPolicy) -> Snapshot {
    let mut result = BTreeMap::new();
    scan(root, root, 0, policy, &mut result);
    for path in &policy.files {
        if let Ok(relative) = path.strip_prefix(root)
            && let Ok(metadata) = fs::symlink_metadata(path)
            && metadata.is_file()
            && !crate::project::is_link(&metadata)
            && let Some(stamp) = file_stamp(path, &metadata)
        {
            result.insert(relative.to_path_buf(), stamp);
        }
    }
    result
}

fn scan(root: &Path, directory: &Path, depth: u32, policy: &WatchPolicy, result: &mut Snapshot) {
    if depth > 64 {
        return;
    }
    let Ok(entries) = fs::read_dir(directory) else {
        return;
    };
    for entry in entries.flatten() {
        let name = entry.file_name();
        let bytes = name.as_encoded_bytes();
        let path = entry.path();
        let Ok(metadata) = fs::symlink_metadata(&path) else {
            continue;
        };
        if crate::project::is_link(&metadata) {
            continue;
        }
        let in_asset_tree = policy
            .directories
            .iter()
            .any(|asset| path.starts_with(asset));
        let on_asset_path = policy
            .directories
            .iter()
            .any(|asset| asset.starts_with(&path));
        if ignored_file(bytes) || (metadata.is_dir() && always_excluded_directory(bytes)) {
            continue;
        }
        if bytes.starts_with(b".") && !in_asset_tree && !on_asset_path {
            continue;
        }
        if metadata.is_dir() {
            let generated =
                matches!(bytes, b"build" | b"dist" | b"target") || bytes.starts_with(b"build-");
            if generated && !in_asset_tree && !on_asset_path {
                continue;
            }
            scan(root, &path, depth + 1, policy, result);
        } else if metadata.is_file() {
            if !in_asset_tree && !watched_asset_extension(bytes) {
                continue;
            }
            if let Ok(relative) = path.strip_prefix(root)
                && let Some(stamp) = file_stamp(&path, &metadata)
            {
                result.insert(relative.to_path_buf(), stamp);
            }
        }
    }
}

fn file_stamp(_path: &Path, metadata: &Metadata) -> Option<FileStamp> {
    #[cfg(unix)]
    let (identity, changed) = {
        use std::os::unix::fs::MetadataExt;
        (
            (u128::from(metadata.dev()) << 64) | u128::from(metadata.ino()),
            ((metadata.ctime() as u128) << 64) | metadata.ctime_nsec() as u128,
        )
    };
    #[cfg(windows)]
    let (identity, changed) = {
        use std::os::windows::fs::MetadataExt;
        (
            windows_file_identity(_path).unwrap_or_default(),
            u128::from(metadata.last_write_time())
                ^ u128::from(metadata.creation_time()).rotate_left(64),
        )
    };
    #[cfg(not(any(unix, windows)))]
    let (identity, changed) = (0, 0);
    Some(FileStamp {
        length: metadata.len(),
        modified: metadata.modified().ok(),
        identity,
        changed,
    })
}

#[cfg(windows)]
fn windows_file_identity(path: &Path) -> Option<u128> {
    use std::os::windows::{fs::OpenOptionsExt, io::AsRawHandle};
    use windows_sys::Win32::Storage::FileSystem::{
        BY_HANDLE_FILE_INFORMATION, FILE_FLAG_OPEN_REPARSE_POINT, GetFileInformationByHandle,
    };

    // NTFS can give two different files identical times and sizes. Open a
    // metadata-only handle so a same-size atomic replacement is still visible.
    let file = fs::OpenOptions::new()
        .access_mode(0)
        .custom_flags(FILE_FLAG_OPEN_REPARSE_POINT)
        .open(path)
        .ok()?;
    let mut info = std::mem::MaybeUninit::<BY_HANDLE_FILE_INFORMATION>::uninit();
    if unsafe { GetFileInformationByHandle(file.as_raw_handle(), info.as_mut_ptr()) } == 0 {
        return None;
    }
    let info = unsafe { info.assume_init() };
    Some(
        (u128::from(info.dwVolumeSerialNumber) << 64)
            | (u128::from(info.nFileIndexHigh) << 32)
            | u128::from(info.nFileIndexLow),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn snapshot_tracks_assets_and_same_size_atomic_replacements_and_uses_exclusion_policy() {
        let base = std::env::temp_dir().join(format!("malvado-watch-{}", std::process::id()));
        let _ = fs::remove_dir_all(&base);
        fs::create_dir_all(base.join("src")).unwrap();
        fs::create_dir_all(base.join("target")).unwrap();
        fs::create_dir_all(base.join("build-debug")).unwrap();
        fs::write(base.join("main.lua"), "return 1").unwrap();
        fs::write(base.join("src/module.lua"), "return 2").unwrap();
        fs::write(base.join("asset.png"), "asset").unwrap();
        fs::write(base.join("level.json"), "{}").unwrap();
        fs::write(base.join("notes.md"), "not watched").unwrap();
        fs::write(base.join("ignored.tmp"), "x").unwrap();
        fs::write(base.join("target/ignored.lua"), "bad").unwrap();
        fs::write(base.join("build-debug/ignored.lua"), "bad").unwrap();
        let before = snapshot(&base, &WatchPolicy::default());
        assert!(before.contains_key(Path::new("src/module.lua")));
        assert!(before.contains_key(Path::new("asset.png")));
        assert!(before.contains_key(Path::new("level.json")));
        assert!(before.contains_key(Path::new("notes.md")));
        assert!(!before.contains_key(Path::new("ignored.tmp")));
        assert!(!before.contains_key(Path::new("target/ignored.lua")));
        assert!(!before.contains_key(Path::new("build-debug/ignored.lua")));
        fs::write(base.join("asset.tmp"), "other").unwrap();
        fs::rename(base.join("asset.tmp"), base.join("asset.png")).unwrap();
        assert_ne!(before, snapshot(&base, &WatchPolicy::default()));
        fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn explicitly_selected_files_and_asset_directories_override_generated_exclusions() {
        let root =
            std::env::temp_dir().join(format!("malvado-watch-policy-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("target/assets/.cache")).unwrap();
        fs::write(root.join("target/entry.lua"), "return 1").unwrap();
        fs::write(root.join("target/assets/picture.bin"), "img").unwrap();
        fs::write(root.join("target/assets/rawdata"), "data").unwrap();
        fs::write(root.join("target/assets/cache.tmp"), "temp").unwrap();
        let policy = WatchPolicy {
            files: vec![root.join("target/entry.lua")],
            directories: vec![root.join("target/assets")],
        };
        let watched = snapshot(&root, &policy);
        assert!(watched.contains_key(Path::new("target/entry.lua")));
        assert!(watched.contains_key(Path::new("target/assets/picture.bin")));
        assert!(watched.contains_key(Path::new("target/assets/rawdata")));
        assert!(!watched.contains_key(Path::new("target/assets/cache.tmp")));
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn snapshot_change_during_failed_validation_stays_pending() {
        let root =
            std::env::temp_dir().join(format!("malvado-watch-pending-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        fs::write(root.join("main.lua"), "bad").unwrap();
        let mut baseline = snapshot(&root, &WatchPolicy::default());
        let mut pending = None;
        let mut changed_paths = std::collections::BTreeSet::new();
        fs::write(root.join("main.lua"), "good").unwrap();
        assert!(note_snapshot(
            &mut baseline,
            snapshot(&root, &WatchPolicy::default()),
            &mut pending,
            &mut changed_paths,
        ));
        assert!(pending.is_some());
        fs::remove_dir_all(root).unwrap();
    }
}
