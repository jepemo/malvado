// Malvado 2; SPDX-License-Identifier: Apache-2.0
use crate::native_path::native_path;
use malvado_sys as sys;
use std::{
    ffi::{CStr, CString, c_char},
    path::Path,
    ptr::{self, NonNull},
};

/// A storage failure reported by the native storage service.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StorageError {
    InvalidArgument,
    Missing,
    InvalidIdentity,
    Unconfigured,
    InvalidPath,
    WrongKind,
    Unsupported,
    Limit,
    OutOfMemory,
    Permission,
    Io,
    PostCommit,
    Closed,
    UnexpectedNative(i32),
}
impl std::fmt::Display for StorageError {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(out, "{self:?}")
    }
}
impl std::error::Error for StorageError {}

pub(crate) fn storage_result(code: i32) -> Result<(), StorageError> {
    match code {
        sys::MV_STORAGE_OK => Ok(()),
        sys::MV_STORAGE_INVALID_ARGUMENT => Err(StorageError::InvalidArgument),
        sys::MV_STORAGE_MISSING => Err(StorageError::Missing),
        sys::MV_STORAGE_INVALID_IDENTITY => Err(StorageError::InvalidIdentity),
        sys::MV_STORAGE_UNCONFIGURED => Err(StorageError::Unconfigured),
        sys::MV_STORAGE_INVALID_PATH => Err(StorageError::InvalidPath),
        sys::MV_STORAGE_WRONG_KIND => Err(StorageError::WrongKind),
        sys::MV_STORAGE_UNSUPPORTED => Err(StorageError::Unsupported),
        sys::MV_STORAGE_LIMIT => Err(StorageError::Limit),
        sys::MV_STORAGE_OUT_OF_MEMORY => Err(StorageError::OutOfMemory),
        sys::MV_STORAGE_PERMISSION => Err(StorageError::Permission),
        sys::MV_STORAGE_IO => Err(StorageError::Io),
        sys::MV_STORAGE_POST_COMMIT => Err(StorageError::PostCommit),
        other => Err(StorageError::UnexpectedNative(other)),
    }
}

/// Type of an immediate child returned by [`Storage::list`].
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StorageEntryKind {
    File,
    Directory,
}
/// An owned immediate child name and its kind.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct StorageEntry {
    pub name: String,
    pub kind: StorageEntryKind,
}

/// Configuration for an independently owned storage service.
#[derive(Clone, Debug)]
pub struct StorageOptions {
    pub app_id: String,
    /// Optional absolute storage root. The platform default is used when absent.
    pub directory: Option<std::path::PathBuf>,
}
impl StorageOptions {
    pub fn new(app_id: impl Into<String>) -> Self {
        Self {
            app_id: app_id.into(),
            directory: None,
        }
    }
    pub fn directory(mut self, directory: impl Into<std::path::PathBuf>) -> Self {
        self.directory = Some(directory.into());
        self
    }
}

/// Independently owned persistent storage. Dropping this value closes its native service.
pub struct Storage<'a> {
    backing: StorageBacking<'a>,
    _borrow: std::marker::PhantomData<&'a ()>,
}
enum StorageBacking<'a> {
    Owned(NonNull<sys::MvStorage>),
    Context(&'a crate::engine::Runtime),
}
impl Storage<'static> {
    pub fn new(options: StorageOptions) -> Result<Self, StorageError> {
        let app_id = CString::new(options.app_id).map_err(|_| StorageError::InvalidIdentity)?;
        let directory = options
            .directory
            .as_deref()
            .map(native_path)
            .transpose()
            .map_err(|_| StorageError::InvalidPath)?;
        let config = sys::MvStorageConfig {
            app_id: app_id.as_ptr(),
            directory: directory.as_ref().map_or(ptr::null(), |v| v.as_ptr()),
            android_internal_base: ptr::null(),
        };
        let mut storage = ptr::null_mut();
        // SAFETY: config strings are live for the call; native copies them and initializes out on success.
        storage_result(unsafe { sys::mv_storage_create(&config, &mut storage) })?;
        NonNull::new(storage)
            .map(|native| Self {
                backing: StorageBacking::Owned(native),
                _borrow: std::marker::PhantomData,
            })
            .ok_or(StorageError::UnexpectedNative(sys::MV_STORAGE_IO))
    }
}
impl<'a> Storage<'a> {
    pub(crate) fn from_context(
        runtime: &'a crate::engine::Runtime,
    ) -> Result<Option<Self>, StorageError> {
        let context = runtime.live().map_err(|_| StorageError::Closed)?;
        // SAFETY: context is live; this only checks whether it owns storage.
        if unsafe { sys::mv_context_storage(context) }.is_null() {
            return Ok(None);
        }
        Ok(Some(Self {
            backing: StorageBacking::Context(runtime),
            _borrow: std::marker::PhantomData,
        }))
    }
    fn native(&self) -> Result<NonNull<sys::MvStorage>, StorageError> {
        match &self.backing {
            StorageBacking::Owned(native) => Ok(*native),
            StorageBacking::Context(runtime) => {
                let context = runtime.live().map_err(|_| StorageError::Closed)?;
                // SAFETY: context is live on its owner thread; do not retain this pointer.
                NonNull::new(unsafe { sys::mv_context_storage(context) })
                    .ok_or(StorageError::Unconfigured)
            }
        }
    }
    pub fn dir(&self) -> Result<std::path::PathBuf, StorageError> {
        let native = self.native()?;
        let mut value: *mut c_char = ptr::null_mut();
        // SAFETY: service is live and output is initialized.
        storage_result(unsafe { sys::mv_storage_dir(native.as_ptr(), &mut value) })?;
        let value = NativeMemory(value.cast());
        if value.0.is_null() {
            return Err(StorageError::Io);
        }
        let text = unsafe { CStr::from_ptr(value.0.cast()) }
            .to_str()
            .map_err(|_| StorageError::Io)?;
        Ok(std::path::PathBuf::from(text))
    }
    /// Read bytes. A missing file returns `Ok(None)`; all returned bytes are Rust-owned.
    pub fn read(&self, path: impl AsRef<Path>) -> Result<Option<Vec<u8>>, StorageError> {
        let native = self.native()?;
        let path = native_path(path.as_ref()).map_err(|_| StorageError::InvalidPath)?;
        let mut bytes = ptr::null_mut();
        let mut length = 0;
        // SAFETY: owned service and initialized outputs; native allocates output on success.
        let code = unsafe {
            sys::mv_storage_read(native.as_ptr(), path.as_ptr(), &mut bytes, &mut length)
        };
        if code == sys::MV_STORAGE_MISSING {
            return Ok(None);
        }
        storage_result(code)?;
        let bytes = NativeMemory(bytes.cast());
        if bytes.0.is_null() {
            return Err(StorageError::Io);
        }
        let mut owned = Vec::new();
        owned
            .try_reserve_exact(length)
            .map_err(|_| StorageError::OutOfMemory)?;
        // SAFETY: native returned `length` readable bytes; guard frees after copy.
        owned
            .extend_from_slice(unsafe { std::slice::from_raw_parts(bytes.0.cast::<u8>(), length) });
        Ok(Some(owned))
    }
    pub fn write(&self, path: impl AsRef<Path>, bytes: &[u8]) -> Result<(), StorageError> {
        let native = self.native()?;
        let path = native_path(path.as_ref()).map_err(|_| StorageError::InvalidPath)?;
        // SAFETY: inputs remain valid for this synchronous copying call.
        storage_result(unsafe {
            sys::mv_storage_write(
                native.as_ptr(),
                path.as_ptr(),
                bytes.as_ptr().cast(),
                bytes.len(),
            )
        })
    }
    pub fn exists(&self, path: impl AsRef<Path>) -> Result<bool, StorageError> {
        let native = self.native()?;
        let path = native_path(path.as_ref()).map_err(|_| StorageError::InvalidPath)?;
        let mut found = 0;
        // SAFETY: owned service and initialized output.
        storage_result(unsafe {
            sys::mv_storage_exists(native.as_ptr(), path.as_ptr(), &mut found)
        })?;
        Ok(found != 0)
    }
    pub fn delete(&self, path: impl AsRef<Path>) -> Result<bool, StorageError> {
        let native = self.native()?;
        let path = native_path(path.as_ref()).map_err(|_| StorageError::InvalidPath)?;
        // SAFETY: owned service and valid terminated path for this call.
        let code = unsafe { sys::mv_storage_delete(native.as_ptr(), path.as_ptr()) };
        if code == sys::MV_STORAGE_MISSING {
            return Ok(false);
        }
        storage_result(code)?;
        Ok(true)
    }
    pub fn mkdir(&self, path: impl AsRef<Path>) -> Result<(), StorageError> {
        let native = self.native()?;
        let path = native_path(path.as_ref()).map_err(|_| StorageError::InvalidPath)?;
        // SAFETY: owned service and valid terminated path for this call.
        storage_result(unsafe { sys::mv_storage_mkdir(native.as_ptr(), path.as_ptr()) })
    }
    /// List immediate children. Pass `None` to list the storage root.
    pub fn list(&self, path: Option<&Path>) -> Result<Option<Vec<StorageEntry>>, StorageError> {
        let native = self.native()?;
        let path = path
            .map(native_path)
            .transpose()
            .map_err(|_| StorageError::InvalidPath)?;
        let mut entries = ptr::null_mut();
        let mut count = 0;
        // SAFETY: owned service and initialized outputs. Entries are copied and freed below.
        let code = unsafe {
            sys::mv_storage_list(
                native.as_ptr(),
                path.as_ref().map_or(ptr::null(), |v| v.as_ptr()),
                &mut entries,
                &mut count,
            )
        };
        if code == sys::MV_STORAGE_MISSING {
            return Ok(None);
        }
        storage_result(code)?;
        let guard = NativeList(entries, count);
        let mut result = Vec::new();
        if count == 0 {
            return Ok(Some(result));
        }
        if entries.is_null() {
            return Err(StorageError::UnexpectedNative(sys::MV_STORAGE_IO));
        }
        result
            .try_reserve_exact(count)
            .map_err(|_| StorageError::OutOfMemory)?;
        for entry in unsafe { std::slice::from_raw_parts(guard.0, count) } {
            let name = unsafe { CStr::from_ptr(entry.name) }
                .to_str()
                .map_err(|_| StorageError::Io)?
                .to_owned();
            let kind = match entry.kind {
                sys::MV_STORAGE_KIND_FILE => StorageEntryKind::File,
                sys::MV_STORAGE_KIND_DIRECTORY => StorageEntryKind::Directory,
                _ => return Err(StorageError::UnexpectedNative(entry.kind)),
            };
            result.push(StorageEntry { name, kind });
        }
        Ok(Some(result))
    }
}
impl Drop for Storage<'_> {
    fn drop(&mut self) {
        if let StorageBacking::Owned(native) = &self.backing {
            unsafe { sys::mv_storage_destroy(native.as_ptr()) }
        }
    }
}
struct NativeMemory(*mut std::ffi::c_void);
impl Drop for NativeMemory {
    fn drop(&mut self) {
        unsafe { sys::mv_storage_free(self.0) }
    }
}
struct NativeList(*mut sys::MvStorageEntry, usize);
impl Drop for NativeList {
    fn drop(&mut self) {
        unsafe { sys::mv_storage_list_free(self.0, self.1) }
    }
}

// Storage tests use the native SDK. Miri only runs Rust code.
#[cfg(all(test, not(miri)))]
mod tests {
    use super::*;
    use std::{
        fs,
        time::{SystemTime, UNIX_EPOCH},
    };
    fn temp_dir() -> std::path::PathBuf {
        let id = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        std::env::current_dir()
            .unwrap()
            .join(format!("malvado-rust-storage-{}-{id}", std::process::id()))
    }
    #[test]
    fn standalone_storage_owns_binary_results_and_lists_typed_entries() {
        let root = temp_dir();
        let context_root = root.join("game-storage");
        let game = crate::Game::with_options(crate::GameOptions {
            storage: Some(StorageOptions::new("org.malvado.context-test").directory(&context_root)),
            ..Default::default()
        })
        .unwrap();
        {
            let context_storage = game.storage().unwrap().unwrap();
            context_storage.write("context.bin", &[1, 0, 2]).unwrap();
            assert_eq!(
                context_storage.read("context.bin").unwrap(),
                Some(vec![1, 0, 2])
            );
        }
        drop(game);
        assert!(matches!(
            crate::Game::with_options(crate::GameOptions {
                storage: Some(StorageOptions::new("Invalid.Identity")),
                ..Default::default()
            }),
            Err(crate::Error::Storage(StorageError::InvalidIdentity))
        ));
        let store =
            Storage::new(StorageOptions::new("org.malvado.rust-test").directory(&root)).unwrap();
        assert_eq!(store.dir().unwrap(), root);
        assert_eq!(store.read("missing.bin").unwrap(), None);
        store.mkdir("nested").unwrap();
        store.write("nested/data.bin", &[0, 255, 7]).unwrap();
        assert_eq!(
            store.read("nested/data.bin").unwrap(),
            Some(vec![0, 255, 7])
        );
        assert!(store.exists("nested/data.bin").unwrap());
        assert!(
            store
                .list(Some(Path::new("nested")))
                .unwrap()
                .unwrap()
                .contains(&StorageEntry {
                    name: "data.bin".into(),
                    kind: StorageEntryKind::File
                })
        );
        assert_eq!(
            store.read("../escape").unwrap_err(),
            StorageError::InvalidPath
        );
        assert!(store.delete("nested/data.bin").unwrap());
        assert!(!store.delete("nested/data.bin").unwrap());
        assert_eq!(store.list(Some(Path::new("nested"))).unwrap(), Some(vec![]));
        assert_eq!(store.list(Some(Path::new("missing"))).unwrap(), None);
        drop(store);
        fs::remove_dir_all(root).unwrap();
    }
}
