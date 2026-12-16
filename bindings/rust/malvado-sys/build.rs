// Malvado 2; SPDX-License-Identifier: Apache-2.0
use std::env;
use std::path::{Path, PathBuf};
use std::process::{Command, Output};

#[path = "src/abi_version.rs"]
mod abi_version;
const EXPECTED_ABI_VERSION: u32 = abi_version::MV_ABI_VERSION;

fn run(command: &mut Command) -> Output {
    let output = command
        .output()
        .expect("cannot execute SDK probe tool (CMake/C compiler required)");
    if !output.status.success() {
        panic!(
            "Malvado SDK validation failed:\n{}\n{}",
            String::from_utf8_lossy(&output.stdout),
            String::from_utf8_lossy(&output.stderr)
        );
    }
    output
}

// Android probes must run on the target to preserve ABI/release rejection.
fn probe_output(probe: PathBuf, android: bool) -> Output {
    if android {
        let runner = env::var_os("MALVADO_ANDROID_RUNNER")
            .expect("set MALVADO_ANDROID_RUNNER to an executable target probe runner");
        run(Command::new(runner).arg(probe))
    } else {
        run(&mut Command::new(probe))
    }
}

fn probe_executable(output: &Path, config: &str, windows: bool, name: &str) -> PathBuf {
    let executable = if windows {
        format!("{name}.exe")
    } else {
        name.to_owned()
    };
    let direct = output.join(&executable);
    if direct.exists() {
        direct
    } else {
        output.join(config).join(executable)
    }
}

// CMake's imported-target glob cannot use Win32 verbatim path prefixes.
// Keep the canonical PathBuf for ownership checks and normalize only its CLI value.
fn cmake_sdk_path(path: &Path, windows: bool) -> String {
    let value = path.to_string_lossy();
    if !windows {
        return value.into_owned();
    }
    let value = value.strip_prefix(r"\\?\").unwrap_or(&value);
    let value = match value.strip_prefix(r"UNC\") {
        Some(unc) => format!("//{unc}"),
        None => value.to_owned(),
    };
    value.replace('\\', "/")
}

// MSBuild's compiler-identification paths can exceed MAX_PATH inside Cargo's
// nested target directory. Own a fresh short probe directory on Windows.
struct TemporaryProbe(PathBuf);
impl TemporaryProbe {
    fn new() -> Self {
        for sequence in 0..100 {
            let path = env::temp_dir().join(format!("mv-sdk-{}-{sequence}", std::process::id()));
            match std::fs::create_dir(&path) {
                Ok(()) => return Self(path),
                Err(error) if error.kind() == std::io::ErrorKind::AlreadyExists => continue,
                Err(error) => panic!("cannot create native SDK probe directory: {}", error),
            }
        }
        panic!("cannot allocate a unique native SDK probe directory");
    }
}
impl Drop for TemporaryProbe {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn temporary_probes_do_not_reuse_or_remove_another_owner() {
        let first = TemporaryProbe::new();
        std::fs::write(first.0.join("marker"), b"owned").unwrap();
        let second_path;
        {
            let second = TemporaryProbe::new();
            assert_ne!(first.0, second.0);
            second_path = second.0.clone();
        }
        assert!(!second_path.exists());
        assert_eq!(std::fs::read(first.0.join("marker")).unwrap(), b"owned");
        let first_path = first.0.clone();
        drop(first);
        assert!(!first_path.exists());
    }

    #[test]
    fn cmake_paths() {
        assert_eq!(
            cmake_sdk_path(Path::new(r"\\?\C:\relocated sdk"), true),
            "C:/relocated sdk"
        );
        assert_eq!(
            cmake_sdk_path(Path::new(r"\\?\UNC\server\sdk"), true),
            "//server/sdk"
        );
        assert_eq!(cmake_sdk_path(Path::new(r"C:\sdk"), true), "C:/sdk");
        assert_eq!(
            cmake_sdk_path(Path::new("/tmp/relocated sdk"), false),
            "/tmp/relocated sdk"
        );
    }
}

fn main() {
    for name in [
        "MALVADO_SDK_PREFIX",
        "CC",
        "CMAKE_GENERATOR",
        "CMAKE_GENERATOR_PLATFORM",
        "CMAKE_GENERATOR_TOOLSET",
        "CMAKE_GENERATOR_INSTANCE",
        "CFLAGS",
        "LDFLAGS",
        "MALVADO_ANDROID_NDK",
        "MALVADO_ANDROID_RUNNER",
        "MALVADO_ANDROID_ADB",
        "MALVADO_ANDROID_SERIAL",
    ] {
        println!("cargo:rerun-if-env-changed={name}");
    }
    println!("cargo:rerun-if-changed=native");
    let graphics = env::var_os("CARGO_FEATURE_GRAPHICS").is_some();
    let assets = env::var_os("CARGO_FEATURE_ASSETS").is_some();
    let host = env::var("HOST").unwrap();
    let target = env::var("TARGET").unwrap();
    let android_abi = match target.as_str() {
        "aarch64-linux-android" => Some("arm64-v8a"),
        "x86_64-linux-android" => Some("x86_64"),
        _ => None,
    };
    let android = android_abi.is_some();
    assert!(
        host == target || android,
        "Rust SDK cross compilation is supported only for Android arm64/x86_64"
    );
    assert!(
        android
            || target.contains("apple-darwin")
            || target.contains("linux")
            || target == "x86_64-pc-windows-msvc",
        "Rust SDK requires macOS, Linux, Windows x64 MSVC or Android arm64/x86_64"
    );
    let windows = target == "x86_64-pc-windows-msvc";
    let prefix = PathBuf::from(
        env::var_os("MALVADO_SDK_PREFIX")
            .expect("set MALVADO_SDK_PREFIX to an installed Malvado C SDK prefix"),
    )
    .canonicalize()
    .expect("MALVADO_SDK_PREFIX does not exist");
    assert!(
        !prefix.to_string_lossy().contains(['\n', '\r', ';', '"']),
        "unsupported SDK prefix characters"
    );
    // Re-run when an installed SDK is replaced without changing its prefix.
    println!("cargo:rerun-if-changed={}", prefix.display());
    let cargo_output = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let temporary = windows.then(TemporaryProbe::new);
    let output = temporary
        .as_ref()
        .map(|probe| probe.0.clone())
        .unwrap_or_else(|| cargo_output.join("native"));
    // Cargo reruns this script when SDK/tool settings change. A CMake cache
    // from a failed compiler or a different generator must not survive that
    // change. This directory contains only this script's generated probe files.
    if !windows && output.exists() {
        std::fs::remove_dir_all(&output).expect("cannot reset the generated native SDK probe");
    }
    let source = PathBuf::from(env::var_os("CARGO_MANIFEST_DIR").unwrap()).join("native");
    let config = if env::var("DEBUG").unwrap() == "true" {
        "Debug"
    } else {
        "Release"
    };
    let mut configure = Command::new("cmake");
    configure
        .arg("-S")
        .arg(source)
        .arg("-B")
        .arg(&output)
        .arg(format!("-DCMAKE_BUILD_TYPE={config}"))
        .arg(format!(
            "-DMALVADO_RUST_GRAPHICS={}",
            if graphics { "ON" } else { "OFF" }
        ))
        .arg(format!(
            "-DMALVADO_RUST_ASSETS={}",
            if assets { "ON" } else { "OFF" }
        ))
        .arg(format!(
            "-DCMAKE_C_FLAGS={}",
            env::var("CFLAGS").unwrap_or_default()
        ))
        .arg(format!(
            "-DCMAKE_EXE_LINKER_FLAGS={}",
            env::var("LDFLAGS").unwrap_or_default()
        ))
        .arg(format!(
            "-DMALVADO_SDK_PREFIX={}",
            cmake_sdk_path(&prefix, windows)
        ))
        .arg(format!(
            "-DEXPECTED_VERSION={}",
            env::var("CARGO_PKG_VERSION").unwrap()
        ))
        .arg(format!("-DEXPECTED_ABI_VERSION={EXPECTED_ABI_VERSION}"));
    if let Some(abi) = android_abi {
        let ndk = PathBuf::from(
            env::var_os("MALVADO_ANDROID_NDK")
                .expect("set MALVADO_ANDROID_NDK to Android NDK r27c"),
        );
        let properties = std::fs::read_to_string(ndk.join("source.properties"))
            .expect("cannot read Android NDK source.properties");
        assert!(
            properties.lines().any(|line| line
                .split_once('=')
                .is_some_and(
                    |(key, value)| key.trim() == "Pkg.Revision" && value.trim() == "27.2.12479018"
                )),
            "Android Rust requires NDK r27c (27.2.12479018)"
        );
        configure
            .arg(format!(
                "-DCMAKE_TOOLCHAIN_FILE={}",
                ndk.join("build/cmake/android.toolchain.cmake").display()
            ))
            .arg(format!("-DANDROID_ABI={abi}"))
            .arg("-DANDROID_PLATFORM=android-28");
    }
    if let Some(cc) = env::var_os("CC") {
        configure.arg(format!("-DCMAKE_C_COMPILER={}", cc.to_string_lossy()));
    }
    if windows {
        configure.arg(format!("-DCMAKE_CONFIGURATION_TYPES={config}"));
    }
    run(&mut configure);
    run(Command::new("cmake")
        .arg("--build")
        .arg(&output)
        .arg("--clean-first")
        .arg("--target")
        .arg("version-probe")
        .arg("--config")
        .arg(config));
    let version_probe = probe_executable(&output, config, windows, "version-probe");
    probe_output(version_probe, android);
    run(Command::new("cmake")
        .arg("--build")
        .arg(&output)
        .arg("--config")
        .arg(config));
    let library = std::fs::read_to_string(output.join("native-library.txt")).unwrap();
    let library = PathBuf::from(library.trim()).canonicalize().unwrap();
    assert!(
        library.starts_with(&prefix),
        "CMake selected a library outside MALVADO_SDK_PREFIX"
    );
    assert_eq!(
        library.file_name().unwrap(),
        if windows {
            "malvado_core.lib"
        } else {
            "libmalvado_core.a"
        },
        "unsupported core archive name"
    );
    // Execute only the ABI/release queries before accepting the library.
    let probe = probe_executable(&output, config, windows, "probe");
    let layout = probe_output(probe, android);
    let values: Vec<usize> = String::from_utf8(layout.stdout)
        .unwrap()
        .split_whitespace()
        .map(|value| value.parse().expect("invalid C ABI probe value"))
        .collect();
    std::fs::write(
        PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("layout.rs"),
        format!("{values:?}"),
    )
    .unwrap();
    println!(
        "cargo:rustc-link-search=native={}",
        library.parent().unwrap().display()
    );
    println!("cargo:rustc-link-lib=static=malvado_core");
    if assets {
        let asset_library = std::fs::read_to_string(output.join("assets-library.txt")).unwrap();
        let asset_library = PathBuf::from(asset_library.trim()).canonicalize().unwrap();
        assert!(
            asset_library.starts_with(&prefix),
            "assets library outside MALVADO_SDK_PREFIX"
        );
        assert_eq!(
            asset_library.file_name().unwrap(),
            if windows {
                "malvado_assets.lib"
            } else {
                "libmalvado_assets.a"
            }
        );
        println!(
            "cargo:rustc-link-search=native={}",
            asset_library.parent().unwrap().display()
        );
        println!("cargo:rustc-link-lib=static=malvado_assets");
        let probe = if output
            .join(if windows {
                "assets-probe.exe"
            } else {
                "assets-probe"
            })
            .exists()
        {
            output.join(if windows {
                "assets-probe.exe"
            } else {
                "assets-probe"
            })
        } else {
            output.join(config).join(if windows {
                "assets-probe.exe"
            } else {
                "assets-probe"
            })
        };
        let layout = probe_output(probe, android);
        let values: Vec<usize> = String::from_utf8(layout.stdout)
            .unwrap()
            .split_whitespace()
            .map(|v| v.parse().expect("invalid assets ABI probe"))
            .collect();
        std::fs::write(
            PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("assets-layout.rs"),
            format!("{values:?}"),
        )
        .unwrap();
    }
    if graphics {
        let checks = std::fs::read_to_string(output.join("graphics-checks-library.txt")).unwrap();
        let checks = PathBuf::from(checks.trim()).canonicalize().unwrap();
        assert!(
            checks.starts_with(output.canonicalize().unwrap()),
            "verification archive outside probe build"
        );
        // Cargo links after this script exits. Retain only the helper archive
        // in its owned OUT_DIR before the short temporary probe is removed.
        let checks = if windows {
            let retained = cargo_output.join(checks.file_name().unwrap());
            std::fs::copy(&checks, &retained).expect("cannot retain native graphics helpers");
            retained.canonicalize().unwrap()
        } else {
            checks
        };
        println!(
            "cargo:rustc-link-search=native={}",
            checks.parent().unwrap().display()
        );
        println!("cargo:rustc-link-lib=static=graphics-checks");
        for (file, archive, link) in [
            (
                "graphics-library.txt",
                "libmalvado_platform_raylib.a",
                "malvado_platform_raylib",
            ),
            ("raylib-library.txt", "libraylib.a", "raylib"),
        ] {
            let library = std::fs::read_to_string(output.join(file)).unwrap();
            let library = PathBuf::from(library.trim()).canonicalize().unwrap();
            assert!(
                library.starts_with(&prefix),
                "graphics dependency outside MALVADO_SDK_PREFIX"
            );
            let archive = if windows {
                format!("{}.lib", link)
            } else {
                archive.to_owned()
            };
            assert_eq!(library.file_name().unwrap().to_string_lossy(), archive);
            println!(
                "cargo:rustc-link-search=native={}",
                library.parent().unwrap().display()
            );
            println!("cargo:rustc-link-lib=static={link}");
        }
        // The graphics adapter uses the core graphic constructors. Rescan the
        // core archive after the adapter on linkers that resolve left to right.
        println!("cargo:rustc-link-lib=static=malvado_core");
        if target.contains("apple-darwin") {
            for framework in ["OpenGL", "Cocoa", "IOKit", "CoreFoundation", "QuartzCore"] {
                println!("cargo:rustc-link-lib=framework={framework}");
            }
        } else if android {
            for library in [
                "log", "android", "EGL", "GLESv2", "OpenSLES", "atomic", "c", "dl",
            ] {
                println!("cargo:rustc-link-lib={library}");
            }
            println!("cargo:rustc-link-arg=-uANativeActivity_onCreate");
            println!("cargo:rustc-link-arg=-Wl,--wrap=fopen");
        } else if windows {
            for library in ["opengl32", "gdi32", "winmm", "shell32", "user32"] {
                println!("cargo:rustc-link-lib={library}");
            }
        } else {
            for library in ["GL", "dl", "pthread", "X11"] {
                println!("cargo:rustc-link-lib={library}");
            }
        }
        let probe = if output
            .join(if windows {
                "graphics-probe.exe"
            } else {
                "graphics-probe"
            })
            .exists()
        {
            output.join(if windows {
                "graphics-probe.exe"
            } else {
                "graphics-probe"
            })
        } else {
            output.join(config).join(if windows {
                "graphics-probe.exe"
            } else {
                "graphics-probe"
            })
        };
        let layout = probe_output(probe, android);
        let values: Vec<usize> = String::from_utf8(layout.stdout)
            .unwrap()
            .split_whitespace()
            .map(|v| v.parse().expect("invalid graphics ABI probe"))
            .collect();
        std::fs::write(
            PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("graphics-layout.rs"),
            format!("{values:?}"),
        )
        .unwrap();
    }
    if windows {
        for library in ["bcrypt", "shell32", "ole32", "uuid"] {
            println!("cargo:rustc-link-lib={library}");
        }
    } else {
        println!("cargo:rustc-link-lib=m");
    }
}
