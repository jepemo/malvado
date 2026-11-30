// SPDX-License-Identifier: Apache-2.0

use std::env;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::Command;

use crate::project::regular_entry;

pub(crate) const VERSION: &str = env!("MALVADO_SPIKE_VERSION");
pub(crate) const NATIVE_PROJECTS: bool =
    matches!(env!("MALVADO_SPIKE_NATIVE_PROJECTS").as_bytes(), b"1");
pub(crate) const HAS_ASSETS: bool = matches!(env!("MALVADO_SPIKE_HAS_ASSETS").as_bytes(), b"1");

pub(crate) struct Sdk {
    directory: PathBuf,
}

impl Sdk {
    pub(crate) fn locate() -> Result<Self, String> {
        let executable = env::current_exe().map_err(|error| error.to_string())?;
        let directory = executable
            .parent()
            .ok_or_else(|| format!("Cannot locate the directory of {}", executable.display()))?;
        Ok(Self {
            directory: directory.to_path_buf(),
        })
    }

    pub(crate) fn load() -> Result<Self, String> {
        let sdk = Self::locate()?;
        let metadata_path = sdk.directory.join(env!("MALVADO_SPIKE_METADATA_REL"));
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
        Ok(sdk)
    }

    pub(crate) fn runner(&self) -> Command {
        Command::new(self.directory.join(env!("MALVADO_SPIKE_RUNNER_REL")))
    }

    pub(crate) fn lua_types(&self) -> Option<PathBuf> {
        NATIVE_PROJECTS.then(|| self.directory.join(env!("MALVADO_SPIKE_TYPES_REL")))
    }

    pub(crate) fn rust_sources(&self) -> Option<PathBuf> {
        if !NATIVE_PROJECTS {
            return None;
        }
        let dependency = self
            .prefix()
            .ok()?
            .join(env!("MALVADO_SPIKE_RUST_CRATE_REL"));
        #[cfg(windows)]
        let dependency = PathBuf::from(dependency.to_str()?.replace('\\', "/"));
        regular_entry(&dependency.join("Cargo.toml")).then_some(dependency)
    }

    pub(crate) fn graphical_prefix(&self) -> Result<PathBuf, String> {
        if !NATIVE_PROJECTS {
            return Err("graphical support is unavailable in this build".to_owned());
        }
        for native in [false, true] {
            verify_file_access(&self.game_launcher(native), true)?;
        }

        let notices = self.notices_directory();
        for name in [
            "LICENSE",
            "Lua-readme.html",
            "raylib-LICENSE",
            "raylib-NOTICES.txt",
        ] {
            verify_file_access(&notices.join(name), false)?;
        }
        if HAS_ASSETS {
            verify_file_access(&notices.join("cJSON-LICENSE"), false)?;
        }

        self.prefix()
    }

    pub(crate) fn game_launcher(&self, native: bool) -> PathBuf {
        let name = if native {
            "malvado-native-game"
        } else {
            "malvado-game"
        };
        self.directory
            .join(env!("MALVADO_SPIKE_LAUNCHERS_REL"))
            .join(format!("{name}{}", env::consts::EXE_SUFFIX))
    }

    pub(crate) fn notices_directory(&self) -> PathBuf {
        self.directory.join(env!("MALVADO_SPIKE_NOTICES_REL"))
    }

    pub(crate) fn android_packager(&self) -> PathBuf {
        self.directory
            .join(env!("MALVADO_SPIKE_ANDROID_EXPORT_REL"))
    }

    fn prefix(&self) -> Result<PathBuf, String> {
        let prefix = self.directory.join(env!("MALVADO_SPIKE_PREFIX_REL"));
        canonical_path(&prefix).map_err(|error| format!("{}: {error}", prefix.display()))
    }
}

pub(crate) fn canonical_path(path: &Path) -> io::Result<PathBuf> {
    let path = fs::canonicalize(path)?;
    #[cfg(windows)]
    {
        // CMake and LuaLS use ordinary paths with forward slashes.
        let path = path
            .to_str()
            .ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, "path is not valid Unicode"))?
            .replace('\\', "/");
        if let Some(unc) = path.strip_prefix("//?/UNC/") {
            return Ok(PathBuf::from(format!("//{unc}")));
        }
        Ok(PathBuf::from(path.strip_prefix("//?/").unwrap_or(&path)))
    }
    #[cfg(not(windows))]
    {
        Ok(path)
    }
}

fn verify_file_access(path: &Path, executable: bool) -> Result<(), String> {
    if path.is_file() && can_access(path, executable) {
        return Ok(());
    }
    Err(format!("cannot access {}", path.display()))
}

#[cfg(unix)]
fn can_access(path: &Path, executable: bool) -> bool {
    const READ: std::ffi::c_int = 4;
    unix_access(path, READ | if executable { EXECUTE } else { 0 })
}

#[cfg(unix)]
const EXECUTE: std::ffi::c_int = 1;

#[cfg(unix)]
pub(crate) fn executable_file(path: &Path) -> bool {
    path.is_file() && unix_access(path, EXECUTE)
}

#[cfg(unix)]
fn unix_access(path: &Path, mode: std::ffi::c_int) -> bool {
    use std::ffi::{CString, c_char, c_int};
    use std::os::unix::ffi::OsStrExt;

    unsafe extern "C" {
        fn access(path: *const c_char, mode: c_int) -> c_int;
    }
    let Ok(path) = CString::new(path.as_os_str().as_bytes()) else {
        return false;
    };
    // The C SDK also checks access without launching the file.
    unsafe { access(path.as_ptr(), mode) == 0 }
}

#[cfg(windows)]
fn can_access(path: &Path, _executable: bool) -> bool {
    fs::File::open(path).is_ok()
}
