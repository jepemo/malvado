#![cfg(target_os = "android")]
include!("main.rs");
malvado::android_entry!(main);
