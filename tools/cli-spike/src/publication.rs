// SPDX-License-Identifier: Apache-2.0

use std::io;
use std::path::{Path, PathBuf};

#[cfg(unix)]
pub(crate) fn stage(parent: &Path) -> io::Result<PathBuf> {
    use std::ffi::{CStr, CString, OsStr, c_char};
    use std::os::unix::ffi::OsStrExt;

    unsafe extern "C" {
        fn mkdtemp(template: *mut c_char) -> *mut c_char;
    }

    let template = parent.join(".malvado-export-XXXXXX");
    let mut buffer = CString::new(template.as_os_str().as_bytes())?.into_bytes_with_nul();
    // mkdtemp creates a private directory and replaces the suffix in this buffer.
    let result = unsafe { mkdtemp(buffer.as_mut_ptr().cast()) };
    if result.is_null() {
        return Err(io::Error::last_os_error());
    }
    // The returned pointer refers to the still-live, NUL-terminated buffer.
    let name = unsafe { CStr::from_ptr(result) };
    Ok(OsStr::from_bytes(name.to_bytes()).into())
}

#[cfg(windows)]
pub(crate) fn stage(parent: &Path) -> io::Result<PathBuf> {
    use std::ffi::c_void;

    #[link(name = "bcrypt")]
    unsafe extern "system" {
        fn BCryptGenRandom(handle: *mut c_void, buffer: *mut u8, length: u32, flags: u32) -> i32;
    }

    const USE_SYSTEM_RNG: u32 = 2;
    for _ in 0..32 {
        let mut random = [0u8; 16];
        // Windows writes exactly the buffer length with the preferred system RNG.
        let status = unsafe {
            BCryptGenRandom(
                std::ptr::null_mut(),
                random.as_mut_ptr(),
                random.len() as u32,
                USE_SYSTEM_RNG,
            )
        };
        if status != 0 {
            return Err(io::Error::other("Cannot generate an export staging name"));
        }
        let name = format!(".malvado-export-{:032x}", u128::from_be_bytes(random));
        let stage = parent.join(name);
        match std::fs::create_dir(&stage) {
            Ok(()) => return Ok(stage),
            Err(error) if error.kind() == io::ErrorKind::AlreadyExists => continue,
            Err(error) => return Err(error),
        }
    }
    Err(io::Error::new(
        io::ErrorKind::AlreadyExists,
        "Cannot reserve an export staging directory",
    ))
}

#[cfg(unix)]
pub(crate) fn publish(stage: &Path, output: &Path) -> io::Result<()> {
    use std::ffi::{CString, c_char, c_int, c_uint};
    use std::os::unix::ffi::OsStrExt;

    #[cfg(target_os = "linux")]
    unsafe extern "C" {
        fn renameat2(
            old_dir: c_int,
            old: *const c_char,
            new_dir: c_int,
            new: *const c_char,
            flags: c_uint,
        ) -> c_int;
    }
    #[cfg(target_os = "macos")]
    unsafe extern "C" {
        fn renamex_np(old: *const c_char, new: *const c_char, flags: c_uint) -> c_int;
    }

    let stage = CString::new(stage.as_os_str().as_bytes())?;
    let output = CString::new(output.as_os_str().as_bytes())?;
    // Both arguments remain live, NUL-terminated paths. Never fall back to
    // plain rename if the filesystem does not support exclusive publication.
    #[cfg(target_os = "linux")]
    let result = unsafe {
        const AT_FDCWD: c_int = -100;
        const RENAME_NOREPLACE: c_uint = 1;
        renameat2(
            AT_FDCWD,
            stage.as_ptr(),
            AT_FDCWD,
            output.as_ptr(),
            RENAME_NOREPLACE,
        )
    };
    #[cfg(target_os = "macos")]
    let result = unsafe {
        const RENAME_EXCL: c_uint = 4;
        renamex_np(stage.as_ptr(), output.as_ptr(), RENAME_EXCL)
    };
    if result == 0 {
        Ok(())
    } else {
        Err(io::Error::last_os_error())
    }
}

#[cfg(windows)]
pub(crate) fn publish(stage: &Path, output: &Path) -> io::Result<()> {
    use std::os::windows::ffi::OsStrExt;

    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn MoveFileExW(old: *const u16, new: *const u16, flags: u32) -> i32;
    }

    let stage: Vec<u16> = stage.as_os_str().encode_wide().chain([0]).collect();
    let output: Vec<u16> = output.as_os_str().encode_wide().chain([0]).collect();
    // Zero flags require a same-volume move and keep any existing destination.
    if unsafe { MoveFileExW(stage.as_ptr(), output.as_ptr(), 0) } != 0 {
        Ok(())
    } else {
        Err(io::Error::last_os_error())
    }
}
