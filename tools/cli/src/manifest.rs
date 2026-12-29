// SPDX-License-Identifier: Apache-2.0

use std::fs;
use std::path::{Component, Path, PathBuf};

use serde::Deserialize;

#[derive(Debug, Deserialize, Default)]
#[serde(deny_unknown_fields)]
pub(crate) struct Manifest {
    pub(crate) schema_version: Option<i64>,
    pub(crate) project: Option<Project>,
    pub(crate) game: Option<Game>,
    pub(crate) window: Option<Window>,
    pub(crate) assets: Option<Assets>,
    pub(crate) debug: Option<Debug>,
    pub(crate) logging: Option<Logging>,
}

#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct Project {
    pub(crate) name: Option<String>,
    pub(crate) version: Option<String>,
    pub(crate) id: Option<String>,
    pub(crate) language: Option<String>,
    pub(crate) entry: Option<String>,
}
#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct Game {
    pub(crate) process_fps: Option<i64>,
    pub(crate) width: Option<u32>,
    pub(crate) height: Option<u32>,
    pub(crate) scale_mode: Option<String>,
}
#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct Window {
    pub(crate) title: Option<String>,
    pub(crate) width: Option<u32>,
    pub(crate) height: Option<u32>,
    pub(crate) mode: Option<String>,
    pub(crate) resizable: Option<bool>,
}
#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct Assets {
    pub(crate) directory: Option<String>,
}
#[derive(Debug, Deserialize, Default)]
#[serde(deny_unknown_fields)]
pub(crate) struct Debug {
    pub(crate) enabled: Option<bool>,
    pub(crate) fps: Option<bool>,
    pub(crate) stats: Option<bool>,
    pub(crate) colliders: Option<bool>,
    pub(crate) world: Option<bool>,
    pub(crate) bounds: Option<bool>,
    pub(crate) pivots: Option<bool>,
    pub(crate) process_ids: Option<bool>,
}
#[derive(Debug, Deserialize)]
#[serde(deny_unknown_fields)]
pub(crate) struct Logging {
    pub(crate) level: Option<String>,
}

#[derive(Debug)]
pub(crate) struct Loaded {
    pub(crate) manifest: Manifest,
    pub(crate) path: PathBuf,
    pub(crate) root: PathBuf,
    pub(crate) entry: Option<PathBuf>,
}

impl Loaded {
    pub(crate) fn read(root: &Path) -> Result<Option<Self>, String> {
        let path = root.join("malvado.toml");
        // Check the directory entry spelling instead of `exists()`: Windows
        // filesystems can otherwise treat `Malvado.toml` as the manifest.
        let exact = fs::read_dir(root)
            .map_err(|e| format!("{}: {e}", root.display()))?
            .filter_map(Result::ok)
            .any(|entry| entry.file_name() == "malvado.toml");
        if !exact {
            return Ok(None);
        }
        let source = fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
        let manifest: Manifest =
            toml::from_str(&source).map_err(|e| format!("{}: {e}", path.display()))?;
        let loaded = Self {
            manifest,
            path,
            root: root.to_path_buf(),
            entry: None,
        };
        loaded.validate()
    }

    pub(crate) fn resolve(root: &Path) -> Result<(Option<Self>, crate::project::Language), String> {
        Self::select(root, Self::read(root)?, false)
    }

    pub(crate) fn resolve_script(
        root: &Path,
    ) -> Result<Option<(Self, crate::project::Language)>, String> {
        if !root.join("malvado.toml").exists() {
            return Ok(None);
        }
        Self::resolve_present(root, true)
    }

    pub(crate) fn resolve_present(
        root: &Path,
        explicit_script: bool,
    ) -> Result<Option<(Self, crate::project::Language)>, String> {
        let Some(loaded) = Self::read(root)? else {
            return Ok(None);
        };
        let (loaded, language) = Self::select(root, Some(loaded), explicit_script)?;
        Ok(loaded.map(|loaded| (loaded, language)))
    }

    fn select(
        root: &Path,
        loaded: Option<Self>,
        explicit_script: bool,
    ) -> Result<(Option<Self>, crate::project::Language), String> {
        let language = match loaded
            .as_ref()
            .and_then(|v| v.manifest.project.as_ref())
            .and_then(|p| p.language.as_deref())
        {
            Some("lua") => crate::project::Language::Lua,
            Some("c") => crate::project::Language::C,
            Some("rust") => crate::project::Language::Rust,
            _ => {
                let detected = crate::project::detect(root, crate::sdk::NATIVE_PROJECTS)
                    .map_err(str::to_owned)?;
                if let Some(loaded) = &loaded
                    && loaded.entry.is_some()
                    && !matches!(detected, crate::project::Language::Lua)
                {
                    return Err(format!(
                        "{}: Ambiguous project: entry cannot coexist with a C or Rust entry without an explicit language",
                        loaded.path.display()
                    ));
                }
                detected
            }
        };
        if let Some(config) = &loaded {
            let m = &config.manifest;
            let native = matches!(
                language,
                crate::project::Language::C | crate::project::Language::Rust
            );
            if native && m.project.as_ref().is_some_and(|p| p.entry.is_some()) {
                return Err(format!(
                    "{}: entry: not supported for native projects",
                    config.path.display()
                ));
            }
            if native
                && m.window.as_ref().is_some_and(|w| {
                    w.title.is_some() || w.width.is_some() || w.height.is_some() || w.mode.is_some()
                })
            {
                return Err(format!(
                    "{}: window: not supported for native projects",
                    config.path.display()
                ));
            }
            if native
                && m.game.as_ref().is_some_and(|g| {
                    g.width.is_some() || g.height.is_some() || g.scale_mode.is_some()
                })
            {
                return Err(format!(
                    "{}: game.width/game.height/scale_mode: not supported for native projects",
                    config.path.display()
                ));
            }
            if native && m.game.as_ref().is_some_and(|g| g.process_fps.is_some()) {
                return Err(format!(
                    "{}: game.process_fps: not supported for native projects",
                    config.path.display()
                ));
            }
            if native
                && m.debug.as_ref().is_some_and(|d| {
                    d.enabled.is_some()
                        || d.fps.is_some()
                        || d.stats.is_some()
                        || d.colliders.is_some()
                        || d.world.is_some()
                        || d.bounds.is_some()
                        || d.pivots.is_some()
                        || d.process_ids.is_some()
                })
            {
                return Err(format!(
                    "{}: debug: not supported for native projects",
                    config.path.display()
                ));
            }
            if native && m.logging.as_ref().is_some_and(|l| l.level.is_some()) {
                return Err(format!(
                    "{}: logging.level: not supported for native projects",
                    config.path.display()
                ));
            }
            match language {
                crate::project::Language::Lua
                    if m.project.as_ref().is_some_and(|p| p.entry.is_some()) => {}
                crate::project::Language::Lua
                    if !explicit_script && !root.join("main.lua").is_file() =>
                {
                    return Err(format!(
                        "{}: language: Lua project has no main.lua",
                        config.path.display()
                    ));
                }
                crate::project::Language::C if !crate::project::native_project(root) => {
                    return Err(format!(
                        "{}: language: C project requires main.c and CMakeLists.txt",
                        config.path.display()
                    ));
                }
                crate::project::Language::Rust if !root.join("Cargo.toml").is_file() => {
                    return Err(format!(
                        "{}: language: Rust project requires Cargo.toml",
                        config.path.display()
                    ));
                }
                _ => {}
            }
        }
        Ok((loaded, language))
    }

    fn validate(mut self) -> Result<Option<Self>, String> {
        let error =
            |field: &str, message: &str| format!("{}: {field}: {message}", self.path.display());
        if self.manifest.schema_version.is_some_and(|v| v != 1) {
            return Err(error("schema_version", "must be 1"));
        }
        if let Some(project) = &self.manifest.project {
            for (field, value) in [
                ("project.name", &project.name),
                ("project.version", &project.version),
                ("project.id", &project.id),
            ] {
                if value.as_ref().is_some_and(|s| {
                    s.is_empty() || s.len() > 4096 || s.chars().any(char::is_control)
                }) {
                    return Err(error(
                        field,
                        "must be nonempty, at most 4096 UTF-8 bytes, and contain no control characters",
                    ));
                }
            }
        }
        if self
            .manifest
            .project
            .as_ref()
            .and_then(|p| p.language.as_deref())
            .is_some_and(|v| !matches!(v, "lua" | "c" | "rust"))
        {
            return Err(error("language", "must be lua, c, or rust"));
        }
        if self
            .manifest
            .game
            .as_ref()
            .and_then(|v| v.process_fps)
            .is_some_and(|v| !(0..=60).contains(&v))
        {
            return Err(error("game.process_fps", "must be between 0 and 60"));
        }
        if let Some(game) = &self.manifest.game {
            if game.width.is_some() != game.height.is_some() {
                return Err(error("game", "width and height must be provided together"));
            }
            if let (Some(width), Some(height)) = (game.width, game.height)
                && (width == 0
                    || height == 0
                    || width > 4096
                    || height > 4096
                    || u64::from(width) * u64::from(height) > 4_194_304)
            {
                return Err(error("game", "dimensions exceed the supported resolution"));
            }
            if game
                .scale_mode
                .as_deref()
                .is_some_and(|v| !matches!(v, "integer" | "fit"))
            {
                return Err(error("game.scale_mode", "must be integer or fit"));
            }
            if game.scale_mode.is_some() && game.width.is_none() {
                return Err(error("game.scale_mode", "requires game width and height"));
            }
        }
        if self
            .manifest
            .logging
            .as_ref()
            .and_then(|v| v.level.as_deref())
            .is_some_and(|level| !crate::diagnostics::LOG_LEVELS.contains(&level))
        {
            return Err(error(
                "logging.level",
                "must be trace, debug, info, warn, error, or off",
            ));
        }
        if self
            .manifest
            .window
            .as_ref()
            .and_then(|v| v.title.as_ref())
            .is_some_and(|title| title.is_empty() || title.chars().any(char::is_control))
        {
            return Err(error(
                "window.title",
                "must be nonempty and contain no control characters",
            ));
        }
        if self.manifest.window.as_ref().is_some_and(|w| {
            w.width.is_some_and(|v| v == 0 || v > i32::MAX as u32)
                || w.height.is_some_and(|v| v == 0 || v > i32::MAX as u32)
        }) {
            return Err(error(
                "window",
                "dimensions must be positive integers in C int range",
            ));
        }
        if self
            .manifest
            .window
            .as_ref()
            .and_then(|window| window.mode.as_deref())
            .is_some_and(|mode| !matches!(mode, "windowed" | "borderless" | "fullscreen"))
        {
            return Err(error(
                "window.mode",
                "must be windowed, borderless, or fullscreen",
            ));
        }
        if let Some(value) = self
            .manifest
            .project
            .as_ref()
            .and_then(|p| p.entry.as_deref())
        {
            self.entry = Some(self.portable_path("project.entry", value, true)?);
        }
        if let Some(value) = self
            .manifest
            .assets
            .as_ref()
            .and_then(|v| v.directory.as_deref())
        {
            self.portable_path("assets.directory", value, false)?;
        }
        for (field, value) in [
            (
                "window.title",
                self.manifest
                    .window
                    .as_ref()
                    .and_then(|v| v.title.as_deref()),
            ),
            (
                "project.name",
                self.manifest
                    .project
                    .as_ref()
                    .and_then(|v| v.name.as_deref()),
            ),
        ] {
            if value.is_some_and(|value| value.len() > 4096) {
                return Err(error(
                    field,
                    "must be at most 4096 UTF-8 bytes in launcher metadata",
                ));
            }
        }
        let packet = self.startup_packet(true);
        if packet.len() > 16384 {
            return Err(error(
                "project/window/assets",
                "generated startup data exceeds the 16384-byte launcher limit",
            ));
        }
        Ok(Some(self))
    }

    fn portable_path(&self, field: &str, value: &str, file: bool) -> Result<PathBuf, String> {
        let path = Path::new(value);
        let invalid = || {
            format!(
                "{}: {field}: must be a portable relative path without hidden, build, or dist components",
                self.path.display()
            )
        };
        if value.len() > if file { 4095 } else { 4094 } {
            return Err(format!(
                "{}: {field}: must be at most {} UTF-8 bytes for launcher paths",
                self.path.display(),
                if file { 4095 } else { 4094 }
            ));
        }
        if value.is_empty()
            || path.is_absolute()
            || value.contains('\\')
            || value.chars().any(char::is_control)
            || value.split('/').any(|part| {
                part.is_empty()
                    || part == "."
                    || part == ".."
                    || part.starts_with('.')
                    || part
                        .chars()
                        .last()
                        .is_some_and(|character| matches!(character, ' ' | '.'))
                    || part.chars().any(|character| {
                        matches!(character, '<' | '>' | ':' | '"' | '|' | '?' | '*')
                    })
                    || windows_reserved_name(part)
            })
            || path
                .components()
                .any(|c| !matches!(c, Component::Normal(_)))
        {
            return Err(invalid());
        }
        if path.components().any(|c| match c {
            Component::Normal(v) => {
                let s = v.to_string_lossy();
                s == "build" || s == "dist"
            }
            _ => true,
        }) {
            return Err(invalid());
        }
        let mut current = self.root.clone();
        for component in path.components() {
            current.push(component);
            let metadata = fs::symlink_metadata(&current).map_err(|_| {
                format!(
                    "{}: {field}: path does not exist: {}",
                    self.path.display(),
                    value
                )
            })?;
            if crate::project::is_link(&metadata) {
                return Err(format!(
                    "{}: {field}: symlink components are not allowed: {}",
                    self.path.display(),
                    value
                ));
            }
        }
        let metadata = fs::metadata(self.root.join(path))
            .map_err(|e| format!("{}: {field}: {e}", self.path.display()))?;
        if (file && !metadata.is_file()) || (!file && !metadata.is_dir()) {
            return Err(format!(
                "{}: {field}: expected an existing {}",
                self.path.display(),
                if file { "file" } else { "directory" }
            ));
        }
        if file && path.extension().is_none_or(|v| v != "lua") {
            return Err(format!(
                "{}: project.entry: must use the .lua extension",
                self.path.display()
            ));
        }
        Ok(path.to_path_buf())
    }

    /// Build the private v1 runner packet. Strings are UTF-8 bytes encoded as hex;
    /// fields are semicolon-separated and never interpreted as code. Authoring
    /// runs can apply manifest debug settings; portable launchers do not.
    pub(crate) fn startup_packet(&self, authoring: bool) -> String {
        let mut fields = vec!["v1".to_owned()];
        let m = &self.manifest;
        if let Some(window) = &m.window {
            if let Some(value) = window.width {
                fields.push(format!("w={value}"));
            }
            if let Some(value) = window.height {
                fields.push(format!("h={value}"));
            }
            if let Some(value) = &window.title {
                fields.push(format!("t={}", hex(value)));
            }
            if let Some(value) = &window.mode {
                fields.push(format!("m={value}"));
            }
            if let Some(value) = window.resizable {
                fields.push(format!("z={}", u8::from(value)));
            }
        }
        if let Some(value) = m.project.as_ref().and_then(|p| p.name.as_ref()) {
            fields.push(format!("n={}", hex(value)));
        }
        if let Some(value) = m.project.as_ref().and_then(|p| p.version.as_ref()) {
            fields.push(format!("v={}", hex(value)));
        }
        if let Some(value) = m.project.as_ref().and_then(|p| p.id.as_ref()) {
            fields.push(format!("i={}", hex(value)));
        }
        if let Some(value) = m.game.as_ref().and_then(|g| g.process_fps) {
            fields.push(format!("f={value}"));
        }
        if let Some(game) = &m.game
            && let (Some(width), Some(height)) = (game.width, game.height)
        {
            let mode = if game.scale_mode.as_deref() == Some("fit") {
                "f"
            } else {
                "i"
            };
            fields.push(format!("q={width},{height},{mode}"));
        }
        if let Some(value) = m.assets.as_ref().and_then(|a| a.directory.as_ref()) {
            fields.push(format!("a={}", hex(value)));
        }
        if authoring && let Some(debug) = &m.debug {
            use crate::diagnostics as bits;

            let mut mask = 0u32;
            let mut enabled = 0u32;
            for (value, bit) in [
                (debug.fps, bits::FPS),
                (debug.stats, bits::STATS),
                (debug.colliders, bits::COLLIDERS),
                (debug.world, bits::WORLD),
                (debug.bounds, bits::BOUNDS),
                (debug.pivots, bits::PIVOTS),
                (debug.process_ids, bits::PROCESS_IDS),
            ] {
                if let Some(value) = value {
                    mask |= bit;
                    if value {
                        enabled |= bit;
                    }
                }
            }
            let preset = debug.enabled == Some(true);
            if debug.enabled == Some(false) {
                mask |= bits::DEBUG_LAYERS
                    .iter()
                    .fold(0, |all, &(_, bit)| all | bit);
            }
            if mask != 0 || preset {
                fields.push(format!("d={},{mask},{enabled}", u8::from(preset)));
            }
        }
        fields.join(";")
    }
}

impl Loaded {
    /// Metadata-only v1 packet consumed by implicit native context constructors.
    pub(crate) fn game_info_packet(&self) -> String {
        let project = self.manifest.project.as_ref();
        let mut fields = vec!["v1".to_owned()];
        for (key, value) in [
            ("n", project.and_then(|p| p.name.as_deref())),
            ("v", project.and_then(|p| p.version.as_deref())),
            ("i", project.and_then(|p| p.id.as_deref())),
        ] {
            if let Some(value) = value {
                fields.push(format!("{key}={}", hex(value)));
            }
        }
        fields.join(";")
    }
}

fn windows_reserved_name(component: &str) -> bool {
    let stem = component.split('.').next().unwrap_or_default();
    matches!(
        stem.to_ascii_uppercase().as_str(),
        "CON" | "PRN" | "AUX" | "NUL"
    ) || [b"COM".as_slice(), b"LPT".as_slice()].iter().any(|prefix| {
        let bytes = stem.as_bytes();
        bytes.len() == 4
            && bytes[..3].eq_ignore_ascii_case(prefix)
            && matches!(bytes[3], b'1'..=b'9')
    })
}

fn hex(value: &str) -> String {
    value
        .as_bytes()
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn validates_typed_manifest_and_paths() {
        let root = std::env::temp_dir().join(format!("malvado-manifest-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("game files")).unwrap();
        fs::write(root.join("game files/main.lua"), "").unwrap();
        fs::write(
            root.join("malvado.toml"),
            "schema_version=1\n[project]\nlanguage='lua'\nentry='game files/main.lua'\n[debug]\n",
        )
        .unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert_eq!(
            loaded.entry.as_deref(),
            Some(Path::new("game files/main.lua"))
        );
        fs::write(root.join("malvado.toml"), "schema_version=2\n").unwrap();
        assert!(Loaded::read(&root).unwrap_err().contains("schema_version"));
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn rejects_parent_and_unknown_fields() {
        let root =
            std::env::temp_dir().join(format!("malvado-manifest-invalid-{}", std::process::id()));
        fs::create_dir_all(&root).unwrap();
        for contents in [
            "[project]\nentry='../main.lua'",
            "unknown=true",
            "language='lua'",
            "entry='main.lua'",
        ] {
            fs::write(root.join("malvado.toml"), contents).unwrap();
            assert!(Loaded::read(&root).is_err());
        }
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn validates_portable_path_spelling_and_launcher_limits() {
        let root =
            std::env::temp_dir().join(format!("malvado-manifest-paths-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("game files")).unwrap();
        fs::write(root.join("game files/été.lua"), "").unwrap();
        for value in ["game files/été.lua"] {
            fs::write(
                root.join("malvado.toml"),
                format!("[project]\nlanguage='lua'\nentry='{value}'\n"),
            )
            .unwrap();
            assert!(Loaded::read(&root).unwrap().is_some());
        }
        for value in [
            "game files//été.lua",
            "game files/./été.lua",
            "game files/../été.lua",
            "game files/.hidden/été.lua",
            "game files/CON.lua",
            "game files/name. /été.lua",
        ] {
            fs::write(
                root.join("malvado.toml"),
                format!("[project]\nlanguage='lua'\nentry='{value}'\n"),
            )
            .unwrap();
            assert!(Loaded::read(&root).is_err(), "accepted {value:?}");
        }
        fs::write(
            root.join("malvado.toml"),
            format!("[project]\nlanguage='lua'\nentry='{}'\n", "é".repeat(2048)),
        )
        .unwrap();
        let error = Loaded::read(&root).unwrap_err();
        assert!(error.contains("project.entry"), "{error}");
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn startup_limits_count_utf8_and_the_complete_packet() {
        let root =
            std::env::temp_dir().join(format!("malvado-startup-limit-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir(&root).unwrap();
        let file = root.join("malvado.toml");
        for (size, accepted) in [(2048, true), (2049, false)] {
            fs::write(&file, format!("[window]\ntitle='{}'\n", "é".repeat(size))).unwrap();
            let result = Loaded::read(&root);
            if accepted {
                assert!(result.unwrap().is_some());
            } else {
                assert!(result.unwrap_err().contains("window.title"));
            }
        }
        let title = "é".repeat(2048);
        let name = "x".repeat(8188 - title.len());
        let text = format!("[project]\nname='{name}'\n[window]\ntitle='{title}'\n");
        fs::write(&file, &text).unwrap();
        assert_eq!(
            Loaded::read(&root)
                .unwrap()
                .unwrap()
                .startup_packet(true)
                .len(),
            16384
        );
        fs::write(&file, format!("{text}[debug]\nbounds=true\n")).unwrap();
        assert!(Loaded::read(&root).unwrap_err().contains("16384"));
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn resolves_explicit_and_inferred_project_entries() {
        let root =
            std::env::temp_dir().join(format!("malvado-manifest-select-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        fs::write(
            root.join("Cargo.toml"),
            "[package]\nname='game'\nversion='0.1.0'\nedition='2024'\n",
        )
        .unwrap();
        fs::write(root.join("loose.lua"), "").unwrap();
        let manifest = root.join("malvado.toml");
        fs::write(&manifest, "[project]\nlanguage='lua'\n").unwrap();
        assert!(Loaded::resolve(&root).unwrap_err().contains("main.lua"));
        assert!(matches!(
            Loaded::resolve_script(&root).unwrap(),
            Some((_, crate::project::Language::Lua))
        ));
        fs::write(&manifest, "[project]\nlanguage='lua'\nentry='loose.lua'\n").unwrap();
        let (loaded, language) = Loaded::resolve(&root).unwrap();
        assert!(matches!(language, crate::project::Language::Lua));
        assert_eq!(
            loaded.unwrap().entry.as_deref(),
            Some(Path::new("loose.lua"))
        );
        fs::write(root.join("main.lua"), "").unwrap();
        fs::write(&manifest, "").unwrap();
        assert!(Loaded::resolve(&root).unwrap_err().contains("Ambiguous"));
        fs::write(&manifest, "[project]\nlanguage='lua'\n").unwrap();
        assert!(matches!(
            Loaded::resolve(&root).unwrap().1,
            crate::project::Language::Lua
        ));
        assert!(Loaded::resolve(&root).unwrap().0.unwrap().entry.is_none());
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn rejects_lua_startup_fields_for_both_native_languages() {
        let root =
            std::env::temp_dir().join(format!("malvado-manifest-native-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir(&root).unwrap();
        for marker in ["Cargo.toml", "main.c", "CMakeLists.txt"] {
            fs::write(root.join(marker), "").unwrap();
        }
        for language in ["c", "rust"] {
            for (field, settings) in [
                ("window", "[window]\nwidth=640"),
                ("window", "[window]\nmode='borderless'"),
                ("game.process_fps", "[game]\nprocess_fps=20"),
                (
                    "game.width/game.height/scale_mode",
                    "[game]\nwidth=320\nheight=200",
                ),
                ("logging.level", "[logging]\nlevel='info'"),
                ("debug", "[debug]\nenabled=false"),
            ] {
                fs::write(
                    root.join("malvado.toml"),
                    format!("[project]\nlanguage='{language}'\n{settings}\n"),
                )
                .unwrap();
                assert!(
                    Loaded::resolve(&root)
                        .unwrap_err()
                        .contains(&format!("{field}: not supported"))
                );
            }
        }
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn validates_and_packets_virtual_game_resolution() {
        let root =
            std::env::temp_dir().join(format!("malvado-game-resolution-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        let file = root.join("malvado.toml");
        fs::write(
            &file,
            "[project]\nlanguage='lua'\n[game]\nwidth=320\nheight=200\nscale_mode='fit'\n",
        )
        .unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert!(loaded.startup_packet(true).contains("q=320,200,f"));
        assert!(loaded.startup_packet(false).contains("q=320,200,f"));
        for invalid in [
            "[game]\nwidth=320",
            "[game]\nheight=200",
            "[game]\nwidth=4097\nheight=10",
            "[game]\nwidth=4096\nheight=1025",
            "[game]\nwidth=320\nheight=200\nscale_mode='smooth'",
            "[game]\nscale_mode='fit'",
        ] {
            fs::write(&file, invalid).unwrap();
            assert!(Loaded::read(&root).is_err(), "accepted {invalid:?}");
        }
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn validates_and_packets_only_exact_window_modes() {
        let root = std::env::temp_dir().join(format!("malvado-window-mode-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        for mode in ["windowed", "borderless", "fullscreen"] {
            fs::write(
                root.join("malvado.toml"),
                format!("[window]\nmode='{mode}'\n"),
            )
            .unwrap();
            let loaded = Loaded::read(&root).unwrap().unwrap();
            assert_eq!(loaded.startup_packet(true), format!("v1;m={mode}"));
            assert_eq!(loaded.startup_packet(false), format!("v1;m={mode}"));
        }
        for mode in ["Windowed", "Borderless", "Fullscreen", "maximized", ""] {
            fs::write(
                root.join("malvado.toml"),
                format!("[window]\nmode='{mode}'\n"),
            )
            .unwrap();
            assert!(
                Loaded::read(&root).unwrap_err().contains("window.mode"),
                "{mode}"
            );
        }
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn packets_explicit_resizable_false_and_omits_default() {
        let root = std::env::temp_dir().join(format!("malvado-resizable-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        fs::write(root.join("malvado.toml"), "[window]\nresizable = false\n").unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert_eq!(loaded.startup_packet(true), "v1;z=0");
        assert_eq!(loaded.startup_packet(false), "v1;z=0");
        fs::write(root.join("malvado.toml"), "[window]\nresizable = true\n").unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert_eq!(loaded.startup_packet(true), "v1;z=1");
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn discovers_only_exact_lowercase_manifest_name() {
        let root =
            std::env::temp_dir().join(format!("malvado-manifest-case-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        fs::write(root.join("Malvado.toml"), "schema_version=1\n").unwrap();
        assert!(Loaded::read(&root).unwrap().is_none());
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn portable_packet_omits_authoring_debug_and_authoring_uses_default_preset() {
        let root = std::env::temp_dir().join(format!("malvado-packet-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).unwrap();
        fs::write(root.join("main.lua"), "").unwrap();
        fs::write(root.join("malvado.toml"), "[debug]\nenabled=true\n").unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert_eq!(loaded.startup_packet(false), "v1");
        assert_eq!(loaded.startup_packet(true), "v1;d=1,0,0");
        fs::write(
            root.join("malvado.toml"),
            "[debug]\nenabled=false\ncolliders=true\n",
        )
        .unwrap();
        let loaded = Loaded::read(&root).unwrap().unwrap();
        assert_eq!(loaded.startup_packet(true), "v1;d=0,127,4");
        fs::remove_dir_all(root).unwrap();
    }
}
