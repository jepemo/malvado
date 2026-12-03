// SPDX-License-Identifier: Apache-2.0

use std::fmt::Write as _;
use std::fs::{self, Metadata, OpenOptions};
use std::io::Write as _;
use std::path::Path;

use crate::sdk::canonical_path;

#[derive(Clone, Copy, Debug)]
pub(crate) enum Language {
    Lua,
    C,
    Rust,
}

pub(crate) fn detect(directory: &Path, native_projects: bool) -> Result<Language, &'static str> {
    let lua = directory.join("main.lua").is_file();
    let native = native_projects && native_project(directory);
    if directory.join("Cargo.toml").is_file() {
        if lua || native {
            return Err("Ambiguous project: Cargo.toml cannot coexist with a Lua or C entry");
        }
        Ok(Language::Rust)
    } else if native && !lua {
        Ok(Language::C)
    } else {
        Ok(Language::Lua)
    }
}

pub(crate) fn native_project(directory: &Path) -> bool {
    regular_entry(&directory.join("main.c")) && regular_entry(&directory.join("CMakeLists.txt"))
}

pub(crate) fn regular_entry(path: &Path) -> bool {
    fs::symlink_metadata(path).is_ok_and(|metadata| metadata.is_file() && !is_link(&metadata))
}

pub(crate) fn is_link(metadata: &Metadata) -> bool {
    #[cfg(windows)]
    {
        use std::os::windows::fs::MetadataExt;
        const FILE_ATTRIBUTE_REPARSE_POINT: u32 = 0x400;
        metadata.file_attributes() & FILE_ATTRIBUTE_REPARSE_POINT != 0
    }
    #[cfg(not(windows))]
    {
        metadata.is_symlink()
    }
}

pub(crate) fn visit_lua_files(
    directory: &Path,
    path: &Path,
    depth: u32,
    for_export: bool,
    visit: &mut impl FnMut(&Path) -> bool,
) -> bool {
    if depth > 64 {
        eprintln!("Directory nesting exceeds 64: {}", path.display());
        return false;
    }
    let entries = match fs::read_dir(directory.join(path)) {
        Ok(entries) => entries,
        Err(error) => {
            eprintln!("Cannot read directory {}: {error}", path.display());
            return false;
        }
    };
    let mut ok = true;
    for entry in entries {
        let entry = match entry {
            Ok(entry) => entry,
            Err(error) => {
                eprintln!("Cannot read entry in {}: {error}", path.display());
                ok = false;
                continue;
            }
        };
        let name = entry.file_name();
        if name.as_encoded_bytes().starts_with(b".") {
            continue;
        }
        let child = path.join(&name);
        // Use the entry metadata so checks skip symbolic links and Windows junctions.
        let metadata = match entry.metadata() {
            Ok(metadata) => metadata,
            Err(error) => {
                eprintln!("Cannot read {}: {error}", child.display());
                ok = false;
                continue;
            }
        };
        if is_link(&metadata) {
            continue;
        }
        if metadata.is_dir() {
            let name = name.as_encoded_bytes();
            if for_export && (name == b"build" || name == b"dist") {
                continue;
            }
            ok &= visit_lua_files(directory, &child, depth + 1, for_export, visit);
        } else if metadata.is_file() && name.as_encoded_bytes().ends_with(b".lua") {
            ok &= visit(&child);
        }
    }
    ok
}

pub(crate) fn scaffold_c(path: &Path) -> Result<(), String> {
    let manifest = "schema_version = 1\n\n[project]\nlanguage = \"c\"\n";
    scaffold_files(
        path,
        &[
            ("main.c", include_str!("../templates/main.c.in")),
            (
                "CMakeLists.txt",
                include_str!("../templates/CMakeLists.txt.in"),
            ),
            ("malvado.toml", manifest),
        ],
    )?;
    println!(
        "Created {}. Configure with CMake and the Malvado SDK.",
        path.display()
    );
    Ok(())
}

pub(crate) fn scaffold_lua(path: &Path, types: Option<&Path>) -> Result<(), String> {
    scaffold_files(
        path,
        &[
            ("main.lua", include_str!("../templates/main.lua")),
            (
                "malvado.toml",
                "schema_version = 1\n\n[project]\nlanguage = \"lua\"\n",
            ),
        ],
    )?;
    let config = types.and_then(lua_config);
    let config_path = path.join(".luarc.json");
    match config {
        Some(config) => {
            if let Err(error) = write_new(&config_path, &config) {
                eprintln!("{error}");
                println!("Note: .luarc.json was not created.");
            }
        }
        None => println!("Note: no installed SDK types found; .luarc.json was not created."),
    }
    println!(
        "Created {}. Enter the directory and run: malvado run",
        path.display()
    );
    Ok(())
}

pub(crate) fn scaffold_files(path: &Path, files: &[(&str, &str)]) -> Result<(), String> {
    fs::create_dir(path).map_err(|error| format!("Cannot create project directory: {error}"))?;
    for (index, &(name, content)) in files.iter().enumerate() {
        if let Err(error) = write_new(&path.join(name), content) {
            for &(created, _) in &files[..index] {
                let _ = fs::remove_file(path.join(created));
            }
            let _ = fs::remove_dir(path);
            return Err(error);
        }
    }
    Ok(())
}

fn write_new(path: &Path, content: &str) -> Result<(), String> {
    // Match native text output even if Git checked out the template with CRLF.
    #[cfg(windows)]
    let content = content.replace("\r\n", "\n").replace('\n', "\r\n");
    write_exclusive(path, content.as_bytes())
}

pub(crate) fn write_exclusive(path: &Path, content: &[u8]) -> Result<(), String> {
    let mut file = OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(path)
        .map_err(|error| format!("{}: {error}", path.display()))?;
    let result = file.write_all(content);
    drop(file);
    result.map_err(|error| {
        let _ = fs::remove_file(path);
        format!("Cannot write {}: {error}", path.display())
    })
}

fn lua_config(types: &Path) -> Option<String> {
    let types = canonical_path(types).ok()?;
    if !types.is_dir() {
        return None;
    }
    let path = types.to_str()?;
    let library = json_string(&format!("{path}/lib"));
    let globals = json_string(&format!("{path}/globals"));
    Some(format!(
        "{{\n  \"runtime.version\": \"Lua 5.4\",\n  \"workspace.library\": [\n    {library},\n    {globals}\n  ],\n  \"workspace.checkThirdParty\": false\n}}\n"
    ))
}

fn json_string(value: &str) -> String {
    let mut out = String::from("\"");
    for character in value.chars() {
        match character {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\u{0}'..='\u{1f}' => write!(out, "\\u{:04x}", u32::from(character))
                .expect("writing to a String succeeds"),
            _ => out.push(character),
        }
    }
    out.push('"');
    out
}

pub(crate) fn project_path(path: &Path) -> bool {
    let bytes = path.as_os_str().as_encoded_bytes();
    !bytes.is_empty() && !bytes.starts_with(b"-") && bytes.len() <= 4096
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn scaffold_failure_rolls_back_created_files() {
        let root = std::env::temp_dir().join(format!("malvado-scaffold-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir(&root).unwrap();
        let project = root.join("game");
        // A duplicate destination forces the exclusive manifest write to fail.
        let error = scaffold_files(
            &project,
            &[("main.lua", ""), ("malvado.toml", ""), ("malvado.toml", "")],
        )
        .unwrap_err();
        assert!(error.contains("malvado.toml"));
        assert!(!project.exists());
        fs::remove_dir_all(root).unwrap();
    }
}
