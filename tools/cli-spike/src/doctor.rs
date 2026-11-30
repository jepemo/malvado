// SPDX-License-Identifier: Apache-2.0

use crate::sdk::{NATIVE_PROJECTS, Sdk};

const GRAPHICS: bool = matches!(env!("MALVADO_SPIKE_GRAPHICS").as_bytes(), b"1");

pub(crate) fn report() {
    println!("Lua: Lua {}", env!("MALVADO_SPIKE_LUA_VERSION"));
    for (label, tool) in [
        ("CMake", "cmake"),
        ("Cargo", "cargo"),
        ("Rust compiler", "rustc"),
    ] {
        let status = if tool_available(tool) {
            "found"
        } else {
            "not found"
        };
        println!("{label}: {status}");
    }
    let sdk = Sdk::locate().ok();
    if let Some(sources) = sdk.as_ref().and_then(Sdk::rust_sources) {
        println!("Rust SDK: {}", sources.display());
    } else {
        println!("Rust SDK: not found; install a graphical SDK with Rust crate sources");
    }
    println!(
        "Graphics: {}",
        if GRAPHICS { "enabled" } else { "headless" }
    );
    let export = if !NATIVE_PROJECTS {
        "unavailable in this build"
    } else if sdk.is_some_and(|sdk| sdk.graphical_prefix().is_ok()) {
        "launchers and required licenses found"
    } else {
        "launchers or required licenses missing; install the SDK"
    };
    println!("Export: {export}");
}

#[cfg(unix)]
fn tool_available(tool: &str) -> bool {
    std::env::var_os("PATH").is_some_and(|paths| {
        std::env::split_paths(&paths)
            .any(|directory| crate::sdk::executable_file(&directory.join(tool)))
    })
}

#[cfg(windows)]
fn tool_available(tool: &str) -> bool {
    use std::ptr::{null, null_mut};

    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn SearchPathW(
            path: *const u16,
            file_name: *const u16,
            extension: *const u16,
            buffer_length: u32,
            buffer: *mut u16,
            file_part: *mut *mut u16,
        ) -> u32;
    }

    let tool: Vec<u16> = tool.encode_utf16().chain([0]).collect();
    let extension: Vec<u16> = ".exe".encode_utf16().chain([0]).collect();
    // Use the same Windows search order as the C CLI. A zero-length buffer
    // asks Windows to report the required path length without returning it.
    unsafe {
        SearchPathW(
            null(),
            tool.as_ptr(),
            extension.as_ptr(),
            0,
            null_mut(),
            null_mut(),
        ) != 0
    }
}
