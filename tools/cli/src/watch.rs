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
use crate::{DebugSetting, fail, lua_launch_command};

const POLL: Duration = Duration::from_millis(100);
const DEBOUNCE: Duration = Duration::from_millis(200);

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
    headless: bool,
    debug: Option<DebugSetting>,
    log_level: Option<&str>,
) -> Result<i32, i32> {
    let root = sdk::canonical_path(root).map_err(|error| fail(2, error))?;
    watch_child::install_interrupt_handler().map_err(|error| fail(1, error))?;
    reject_initial_native(&root, script, project_mode)?;
    println!("malvado watch: watching {}", root.display());
    let mut policy = WatchPolicy::default();
    policy.files.push(normalize_script(script));
    policy.files.push(root.join("main.lua"));
    let mut previous = snapshot(&root, &policy);
    let mut child: Option<ManagedChild> = None;
    let mut pending = Some(Instant::now());

    loop {
        if watch_child::interrupted() {
            if let Some(mut old) = child.take() {
                old.stop();
            }
            return Ok(0);
        }
        if let Some(running) = child.as_mut() {
            match running.try_wait().map_err(|error| fail(1, error))? {
                Some(status) => {
                    if !status.success() {
                        eprintln!(
                            "malvado: watched game exited with {status}; waiting for changes"
                        );
                    }
                    child = None;
                }
                None => {}
            }
        }

        thread::sleep(POLL);
        note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending);
        if !pending.is_some_and(|time| time.elapsed() >= DEBOUNCE) {
            continue;
        }
        pending = None;

        let resolved = resolve_generation(&root, script, project_mode);
        let (loaded, entry, launch_root) = match resolved {
            Ok(value) => value,
            Err(error) => {
                eprintln!(
                    "malvado watch: {error}; keeping the current game and waiting for changes"
                );
                note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending);
                continue;
            }
        };

        policy = policy_for(&root, &entry, loaded.as_ref());
        if note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending) {
            continue;
        }

        let files = lua_sources(&previous, &root, &entry);
        if !check_generation(sdk, files) {
            if watch_child::interrupted() {
                if let Some(mut old) = child.take() {
                    old.stop();
                }
                return Ok(0);
            }
            eprintln!("malvado watch: Lua syntax check failed; keeping the current game");
            note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending);
            continue;
        }

        // Build before stopping the current game. If the source changed during
        // validation, keep the old game and debounce the newer snapshot instead.
        let mut command = lua_launch_command(
            sdk,
            loaded.as_ref(),
            launch_root.as_deref(),
            &entry,
            project_mode,
            headless,
            debug,
            log_level,
        )
        .map_err(|error| fail(2, error))?;
        command.arg("--watch-startup-gate");
        if note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending) {
            continue;
        }
        if watch_child::interrupted() {
            if let Some(mut old) = child.take() {
                old.stop();
            }
            return Ok(0);
        }
        if let Some(mut old) = child.take() {
            if !old.stop() {
                eprintln!("malvado watch: old game cleanup failed; refusing to start another");
                return Err(1);
            }
        }
        if watch_child::interrupted() {
            return Ok(0);
        }
        if note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending) {
            continue;
        }
        match ManagedChild::spawn(&mut command, true) {
            Ok(running) => {
                println!("malvado watch: running {}", entry.display());
                child = Some(running);
            }
            Err(error) => eprintln!("malvado watch: cannot start game: {error}"),
        }
        // Edits during stop/start remain visible to the next polling pass.
        note_snapshot(&mut previous, snapshot(&root, &policy), &mut pending);
    }
}

fn reject_initial_native(root: &Path, script: &Path, project_mode: bool) -> Result<(), i32> {
    let language = if project_mode {
        manifest::Loaded::resolve(root)
            .ok()
            .map(|(_, language)| language)
    } else {
        let parent = script
            .parent()
            .filter(|path| !path.as_os_str().is_empty())
            .unwrap_or(Path::new("."));
        manifest::Loaded::resolve_script(parent)
            .ok()
            .flatten()
            .map(|(_, language)| language)
    };
    if let Some(Language::C | Language::Rust) = language {
        return Err(fail(
            2,
            "--watch supports Lua only; run this native project without --watch",
        ));
    }
    Ok(())
}

fn resolve_generation(
    root: &Path,
    script: &Path,
    project_mode: bool,
) -> Result<(Option<manifest::Loaded>, PathBuf, Option<PathBuf>), String> {
    if project_mode {
        let (loaded, language) = manifest::Loaded::resolve(root)?;
        if !matches!(language, Language::Lua) {
            return Err(format!(
                "watch mode supports Lua only; this project is {language:?}. Run it without --watch"
            ));
        }
        let entry = root.join(
            loaded
                .as_ref()
                .and_then(|loaded| loaded.entry.as_deref())
                .unwrap_or(Path::new("main.lua")),
        );
        Ok((loaded, entry, Some(root.to_path_buf())))
    } else {
        let parent = script
            .parent()
            .filter(|path| !path.as_os_str().is_empty())
            .unwrap_or(Path::new("."));
        let manifest = manifest::Loaded::resolve_script(parent)?;
        if let Some((_, language)) = &manifest {
            if !matches!(language, Language::Lua) {
                return Err("watch mode supports Lua only; this directory has a native manifest. Run it without --watch".to_owned());
            }
        }
        Ok((
            manifest.map(|(loaded, _)| loaded),
            script.to_path_buf(),
            None,
        ))
    }
}

fn normalize_script(script: &Path) -> PathBuf {
    let path = if script.is_absolute() {
        script.to_path_buf()
    } else {
        std::env::current_dir().unwrap_or_default().join(script)
    };
    if let Some(parent) = path.parent() {
        if let Ok(parent) = fs::canonicalize(parent) {
            return parent.join(path.file_name().unwrap_or_default());
        }
    }
    path
}

fn policy_for(root: &Path, entry: &Path, loaded: Option<&manifest::Loaded>) -> WatchPolicy {
    let mut policy = WatchPolicy {
        files: vec![entry.to_path_buf()],
        directories: Vec::new(),
    };
    if let Some(directory) = loaded
        .and_then(|loaded| loaded.manifest.assets.as_ref())
        .and_then(|assets| assets.directory.as_deref())
    {
        let directory = root.join(directory);
        if directory.starts_with(root) {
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
    files.push(entry.to_path_buf()); // Entry validation is mandatory, including external scripts.
    files.sort();
    files.dedup();
    files
}

fn check_generation(sdk: &Sdk, files: Vec<PathBuf>) -> bool {
    for file in files {
        if watch_child::interrupted() {
            return false;
        }
        let Ok(file) = fs::canonicalize(file) else {
            eprintln!("malvado watch: cannot access Lua source for syntax check");
            return false;
        };
        let mut command = sdk.runner();
        command
            .arg("--check-lua")
            .arg(file)
            .arg("--watch-startup-gate")
            .stdout(Stdio::null());
        let mut check = match ManagedChild::spawn(&mut command, true) {
            Ok(check) => check,
            Err(error) => {
                eprintln!("malvado watch: cannot start Lua syntax checker: {error}");
                return false;
            }
        };
        match check.wait_bounded() {
            Ok(Some(status)) if status.success() => {}
            Ok(Some(_)) => return false,
            Ok(None) => return false,
            Err(error) => {
                eprintln!("malvado watch: Lua syntax checker failed: {error}");
                return false;
            }
        }
    }
    true
}

fn note_snapshot(
    previous: &mut Snapshot,
    current: Snapshot,
    pending: &mut Option<Instant>,
) -> bool {
    if *previous == current {
        return false;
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
}

fn snapshot(root: &Path, policy: &WatchPolicy) -> Snapshot {
    let mut result = BTreeMap::new();
    scan(root, root, 0, policy, &mut result);
    for path in &policy.files {
        if let Ok(metadata) = fs::symlink_metadata(path)
            && (metadata.is_file() || crate::project::is_link(&metadata))
            && let Some(stamp) = file_stamp(&metadata)
        {
            result.insert(path.strip_prefix(root).unwrap_or(path).to_path_buf(), stamp);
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
        if (bytes.starts_with(b".") || ignored_file(bytes)) && !in_asset_tree && !on_asset_path {
            continue;
        }
        if metadata.is_dir() {
            let generated = matches!(bytes, b"build" | b"dist" | b"target" | b".git")
                || bytes.starts_with(b"build-");
            if generated && !in_asset_tree && !on_asset_path {
                continue;
            }
            scan(root, &path, depth + 1, policy, result);
        } else if metadata.is_file() {
            if ignored_file(bytes) && !in_asset_tree {
                continue;
            }
            if let Some(stamp) = file_stamp(&metadata) {
                result.insert(
                    path.strip_prefix(root).unwrap_or(&path).to_path_buf(),
                    stamp,
                );
            }
        }
    }
}

fn file_stamp(metadata: &Metadata) -> Option<FileStamp> {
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
            0,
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
        fs::write(base.join("ignored.tmp"), "x").unwrap();
        fs::write(base.join("target/ignored.lua"), "bad").unwrap();
        fs::write(base.join("build-debug/ignored.lua"), "bad").unwrap();
        let before = snapshot(&base, &WatchPolicy::default());
        assert!(before.contains_key(Path::new("src/module.lua")));
        assert!(before.contains_key(Path::new("asset.png")));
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
        let policy = WatchPolicy {
            files: vec![root.join("target/entry.lua")],
            directories: vec![root.join("target/assets")],
        };
        let watched = snapshot(&root, &policy);
        assert!(watched.contains_key(Path::new("target/entry.lua")));
        assert!(watched.contains_key(Path::new("target/assets/picture.bin")));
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
        fs::write(root.join("main.lua"), "good").unwrap();
        assert!(note_snapshot(
            &mut baseline,
            snapshot(&root, &WatchPolicy::default()),
            &mut pending
        ));
        assert!(pending.is_some());
        fs::remove_dir_all(root).unwrap();
    }
}
