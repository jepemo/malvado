// Malvado 2; SPDX-License-Identifier: Apache-2.0
use crate::native_path::{native_path, path_from_bytes};
use crate::resource::Resource;
use crate::task::{Frame, Step, Task, contain};
use crate::{EndReason, Error, Signal, Status};
use malvado_sys as sys;
use std::cell::{Cell, RefCell};
use std::ffi::{CStr, CString, c_char, c_void};
use std::future::Future;
use std::path::{Path, PathBuf};
use std::ptr::{self, NonNull};
use std::rc::Rc;
use std::task::Waker;

const SIMULATION_HZ: u32 = 60;

unsafe extern "C" {
    fn malvado_context_create_with_launcher_defaults(
        rate: f64,
        max_steps: u32,
        directory: *const c_char,
        game_info: *const sys::MvGameInfo,
        config: *const sys::MvStorageConfig,
        storage_status: *mut i32,
    ) -> *mut sys::MvContext;
}

/// Owned optional project identity. Contexts copy these values at creation;
/// snapshots returned by `Game::game_info` and `ProcessContext::game_info` are
/// independent of the context lifetime.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct GameInfo {
    pub name: Option<String>,
    pub version: Option<String>,
    pub id: Option<String>,
}

/// Safe startup settings for a standard game context.
#[derive(Clone, Debug, Default)]
pub struct GameOptions {
    /// Optional game working directory. Relative paths use the host working directory.
    pub game_dir: Option<PathBuf>,
    pub game_info: GameInfo,
    /// Enable context-owned persistent storage with this application identity.
    pub storage: Option<crate::StorageOptions>,
    /// Whether users can resize the managed window. Defaults to true.
    pub resizable: Option<bool>,
}

fn game_info_native(info: &GameInfo) -> Result<(sys::MvGameInfo, [Option<CString>; 3]), Error> {
    let values = [&info.name, &info.version, &info.id];
    let mut encoded: [Option<CString>; 3] = [None, None, None];
    let mut total = 0usize;
    for (index, value) in values.into_iter().enumerate() {
        if let Some(value) = value {
            let bytes = value.as_bytes();
            if bytes.is_empty()
                || bytes.len() > 4096
                || value.chars().any(char::is_control)
                || CString::new(value.as_str()).is_err()
            {
                return Err(Error::InvalidArgument);
            }
            total += bytes.len();
            encoded[index] =
                Some(CString::new(value.as_str()).map_err(|_| Error::InvalidArgument)?);
        }
    }
    if total > 8192 {
        return Err(Error::InvalidArgument);
    }
    let pointers = encoded
        .each_ref()
        .map(|value| value.as_ref().map_or(ptr::null(), |text| text.as_ptr()));
    Ok((
        sys::MvGameInfo {
            name: pointers[0],
            version: pointers[1],
            id: pointers[2],
        },
        encoded,
    ))
}

fn game_info_snapshot(runtime: &Runtime) -> Result<GameInfo, Error> {
    let mut native = sys::MvGameInfo::default();
    // SAFETY: context is live; native writes a descriptor whose strings remain
    // valid while the context lives. Copy all strings before returning.
    result(unsafe { sys::mv_game_info(runtime.live()?, &mut native) })?;
    let copy = |value: *const c_char| -> Result<Option<String>, Error> {
        if value.is_null() {
            return Ok(None);
        }
        // SAFETY: each non-null pointer is a context-owned terminated UTF-8 string.
        let value = unsafe { CStr::from_ptr(value) };
        Ok(Some(
            value
                .to_str()
                .map_err(|_| Error::UnexpectedNative(-1))?
                .to_owned(),
        ))
    };
    Ok(GameInfo {
        name: copy(native.name)?,
        version: copy(native.version)?,
        id: copy(native.id)?,
    })
}

pub(crate) fn result(code: i32) -> Result<(), Error> {
    let error = match code {
        sys::MV_OK => return Ok(()),
        sys::MV_INVALID_ARGUMENT => Error::InvalidArgument,
        sys::MV_OVERFLOW => Error::Overflow,
        sys::MV_NOT_FOUND => Error::NotFound,
        sys::MV_OUT_OF_MEMORY => Error::OutOfMemory,
        sys::MV_BUSY => Error::Busy,
        sys::MV_PROCESS_ERROR => Error::Process,
        sys::MV_QUEUE_FULL => Error::QueueFull,
        sys::MV_QUEUE_EMPTY => Error::QueueEmpty,
        sys::MV_BUFFER_TOO_SMALL => Error::BufferTooSmall,
        sys::MV_IO_ERROR => Error::Io,
        other => Error::UnexpectedNative(other),
    };
    Err(error)
}

fn debug_set(runtime: &Runtime, patch: crate::DebugPatch) -> Result<(), Error> {
    let values = [
        patch.fps,
        patch.stats,
        patch.colliders,
        patch.world,
        patch.bounds,
        patch.pivots,
        patch.process_ids,
    ];
    let mut mask = 0u32;
    let mut enabled = 0u32;
    for (index, value) in values.into_iter().enumerate() {
        if let Some(value) = value {
            let bit = 1u32 << index;
            mask |= bit;
            if value {
                enabled |= bit;
            }
        }
    }
    // SAFETY: checked owner-thread context; the native operation copies values only.
    result(unsafe { sys::mv_debug_set(runtime.live()?, mask, enabled) })
}

fn debug_config(runtime: &Runtime) -> Result<crate::DebugConfig, Error> {
    let mut flags = 0;
    // SAFETY: checked owner-thread context and initialized scalar output.
    result(unsafe { sys::mv_debug_config(runtime.live()?, &mut flags) })?;
    Ok(crate::DebugConfig {
        fps: flags & 1 != 0,
        stats: flags & 2 != 0,
        colliders: flags & 4 != 0,
        world: flags & 8 != 0,
        bounds: flags & 16 != 0,
        pivots: flags & 32 != 0,
        process_ids: flags & 64 != 0,
    })
}

pub(crate) struct Runtime {
    native: Cell<Option<NonNull<sys::MvContext>>>,
    default_fps: Cell<u32>,
    #[cfg(feature = "graphics")]
    window: Option<std::rc::Weak<crate::window::Window>>,
    #[cfg(feature = "graphics")]
    quit_requested: Cell<bool>,
}
impl Runtime {
    pub(crate) fn live(&self) -> Result<*mut sys::MvContext, Error> {
        self.native.get().map(NonNull::as_ptr).ok_or(Error::Closed)
    }
    pub(crate) fn asset_read(&self, path: &Path) -> Result<Vec<u8>, Error> {
        struct NativeBytes(*mut c_char);
        impl Drop for NativeBytes {
            fn drop(&mut self) {
                // SAFETY: this pointer is returned by mv_asset_read and is freed once.
                unsafe { sys::mv_asset_bytes_free(self.0) }
            }
        }

        let path = native_path(path)?;
        let mut bytes = ptr::null_mut();
        let mut length = 0;
        // SAFETY: the Game-owned context is live on its owner thread; both
        // outputs are initialized and native writes them only on success.
        result(unsafe {
            sys::mv_asset_read(self.live()?, path.as_ptr(), &mut bytes, &mut length)
        })?;
        let bytes = NativeBytes(bytes);
        if bytes.0.is_null() {
            return Err(Error::UnexpectedNative(sys::MV_IO_ERROR));
        }
        let mut owned = Vec::new();
        owned
            .try_reserve_exact(length)
            .map_err(|_| Error::OutOfMemory)?;
        // SAFETY: native allocated at least length readable bytes, including
        // for an empty file; the guard keeps that allocation alive while copying.
        let native = unsafe { std::slice::from_raw_parts(bytes.0.cast::<u8>(), length) };
        owned.extend_from_slice(native);
        Ok(owned)
    }
    pub(crate) fn resolve_asset_path(&self, path: &Path) -> Result<PathBuf, Error> {
        let path = native_path(path)?;
        let ctx = self.live()?;
        let mut size = 0;
        // SAFETY: valid C string and initialized size output.
        result(unsafe {
            sys::mv_resolve_asset_path(ctx, path.as_ptr(), ptr::null_mut(), 0, &mut size)
        })?;
        let mut bytes = Vec::new();
        bytes
            .try_reserve_exact(size)
            .map_err(|_| Error::OutOfMemory)?;
        bytes.resize(size, 0u8);
        // SAFETY: output owns size writable bytes and does not overlap inputs.
        result(unsafe {
            sys::mv_resolve_asset_path(
                ctx,
                path.as_ptr(),
                bytes.as_mut_ptr().cast::<c_char>(),
                size,
                ptr::null_mut(),
            )
        })?;
        path_from_bytes(&bytes[..size - 1])
    }
}

/// Primary game owner over the native scheduler. Dropping it cancels all
/// remaining processes. Process tokens cannot tick or destroy the game and
/// may safely outlive shutdown.
pub struct Game {
    pub(crate) runtime: Rc<Runtime>,
    #[cfg(feature = "graphics")]
    pub(crate) window: Option<Rc<crate::window::Window>>,
    #[cfg(feature = "graphics")]
    pub(crate) audio: Option<Rc<crate::audio::Audio>>,
}
impl Game {
    /// Number of executed scheduler ticks, independent of planned steps.
    pub fn game_ticks(&self) -> Result<u64, Error> {
        crate::timing::ticks(&self.runtime)
    }
    /// Logical simulation time in fractional milliseconds.
    pub fn game_time_ms(&self) -> Result<f64, Error> {
        crate::timing::game_ms(&self.runtime)
    }
    /// Start an independent, one-shot game timer.
    pub fn timer(&self, duration: std::time::Duration) -> Result<crate::Timer, Error> {
        crate::timing::Timer::new(&self.runtime, duration)
    }
    /// Read a regular file from this game's current asset directory.
    /// Files are limited to 64 MiB. The returned bytes own their storage and
    /// remain valid independently of the game. A missing file returns
    /// [`Error::NotFound`], an oversized file returns [`Error::Overflow`], and
    /// other file-system failures return [`Error::Io`].
    pub fn asset_read(&self, path: impl AsRef<Path>) -> Result<Vec<u8>, Error> {
        self.runtime.asset_read(path.as_ref())
    }

    /// Return a fresh owned copy of this game's immutable project identity.
    pub fn game_info(&self) -> Result<GameInfo, Error> {
        game_info_snapshot(&self.runtime)
    }
    /// Borrow this game's persistent storage service, when startup options enabled it.
    pub fn storage(&self) -> Result<Option<crate::Storage<'_>>, Error> {
        crate::Storage::from_context(&self.runtime).map_err(storage_view_error)
    }
    /// Accumulate finite nonnegative wall time and return due logical ticks.
    /// The default clock is 60 Hz with at most five ticks per call. Excess time
    /// is recorded as dropped. Failure preserves all clock state.
    /// This does not poll processes, capture input, draw, or update audio.
    /// Call `tick()` once per returned tick, committing window input before each
    /// tick when graphics are used. Do not advance again to consume this plan.
    /// ```
    /// use malvado::Game;
    /// let mut game = Game::new()?;
    /// for _ in 0..game.advance_time(1.0 / 60.0)? { game.tick()?; }
    /// assert_eq!(game.planned_ticks()?, 1);
    /// # Ok::<(), malvado::Error>(())
    /// ```
    pub fn advance_time(&mut self, elapsed_seconds: f64) -> Result<u32, Error> {
        let mut steps = 0;
        // SAFETY: live local context and exclusive initialized output.
        result(unsafe {
            sys::mv_context_advance(self.runtime.live()?, elapsed_seconds, &mut steps)
        })?;
        Ok(steps)
    }
    /// Total ticks returned by successful time advances. Explicit tick calls
    /// do not change this clock counter, and may execute fewer planned ticks.
    pub fn planned_ticks(&self) -> Result<u64, Error> {
        // SAFETY: checked owner-thread context; native read retains nothing.
        Ok(unsafe { sys::mv_context_ticks(self.runtime.live()?) })
    }
    pub fn dropped_seconds(&self) -> Result<f64, Error> {
        // SAFETY: checked owner-thread context; native read retains nothing.
        Ok(unsafe { sys::mv_context_dropped_seconds(self.runtime.live()?) })
    }

    pub fn set_log_level(&self, level: crate::LogLevel) -> Result<(), Error> {
        diagnostic_set_level(&self.runtime, level)
    }
    pub fn log_level(&self) -> Result<crate::LogLevel, Error> {
        diagnostic_log_level(&self.runtime)
    }
    pub fn log(&self, level: crate::LogLevel, message: &str) -> Result<(), Error> {
        diagnostic_log(&self.runtime, level, message)
    }
    pub fn stats(&self) -> Result<crate::DebugStats, Error> {
        diagnostic_stats(&self.runtime)
    }
    /// Apply selected visual-debug settings before or during a run.
    pub fn set_debug(&self, patch: crate::DebugPatch) -> Result<(), Error> {
        debug_set(&self.runtime, patch)
    }
    /// Return a fresh copy of the visual-debug settings.
    pub fn debug_config(&self) -> Result<crate::DebugConfig, Error> {
        debug_config(&self.runtime)
    }

    /// Register host text until explicit removal or engine shutdown.
    pub fn create_text(
        &self,
        value: &str,
        position: (i32, i32),
        align: crate::graphic::TextAlignment,
    ) -> Result<crate::text::TextHandle, Error> {
        crate::text::register(self.runtime.clone(), None, value, position, align)
    }

    pub fn main_camera(&self) -> Result<crate::camera::CameraHandle, Error> {
        let mut reference = sys::MvCameraRef::default();
        // SAFETY: live owner-thread context and initialized output.
        result(unsafe { sys::mv_camera_main(self.runtime.live()?, &mut reference) })?;
        Ok(crate::camera::CameraHandle {
            runtime: self.runtime.clone(),
            reference,
        })
    }
    pub fn create_camera(
        &self,
        value: crate::camera::Camera,
    ) -> Result<crate::camera::CameraHandle, Error> {
        let mut reference = sys::MvCameraRef::default();
        // SAFETY: checked runtime and copied validated camera value. Context owns it.
        result(unsafe {
            sys::mv_camera_create(self.runtime.live()?, value.native, &mut reference)
        })?;
        Ok(crate::camera::CameraHandle {
            runtime: self.runtime.clone(),
            reference,
        })
    }

    #[cfg(feature = "graphics")]
    pub(crate) fn native_context(&self) -> Result<*mut sys::MvContext, Error> {
        self.runtime.live()
    }

    /// Create a headless-capable game context with a 60 Hz native clock.
    /// No window or host loop is created. Use the explicit window service and
    /// call `tick` or `advance_time` according to the host timing contract.
    pub fn new() -> Result<Self, Error> {
        Self::with_options(GameOptions::default())
    }

    /// Create a game with optional game directory, identity, and context-owned storage.
    pub fn with_options(options: GameOptions) -> Result<Self, Error> {
        let directory = options.game_dir.as_deref().map(native_path).transpose()?;
        if directory
            .as_ref()
            .is_some_and(|path| path.as_bytes().is_empty())
        {
            return Err(Error::InvalidArgument);
        }
        let (native_info, _strings) = game_info_native(&options.game_info)?;
        let app_id = options
            .storage
            .as_ref()
            .map(|storage| {
                CString::new(storage.app_id.as_str()).map_err(|_| Error::InvalidArgument)
            })
            .transpose()?;
        let storage_directory = options
            .storage
            .as_ref()
            .and_then(|storage| storage.directory.as_deref())
            .map(native_path)
            .transpose()?;
        let native_storage = options.storage.as_ref().map(|_| sys::MvStorageConfig {
            app_id: app_id.as_ref().map_or(ptr::null(), |value| value.as_ptr()),
            directory: storage_directory
                .as_ref()
                .map_or(ptr::null(), |value| value.as_ptr()),
            android_internal_base: ptr::null(),
        });
        sys::check_abi().map_err(Error::Abi)?;
        let mut storage_status = sys::MV_STORAGE_UNCONFIGURED;
        // SAFETY: all option strings remain alive for the call; native copies them. The returned context is uniquely owned.
        let native = unsafe {
            malvado_context_create_with_launcher_defaults(
                f64::from(SIMULATION_HZ),
                5,
                directory
                    .as_ref()
                    .map_or(ptr::null(), |value| value.as_ptr()),
                &native_info,
                native_storage.as_ref().map_or(ptr::null(), |value| value),
                &mut storage_status,
            )
        };
        if native.is_null() && options.storage.is_some() {
            crate::storage::storage_result(storage_status).map_err(Error::Storage)?;
        }
        Self::from_native(native)
    }

    /// Create a game with a host-selected directory. A relative directory is
    /// resolved against the current working directory at construction.
    pub fn with_game_dir(directory: impl AsRef<Path>) -> Result<Self, Error> {
        let directory = native_path(directory.as_ref())?;
        if directory.as_bytes().is_empty() {
            return Err(Error::InvalidArgument);
        }
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: native copies the directory and this owner destroys once.
        Self::from_native(unsafe {
            sys::mv_context_create_with_game_dir(f64::from(SIMULATION_HZ), 5, directory.as_ptr())
        })
    }

    /// Create a standard game with explicit optional project identity.
    pub fn with_game_info(info: GameInfo) -> Result<Self, Error> {
        let (native_info, _strings) = game_info_native(&info)?;
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: strings outlive the constructor call; native copies them.
        Self::from_native(unsafe {
            sys::mv_context_create_with_game_info(f64::from(SIMULATION_HZ), 5, &native_info)
        })
    }

    /// Create a standard game with an explicit directory and identity.
    pub fn with_game_dir_and_info(
        directory: impl AsRef<Path>,
        info: GameInfo,
    ) -> Result<Self, Error> {
        let directory = native_path(directory.as_ref())?;
        if directory.as_bytes().is_empty() {
            return Err(Error::InvalidArgument);
        }
        let (native_info, _strings) = game_info_native(&info)?;
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: both borrowed C strings outlive this call; native copies them.
        Self::from_native(unsafe {
            sys::mv_context_create_with_game_dir_and_info(
                f64::from(SIMULATION_HZ),
                5,
                directory.as_ptr(),
                &native_info,
            )
        })
    }

    fn from_native(native: *mut sys::MvContext) -> Result<Self, Error> {
        let native = NonNull::new(native).ok_or(Error::OutOfMemory)?;
        Ok(Self {
            runtime: Rc::new(Runtime {
                native: Cell::new(Some(native)),
                default_fps: Cell::new(0),
                #[cfg(feature = "graphics")]
                window: None,
                #[cfg(feature = "graphics")]
                quit_requested: Cell::new(false),
            }),
            #[cfg(feature = "graphics")]
            window: None,
            #[cfg(feature = "graphics")]
            audio: None,
        })
    }

    #[cfg(feature = "graphics")]
    pub(crate) fn attach_window(&mut self, window: crate::window::Window) {
        let window = Rc::new(window);
        // Only the windowed constructor calls this, before creating handles.
        Rc::get_mut(&mut self.runtime).unwrap().window = Some(Rc::downgrade(&window));
        self.window = Some(window);
    }

    #[cfg(feature = "graphics")]
    pub(crate) fn quit_requested(&self) -> bool {
        self.runtime.quit_requested.get()
    }
    /// Return the absolute directory selected at startup.
    pub fn game_dir(&self) -> Result<PathBuf, Error> {
        // SAFETY: checked context and copied borrowed path.
        let path = unsafe { CStr::from_ptr(sys::mv_context_game_dir(self.runtime.live()?)) };
        path_from_bytes(path.to_bytes())
    }

    /// Return the current absolute directory used for game-facing loads.
    pub fn assets_dir(&self) -> Result<PathBuf, Error> {
        // SAFETY: checked context and copied borrowed path.
        let path = unsafe { CStr::from_ptr(sys::mv_get_assets_dir(self.runtime.live()?)) };
        path_from_bytes(path.to_bytes())
    }

    /// Set the asset directory. Relative paths are relative to the game
    /// directory. A dot restores that directory. Existence is checked at load.
    pub fn set_assets_dir(&mut self, directory: impl AsRef<Path>) -> Result<(), Error> {
        let directory = native_path(directory.as_ref())?;
        // SAFETY: checked context and valid borrowed C string.
        result(unsafe { sys::mv_set_assets_dir(self.runtime.live()?, directory.as_ptr()) })
    }

    /// Restore the game directory for subsequent loads.
    pub fn reset_assets_dir(&mut self) -> Result<(), Error> {
        // SAFETY: checked context; null is the reset sentinel.
        result(unsafe { sys::mv_set_assets_dir(self.runtime.live()?, ptr::null()) })
    }

    /// Resolve a top-level resource path once. Absolute paths pass through.
    pub fn resolve_asset_path(&self, path: impl AsRef<Path>) -> Result<PathBuf, Error> {
        self.runtime.resolve_asset_path(path.as_ref())
    }

    /// Set the cadence inherited by subsequent root and child spawns.
    /// Valid values are 0..=60, where 0 and 60 run on every eligible tick.
    pub fn set_fps(&self, fps: u32) -> Result<(), Error> {
        validate_fps(fps)?;
        self.runtime.default_fps.set(fps);
        Ok(())
    }

    /// Schedule a root process with the current defaults.
    pub fn spawn<F, Fut>(&self, run: F) -> Result<Handle, Error>
    where
        F: FnOnce(ProcessContext) -> Fut + 'static,
        Fut: Future<Output = Result<(), Error>> + 'static,
    {
        self.spawn_with(SpawnOptions::default(), run)
    }

    /// Schedule a root process with explicit options.
    pub fn spawn_with<F, Fut>(&self, options: SpawnOptions, run: F) -> Result<Handle, Error>
    where
        F: FnOnce(ProcessContext) -> Fut + 'static,
        Fut: Future<Output = Result<(), Error>> + 'static,
    {
        spawn(&self.runtime, 0, 0, options, run)
    }
    /// Snapshot visible process order. Sleeping processes are excluded; frozen
    /// ones remain. Later mutations do not reorder the returned handles.
    pub fn draw_order(&self) -> Result<Vec<Handle>, Error> {
        let ctx = self.runtime.live()?;
        // SAFETY: the shared helper owns the initialized output buffer.
        let records = collect_native(|out, capacity, total| unsafe {
            sys::mv_process_draw_order(ctx, out, capacity, total)
        })?;
        records
            .into_iter()
            .map(|record| acquire(&self.runtime, record.id))
            .collect()
    }
    pub fn tick(&mut self) -> Result<(), Error> {
        let ctx = self.runtime.live()?;
        // SAFETY: the unique Game borrow prevents reentrant tick/destruction.
        result(unsafe { sys::mv_process_tick(ctx) })
    }
    pub fn process_count(&self) -> usize {
        // SAFETY: Game keeps the native context live on its owner thread.
        unsafe { sys::mv_process_count(self.runtime.native.get().unwrap().as_ptr()) }
    }
    pub fn signal(&self, target: &Handle, signal: Signal) -> Result<(), Error> {
        signal_in(&self.runtime, target, signal, None)
    }
    pub fn signal_tree(
        &self,
        target: &Handle,
        signal: Signal,
        relation: Relation,
    ) -> Result<(), Error> {
        signal_in(&self.runtime, target, signal, Some(relation))
    }
    pub fn find(&self, type_id: u64) -> Result<Vec<Handle>, Error> {
        let ctx = self.runtime.live()?;
        // SAFETY: copied native records and no callbacks during either read.
        let records = collect_native(|out, capacity, total| unsafe {
            sys::mv_process_find(ctx, type_id, out, capacity, total)
        })?;
        handles(&self.runtime, records)
    }
    pub fn lineage(&self) -> Result<Vec<LineageEntry>, Error> {
        let ctx = self.runtime.live()?;
        // SAFETY: initialized output storage and no native callbacks.
        let records = collect_native(|out, capacity, total| unsafe {
            sys::mv_process_lineage_snapshot(ctx, out, capacity, total)
        })?;
        Ok(records
            .into_iter()
            .map(|r| LineageEntry {
                id: r.id,
                creator_id: r.creator_id,
                alive: r.alive != 0,
            })
            .collect())
    }
    pub fn resource<T: 'static>(&self, value: T) -> Result<Resource<T>, Error> {
        Resource::create(&self.runtime, None, value)
    }
}

fn diagnostic_set_level(runtime: &Rc<Runtime>, level: crate::LogLevel) -> Result<(), Error> {
    // SAFETY: context is live on its owner thread; native validates level.
    result(unsafe { sys::mv_diagnostic_set_level(runtime.live()?, log_level_native(level)) })
}
fn diagnostic_log_level(runtime: &Rc<Runtime>) -> Result<crate::LogLevel, Error> {
    let mut level = 0;
    // SAFETY: context is live on its owner thread and output is initialized.
    result(unsafe { sys::mv_diagnostic_get_level(runtime.live()?, &mut level) })?;
    log_level_from_native(level)
}
fn diagnostic_log(
    runtime: &Rc<Runtime>,
    level: crate::LogLevel,
    message: &str,
) -> Result<(), Error> {
    if level == crate::LogLevel::Off {
        return Err(Error::InvalidArgument);
    }
    // SAFETY: borrowed UTF-8 bytes are valid for this length-delimited call.
    result(unsafe {
        sys::mv_diagnostic_log(
            runtime.live()?,
            log_level_native(level),
            sys::MV_DIAG_ORIGIN_GAME_RUST,
            message.as_ptr().cast(),
            message.len(),
        )
    })
}
fn diagnostic_stats(runtime: &Rc<Runtime>) -> Result<crate::DebugStats, Error> {
    let ctx = runtime.live()?;
    let mut core = sys::MvDiagnosticSnapshot {
        size: std::mem::size_of::<sys::MvDiagnosticSnapshot>() as u32,
        version: 1,
        ..Default::default()
    };
    // SAFETY: initialized versioned output records and live owner-thread services.
    result(unsafe { sys::mv_diagnostic_snapshot(ctx, &mut core) })?;
    #[cfg(feature = "graphics")]
    let platform = {
        let mut platform = sys::MvPlatformDiagnosticSnapshot {
            size: std::mem::size_of::<sys::MvPlatformDiagnosticSnapshot>() as u32,
            version: 1,
            ..Default::default()
        };
        // SAFETY: graphics feature links the platform adapter and this is its owner thread.
        result(unsafe { sys::graphics::mv_platform_diagnostic_snapshot(&mut platform) })?;
        platform
    };
    #[cfg(not(feature = "graphics"))]
    let platform = sys::MvPlatformDiagnosticSnapshot::default();
    let window = (platform.availability & sys::MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE != 0)
        .then_some(crate::WindowResourceStats {
            textures: platform.textures,
            fonts: platform.fonts,
        });
    let audio = (platform.availability & sys::MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE != 0)
        .then_some(crate::AudioResourceStats {
            decoded_sound_samples: platform.decoded_sound_samples,
            music_streams: platform.music_streams,
            sound_instances: platform.sound_instances,
        });
    let process = if core.callback_active != 0 {
        let reference = sys::MvProcessRef {
            runtime: core.runtime,
            id: core.current_process,
        };
        let mut info = sys::MvProcessInfo::default();
        // SAFETY: active callback reports its live process; output is initialized.
        if unsafe { sys::mv_process_info(ctx, reference, &mut info) } == sys::MV_OK {
            let status = match info.status {
                sys::MV_PROCESS_RUNNING => Some(crate::Status::Running),
                sys::MV_PROCESS_SLEEPING => Some(crate::Status::Sleeping),
                sys::MV_PROCESS_FROZEN => Some(crate::Status::Frozen),
                _ => None,
            };
            status.map(|status| crate::CurrentProcessStats {
                id: info.id,
                parent: info.parent,
                type_id: info.type_id,
                status,
            })
        } else {
            None
        }
    } else {
        None
    };
    Ok(crate::DebugStats {
        runtime: crate::RuntimeStats {
            id: format!(
                "{:016x}{:016x}{:016x}",
                core.runtime.high, core.runtime.low, core.runtime.sequence
            ),
            time_ms: core.monotonic_time_ms,
            timestamp_available: core.timestamp_available != 0,
        },
        tick: crate::TickStats {
            planned: core.planned_ticks,
            actual: core.actual_ticks,
        },
        processes: crate::ProcessStats {
            total: core.live_processes,
            running: core.running_processes,
            sleeping: core.sleeping_processes,
            frozen: core.frozen_processes,
        },
        process,
        scheduler: crate::SchedulerStats {
            spawned: core.successful_publications,
            terminated: core.logical_deaths,
            native_callbacks: core.native_callbacks,
            planned_ticks: core.planned_ticks,
            dropped_ms: core.dropped_seconds * 1000.0,
        },
        messages: crate::MessageStats {
            pending: core.queued_messages,
        },
        resources: crate::ResourceStats {
            managed: core.owned_resources,
            window,
            audio,
        },
        rendering: (platform.availability & sys::MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE != 0)
            .then_some(crate::RenderingStats {
                frames: platform.window_end_calls,
                retained_commands: (core.availability
                    & sys::MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE
                    != 0)
                    .then_some(core.retained_commands),
            }),
    })
}

fn log_level_native(level: crate::LogLevel) -> i32 {
    match level {
        crate::LogLevel::Trace => sys::MV_DIAG_TRACE,
        crate::LogLevel::Debug => sys::MV_DIAG_DEBUG,
        crate::LogLevel::Info => sys::MV_DIAG_INFO,
        crate::LogLevel::Warn => sys::MV_DIAG_WARN,
        crate::LogLevel::Error => sys::MV_DIAG_ERROR,
        crate::LogLevel::Off => sys::MV_DIAG_OFF,
    }
}
fn log_level_from_native(level: i32) -> Result<crate::LogLevel, Error> {
    match level {
        sys::MV_DIAG_TRACE => Ok(crate::LogLevel::Trace),
        sys::MV_DIAG_DEBUG => Ok(crate::LogLevel::Debug),
        sys::MV_DIAG_INFO => Ok(crate::LogLevel::Info),
        sys::MV_DIAG_WARN => Ok(crate::LogLevel::Warn),
        sys::MV_DIAG_ERROR => Ok(crate::LogLevel::Error),
        sys::MV_DIAG_OFF => Ok(crate::LogLevel::Off),
        other => Err(Error::UnexpectedNative(other)),
    }
}
impl Drop for Game {
    fn drop(&mut self) {
        // Invalidate tokens before destructors run; none can reenter shutdown.
        if let Some(native) = self.runtime.native.take() {
            // SAFETY: Game is not Send and cannot be dropped during its tick.
            unsafe {
                sys::mv_context_destroy(native.as_ptr());
            }
        }
    }
}

/// Owned process configuration. Child spawns attach by default. Root spawns
/// have no creator or owner.
#[derive(Clone, Copy, Debug)]
pub struct SpawnOptions {
    pub priority: i64,
    /// None inherits the current game default. Some(0) and Some(60) run every eligible tick.
    pub fps: Option<u32>,
    pub attached: bool,
    pub type_id: u64,
    /// Visual opacity in the closed interval 0..=1. Defaults to 1.
    pub alpha: f64,
    /// Copied RGBA tint. Defaults to opaque white.
    pub tint: crate::graphic::Color,
    /// Blend operation. Defaults to alpha blending.
    pub blend: Blend,
}

/// Process blend operation used by native visual-property accessors.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(i32)]
pub enum Blend {
    #[default]
    Alpha = 0,
    Add = 1,
    Multiply = 2,
}
impl Default for SpawnOptions {
    fn default() -> Self {
        Self {
            priority: 0,
            fps: None,
            attached: true,
            type_id: 0,
            alpha: 1.0,
            tint: crate::graphic::Color::rgb(255, 255, 255),
            blend: Blend::Alpha,
        }
    }
}

/// Copyable native state, never a borrow into suspended Rust game state.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Snapshot {
    pub alive: bool,
    pub status: Option<Status>,
    pub reason: Option<EndReason>,
    pub creator_id: u64,
    pub owner_id: u64,
    pub priority: i64,
    pub type_id: u64,
}
pub(crate) struct HandleInner {
    native: NonNull<sys::MvProcessHandle>,
    pub(crate) runtime: Rc<Runtime>,
    pub(crate) reference: sys::MvProcessRef,
}
impl Drop for HandleInner {
    fn drop(&mut self) {
        // SAFETY: owned handles can be released after their native context ends.
        unsafe {
            sys::mv_process_handle_destroy(self.native.as_ptr());
        }
    }
}
#[derive(Clone)]
pub struct Handle {
    pub(crate) inner: Rc<HandleInner>,
}
impl PartialEq for Handle {
    fn eq(&self, other: &Self) -> bool {
        self.inner.reference == other.inner.reference
    }
}
impl Eq for Handle {}

/// A point for a geometry or movement query. A handle target is read from its
/// current native position and must belong to the same game as the receiver.
pub enum PointTarget<'a> {
    Point((f64, f64)),
    Handle(&'a Handle),
}
impl<'a> From<(f64, f64)> for PointTarget<'a> {
    fn from(value: (f64, f64)) -> Self {
        Self::Point(value)
    }
}
impl<'a> From<&'a Handle> for PointTarget<'a> {
    fn from(value: &'a Handle) -> Self {
        Self::Handle(value)
    }
}

impl Handle {
    pub fn id(&self) -> u64 {
        self.inner.reference.id
    }
    pub fn snapshot(&self) -> Result<Snapshot, Error> {
        let mut info = sys::MvProcessHandleInfo::default();
        // SAFETY: this owned handle and output remain valid for the whole call.
        result(unsafe { sys::mv_process_handle_snapshot(self.inner.native.as_ptr(), &mut info) })?;
        let (status, reason) = if info.alive != 0 {
            let status = match info.process.status {
                sys::MV_PROCESS_RUNNING => Status::Running,
                sys::MV_PROCESS_SLEEPING => Status::Sleeping,
                sys::MV_PROCESS_FROZEN => Status::Frozen,
                _ => return Err(Error::UnexpectedNative(info.process.status)),
            };
            (Some(status), None)
        } else {
            let reason = match info.reason {
                sys::MV_END_KILLED => EndReason::Killed,
                sys::MV_END_RETURNED => EndReason::Returned,
                sys::MV_END_ERROR => EndReason::Error,
                _ => return Err(Error::UnexpectedNative(info.reason)),
            };
            (None, Some(reason))
        };
        Ok(Snapshot {
            alive: info.alive != 0,
            status,
            reason,
            creator_id: info.process.creator_id,
            owner_id: info.process.parent,
            priority: info.process.priority,
            type_id: info.process.type_id,
        })
    }
    pub fn children(&self, relation: Relation, type_id: u64) -> Result<Vec<Handle>, Error> {
        self.related(relation, type_id, false)
    }
    pub fn descendants(&self, relation: Relation, type_id: u64) -> Result<Vec<Handle>, Error> {
        self.related(relation, type_id, true)
    }
    fn related(
        &self,
        relation: Relation,
        type_id: u64,
        recursive: bool,
    ) -> Result<Vec<Handle>, Error> {
        let ctx = self.inner.runtime.live()?;
        let read = match (relation, recursive) {
            (Relation::Ownership, false) => sys::mv_process_children,
            (Relation::Ownership, true) => sys::mv_process_descendants,
            (Relation::Creation, false) => sys::mv_process_creation_children,
            (Relation::Creation, true) => sys::mv_process_creation_descendants,
        };
        // SAFETY: the handle fixes the runtime; query copies initialized records.
        let records = collect_native(|out, capacity, total| unsafe {
            read(ctx, self.id(), type_id, out, capacity, total)
        })?;
        handles(&self.inner.runtime, records)
    }
    pub fn kill(&self) -> Result<bool, Error> {
        let mut killed = 0;
        // SAFETY: immutable context-scoped identity, valid owner-thread context.
        result(unsafe {
            sys::mv_process_kill(
                self.inner.runtime.live()?,
                self.inner.reference,
                &mut killed,
            )
        })?;
        Ok(killed != 0)
    }
    /// Copy native position. Lua numeric fields and graph rendering share this state.
    pub fn position(&self) -> Result<(f64, f64), Error> {
        let (mut x, mut y) = (0.0, 0.0);
        // SAFETY: live owner-thread context, fixed identity and distinct outputs.
        result(unsafe {
            sys::mv_process_position(
                self.inner.runtime.live()?,
                self.inner.reference,
                &mut x,
                &mut y,
            )
        })?;
        Ok((x, y))
    }
    /// Set both finite native coordinates atomically, without updating colliders.
    pub fn set_position(&self, x: f64, y: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context; native validates identity and coordinates.
        result(unsafe {
            sys::mv_process_set_position(self.inner.runtime.live()?, self.inner.reference, x, y)
        })
    }
    fn point_target<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<(f64, f64), Error> {
        match target.into() {
            PointTarget::Point(point) => Ok(point),
            PointTarget::Handle(handle) => {
                if !Rc::ptr_eq(&self.inner.runtime, &handle.inner.runtime) {
                    return Err(Error::ForeignContext);
                }
                handle.position()
            }
        }
    }
    /// Move along the process angle without changing orientation. Native movement
    /// does not apply collision response; colliders keep their native transform semantics.
    pub fn advance(&self, distance: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context and immutable process identity.
        result(unsafe {
            sys::mv_process_advance(
                self.inner.runtime.live()?,
                self.inner.reference,
                distance,
                ptr::null(),
            )
        })
    }
    /// Move along an explicit angle without changing orientation or applying collision response.
    pub fn advance_at(&self, distance: f64, angle: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context and immutable process identity.
        result(unsafe {
            sys::mv_process_advance(
                self.inner.runtime.live()?,
                self.inner.reference,
                distance,
                &angle,
            )
        })
    }
    /// Move by a displacement without changing orientation or applying collision response.
    pub fn move_by(&self, dx: f64, dy: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context and immutable process identity.
        result(unsafe {
            sys::mv_process_move(self.inner.runtime.live()?, self.inner.reference, dx, dy)
        })
    }
    /// Move toward a point or same-game handle by at most `distance`.
    pub fn move_towards<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
        distance: f64,
    ) -> Result<(), Error> {
        let (x, y) = self.point_target(target)?;
        // SAFETY: live owner-thread context and immutable process identity.
        result(unsafe {
            sys::mv_process_move_towards(
                self.inner.runtime.live()?,
                self.inner.reference,
                x,
                y,
                distance,
            )
        })
    }
    /// Add degrees to the visual angle. Does not normalize the stored angle.
    pub fn turn(&self, angle: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context and immutable process identity.
        result(unsafe {
            sys::mv_process_turn(self.inner.runtime.live()?, self.inner.reference, angle)
        })
    }
    /// Turn to face a point or same-game handle, without an angular limit.
    pub fn turn_towards<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<(), Error> {
        self.turn_towards_with_limit(target, None)
    }
    /// Turn toward a point or same-game handle by at most `maximum_angle` degrees.
    pub fn turn_towards_limited<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
        maximum_angle: f64,
    ) -> Result<(), Error> {
        self.turn_towards_with_limit(target, Some(maximum_angle))
    }
    fn turn_towards_with_limit<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
        maximum_angle: Option<f64>,
    ) -> Result<(), Error> {
        let (x, y) = self.point_target(target)?;
        let limit = maximum_angle.unwrap_or(0.0);
        let limit_ptr = maximum_angle.as_ref().map_or(ptr::null(), |_| &limit);
        // SAFETY: live owner-thread context, immutable identity and optional live scalar.
        result(unsafe {
            sys::mv_process_turn_towards(
                self.inner.runtime.live()?,
                self.inner.reference,
                x,
                y,
                limit_ptr,
            )
        })
    }
    /// Distance to a point or same-game handle.
    pub fn distance_to<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<f64, Error> {
        crate::math::distance(self.position()?, self.point_target(target)?)
    }
    /// Clockwise screen-coordinate angle to a point or same-game handle.
    pub fn angle_to<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<f64, Error> {
        crate::math::angle_between(self.position()?, self.point_target(target)?)
    }
    /// Unit direction to a point or same-game handle.
    pub fn direction_to<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
    ) -> Result<(f64, f64), Error> {
        crate::math::direction(self.position()?, self.point_target(target)?)
    }
    /// Copy native visual angle. Collider transforms remain explicit in Rust.
    pub fn angle(&self) -> Result<f64, Error> {
        let mut value = 0.0;
        // SAFETY: live owner-thread context, fixed identity and valid output.
        result(unsafe {
            sys::mv_process_angle(self.inner.runtime.live()?, self.inner.reference, &mut value)
        })?;
        Ok(value)
    }
    /// Store finite angle without normalization. Does not update colliders.
    pub fn set_angle(&self, value: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context; native validates identity and value.
        result(unsafe {
            sys::mv_process_set_angle(self.inner.runtime.live()?, self.inner.reference, value)
        })
    }
    /// Copy native visual scale. Collider transforms remain explicit in Rust.
    pub fn scale(&self) -> Result<f64, Error> {
        let mut value = 0.0;
        // SAFETY: live owner-thread context, fixed identity and valid output.
        result(unsafe {
            sys::mv_process_scale(self.inner.runtime.live()?, self.inner.reference, &mut value)
        })?;
        Ok(value)
    }
    /// Store finite scale without normalization. Does not update colliders.
    pub fn set_scale(&self, value: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context; native validates identity and value.
        result(unsafe {
            sys::mv_process_set_scale(self.inner.runtime.live()?, self.inner.reference, value)
        })
    }
    pub fn alpha(&self) -> Result<f64, Error> {
        let mut value = 0.0;
        result(unsafe {
            sys::mv_process_alpha(self.inner.runtime.live()?, self.inner.reference, &mut value)
        })?;
        Ok(value)
    }
    pub fn set_alpha(&self, value: f64) -> Result<(), Error> {
        result(unsafe {
            sys::mv_process_set_alpha(self.inner.runtime.live()?, self.inner.reference, value)
        })
    }
    pub fn tint(&self) -> Result<crate::graphic::Color, Error> {
        let mut value = crate::graphic::Color::default();
        result(unsafe {
            sys::mv_process_tint(self.inner.runtime.live()?, self.inner.reference, &mut value)
        })?;
        Ok(value)
    }
    pub fn set_tint(&self, value: crate::graphic::Color) -> Result<(), Error> {
        result(unsafe {
            sys::mv_process_set_tint(self.inner.runtime.live()?, self.inner.reference, value)
        })
    }
    pub fn blend(&self) -> Result<Blend, Error> {
        let mut value = 0;
        result(unsafe {
            sys::mv_process_blend(self.inner.runtime.live()?, self.inner.reference, &mut value)
        })?;
        match value {
            0 => Ok(Blend::Alpha),
            1 => Ok(Blend::Add),
            2 => Ok(Blend::Multiply),
            other => Err(Error::UnexpectedNative(other)),
        }
    }
    pub fn set_blend(&self, value: Blend) -> Result<(), Error> {
        result(unsafe {
            sys::mv_process_set_blend(
                self.inner.runtime.live()?,
                self.inner.reference,
                value as i32,
            )
        })
    }
    pub fn z(&self) -> Result<f64, Error> {
        let mut z = 0.0;
        // SAFETY: checked owner-thread runtime, immutable identity and output.
        result(unsafe {
            sys::mv_process_z(self.inner.runtime.live()?, self.inner.reference, &mut z)
        })?;
        Ok(z)
    }
    pub fn set_z(&self, z: f64) -> Result<(), Error> {
        // SAFETY: live owner-thread context; native validates identity and z.
        result(unsafe {
            sys::mv_process_set_z(self.inner.runtime.live()?, self.inner.reference, z)
        })
    }
    pub fn set_priority(&self, priority: i64) -> Result<(), Error> {
        // SAFETY: handle fixes the context; the C API validates liveness.
        result(unsafe {
            sys::mv_process_set_priority(self.inner.runtime.live()?, self.id(), priority)
        })
    }
    pub fn set_type(&self, type_id: u64) -> Result<(), Error> {
        // SAFETY: handle fixes the context; the C API validates liveness.
        result(unsafe { sys::mv_process_set_type(self.inner.runtime.live()?, self.id(), type_id) })
    }
}

#[derive(Clone)]
pub struct ProcessContext {
    pub(crate) current: Handle,
    delta: Rc<Cell<f64>>,
    wait: Rc<WaitState>,
}
impl ProcessContext {
    /// Borrow this game's persistent storage service, when startup options enabled it.
    pub fn storage(&self) -> Result<Option<crate::Storage<'_>>, Error> {
        crate::Storage::from_context(&self.current.inner.runtime).map_err(storage_view_error)
    }
    /// Number of executed scheduler ticks.
    pub fn game_ticks(&self) -> Result<u64, Error> {
        crate::timing::ticks(&self.current.inner.runtime)
    }
    /// Logical simulation time in fractional milliseconds.
    pub fn game_time_ms(&self) -> Result<f64, Error> {
        crate::timing::game_ms(&self.current.inner.runtime)
    }
    /// Start an independent, one-shot game timer.
    pub fn timer(&self, duration: std::time::Duration) -> Result<crate::Timer, Error> {
        crate::timing::Timer::new(&self.current.inner.runtime, duration)
    }
    /// Suspend until the deadline and the next eligible activation.
    /// Poll this future only from the process that created it.
    /// While it is pending, the scheduler does not poll any part of the task.
    pub fn wait(&self, duration: std::time::Duration) -> Wait {
        Wait {
            process: self.clone(),
            duration,
            token: 0,
            finished: false,
        }
    }
    /// Return a fresh owned copy of the game's immutable project identity.
    pub fn game_info(&self) -> Result<GameInfo, Error> {
        game_info_snapshot(&self.current.inner.runtime)
    }
    pub fn current(&self) -> Handle {
        self.current.clone()
    }
    pub fn frame(&self) -> Frame {
        Frame::new()
    }
    /// Set the shared context logging threshold from this process.
    pub fn set_log_level(&self, level: crate::LogLevel) -> Result<(), Error> {
        diagnostic_set_level(&self.current.inner.runtime, level)
    }
    /// Read the shared context logging threshold from this process.
    pub fn log_level(&self) -> Result<crate::LogLevel, Error> {
        diagnostic_log_level(&self.current.inner.runtime)
    }
    /// Log from this process. Native records include this process ID while its
    /// callback is active.
    pub fn log(&self, level: crate::LogLevel, message: &str) -> Result<(), Error> {
        diagnostic_log(&self.current.inner.runtime, level, message)
    }
    /// Copy the same context and platform counters available to `Game::stats`.
    pub fn stats(&self) -> Result<crate::DebugStats, Error> {
        diagnostic_stats(&self.current.inner.runtime)
    }
    /// Apply selected shared context visual-debug settings.
    pub fn set_debug(&self, patch: crate::DebugPatch) -> Result<(), Error> {
        debug_set(&self.current.inner.runtime, patch)
    }
    /// Return a fresh copy of shared context visual-debug settings.
    pub fn debug_config(&self) -> Result<crate::DebugConfig, Error> {
        debug_config(&self.current.inner.runtime)
    }
    pub fn position(&self) -> Result<(f64, f64), Error> {
        self.current.position()
    }

    pub fn set_position(&self, x: f64, y: f64) -> Result<(), Error> {
        self.current.set_position(x, y)
    }

    pub fn advance(&self, distance: f64) -> Result<(), Error> {
        self.current.advance(distance)
    }
    pub fn advance_at(&self, distance: f64, angle: f64) -> Result<(), Error> {
        self.current.advance_at(distance, angle)
    }
    pub fn move_by(&self, dx: f64, dy: f64) -> Result<(), Error> {
        self.current.move_by(dx, dy)
    }
    pub fn move_towards<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
        distance: f64,
    ) -> Result<(), Error> {
        self.current.move_towards(target, distance)
    }
    pub fn turn(&self, angle: f64) -> Result<(), Error> {
        self.current.turn(angle)
    }
    pub fn turn_towards<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<(), Error> {
        self.current.turn_towards(target)
    }
    pub fn turn_towards_limited<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
        maximum_angle: f64,
    ) -> Result<(), Error> {
        self.current.turn_towards_limited(target, maximum_angle)
    }
    pub fn distance_to<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<f64, Error> {
        self.current.distance_to(target)
    }
    pub fn angle_to<'a>(&self, target: impl Into<PointTarget<'a>>) -> Result<f64, Error> {
        self.current.angle_to(target)
    }
    pub fn direction_to<'a>(
        &self,
        target: impl Into<PointTarget<'a>>,
    ) -> Result<(f64, f64), Error> {
        self.current.direction_to(target)
    }

    pub fn x(&self) -> Result<f64, Error> {
        self.position().map(|(x, _)| x)
    }

    pub fn y(&self) -> Result<f64, Error> {
        self.position().map(|(_, y)| y)
    }

    pub fn set_x(&self, x: f64) -> Result<(), Error> {
        self.set_position(x, self.y()?)
    }

    pub fn set_y(&self, y: f64) -> Result<(), Error> {
        self.set_position(self.x()?, y)
    }

    pub fn z(&self) -> Result<f64, Error> {
        self.current.z()
    }

    pub fn set_z(&self, value: f64) -> Result<(), Error> {
        self.current.set_z(value)
    }

    pub fn angle(&self) -> Result<f64, Error> {
        self.current.angle()
    }

    pub fn set_angle(&self, value: f64) -> Result<(), Error> {
        self.current.set_angle(value)
    }

    pub fn scale(&self) -> Result<f64, Error> {
        self.current.scale()
    }

    pub fn set_scale(&self, value: f64) -> Result<(), Error> {
        self.current.set_scale(value)
    }

    pub fn alpha(&self) -> Result<f64, Error> {
        self.current.alpha()
    }

    pub fn set_alpha(&self, value: f64) -> Result<(), Error> {
        self.current.set_alpha(value)
    }

    pub fn tint(&self) -> Result<crate::graphic::Color, Error> {
        self.current.tint()
    }

    pub fn set_tint(&self, value: crate::graphic::Color) -> Result<(), Error> {
        self.current.set_tint(value)
    }

    pub fn blend(&self) -> Result<Blend, Error> {
        self.current.blend()
    }

    pub fn set_blend(&self, value: Blend) -> Result<(), Error> {
        self.current.set_blend(value)
    }

    /// Simulation seconds since the previous activation. The first poll is zero.
    /// An activation after sleep, freeze, or an unready future includes elapsed
    /// logical ticks. The value stays fixed until the next poll.
    pub fn delta(&self) -> f64 {
        self.delta.get()
    }

    /// Schedule an attached child with the current game defaults.
    pub fn spawn<F, Fut>(&self, run: F) -> Result<Handle, Error>
    where
        F: FnOnce(ProcessContext) -> Fut + 'static,
        Fut: Future<Output = Result<(), Error>> + 'static,
    {
        self.spawn_with(SpawnOptions::default(), run)
    }

    /// Schedule a child, attached to this process unless specified otherwise.
    pub fn spawn_with<F, Fut>(&self, options: SpawnOptions, run: F) -> Result<Handle, Error>
    where
        F: FnOnce(ProcessContext) -> Fut + 'static,
        Fut: Future<Output = Result<(), Error>> + 'static,
    {
        let owner = if options.attached {
            self.current.id()
        } else {
            0
        };
        spawn(
            &self.current.inner.runtime,
            self.current.id(),
            owner,
            options,
            run,
        )
    }
    pub fn signal(&self, target: &Handle, signal: Signal) -> Result<(), Error> {
        signal_in(&self.current.inner.runtime, target, signal, None)
    }
    pub fn signal_tree(
        &self,
        target: &Handle,
        signal: Signal,
        relation: Relation,
    ) -> Result<(), Error> {
        signal_in(&self.current.inner.runtime, target, signal, Some(relation))
    }
    pub fn resource<T: 'static>(&self, value: T) -> Result<Resource<T>, Error> {
        Resource::create(&self.current.inner.runtime, Some(&self.current), value)
    }

    /// Share the window of a game made with [`Game::windowed`]. Use it to create
    /// images inside a process. A frame guard from this window makes the managed
    /// runner fail with [`Error::Busy`] if you keep it across `frame().await`.
    /// The window stays open after `run` while you keep it or one of its images.
    #[cfg(feature = "graphics")]
    pub fn window(&self) -> Result<Rc<crate::window::Window>, Error> {
        self.current.inner.runtime.live()?;
        self.managed_window()
            .ok_or(Error::Platform("no managed window"))
    }

    #[cfg(feature = "graphics")]
    pub(crate) fn managed_window(&self) -> Option<Rc<crate::window::Window>> {
        let runtime = &self.current.inner.runtime;
        runtime.live().ok()?;
        runtime.window.as_ref()?.upgrade()
    }

    /// Ask the managed runner to exit after the current native tick.
    /// A manual host continues to control its own loop.
    #[cfg(feature = "graphics")]
    pub fn quit(&self) -> Result<(), Error> {
        let runtime = &self.current.inner.runtime;
        runtime.live()?;
        if !self.current.snapshot()?.alive {
            return Err(Error::NotFound);
        }
        if runtime.window.is_none() {
            return Err(Error::Platform("no managed window"));
        }
        runtime.quit_requested.set(true);
        Ok(())
    }
}
fn storage_view_error(error: crate::StorageError) -> Error {
    match error {
        crate::StorageError::Closed => Error::Closed,
        error => Error::Storage(error),
    }
}
fn signal_in(
    runtime: &Rc<Runtime>,
    target: &Handle,
    signal: Signal,
    tree: Option<Relation>,
) -> Result<(), Error> {
    if !Rc::ptr_eq(runtime, &target.inner.runtime) {
        return Err(Error::ForeignContext);
    }
    let signal = match signal {
        Signal::Sleep => sys::MV_SIGNAL_SLEEP,
        Signal::Freeze => sys::MV_SIGNAL_FREEZE,
        Signal::Wake => sys::MV_SIGNAL_WAKEUP,
        Signal::Kill => sys::MV_SIGNAL_KILL,
    };
    // SAFETY: the context comparison prevents foreign local ID reuse.
    result(unsafe {
        if tree == Some(Relation::Creation) {
            sys::mv_process_signal_creation_tree(runtime.live()?, target.id(), signal)
        } else {
            sys::mv_process_signal(
                runtime.live()?,
                target.id(),
                signal,
                i32::from(tree.is_some()),
            )
        }
    })
}

#[derive(Default)]
struct WaitState {
    token: Cell<u64>,
    cancel: Cell<u64>,
    waker: RefCell<Option<Waker>>,
}

/// A checked wait on the current process's logical clock.
#[must_use = "a wait does nothing until polled"]
pub struct Wait {
    process: ProcessContext,
    duration: std::time::Duration,
    token: u64,
    finished: bool,
}

impl Future for Wait {
    type Output = Result<(), Error>;
    fn poll(
        mut self: std::pin::Pin<&mut Self>,
        cx: &mut std::task::Context<'_>,
    ) -> std::task::Poll<Self::Output> {
        use std::task::Poll;
        let current = &self.process.current;
        let ctx = current.inner.runtime.live()?;
        let id = current.id();
        if self.token != 0 || self.finished {
            // SAFETY: token zero never matches; only check callback identity.
            result(unsafe { sys::mv_process_wait_cancel(ctx, id, 0) })?;
            if self.finished || self.process.wait.token.get() != self.token {
                self.finished = true;
                return Poll::Ready(Ok(()));
            }
        } else {
            let ms = crate::timing::duration_ms(self.duration)?;
            let mut token = 0;
            // SAFETY: checked live context, output and native callback identity.
            result(unsafe { sys::mv_process_wait_deferred(ctx, id, ms, &mut token) })?;
            self.process.wait.token.set(token);
            self.token = token;
        }
        self.process.wait.waker.replace(Some(cx.waker().clone()));
        Poll::Pending
    }
}

impl Drop for Wait {
    fn drop(&mut self) {
        if self.token != 0 && self.process.wait.token.get() == self.token {
            self.process.wait.waker.take();
            let current = &self.process.current;
            // Dropping from the owner callback cancels immediately. If dropped
            // elsewhere, hand the token back to the next owner callback.
            let cancelled = current.inner.runtime.live().is_ok_and(|ctx| {
                // SAFETY: native validates current callback before mutation.
                unsafe { sys::mv_process_wait_cancel(ctx, current.id(), self.token) == sys::MV_OK }
            });
            if cancelled {
                self.process.wait.token.set(0);
            } else {
                self.process.wait.cancel.set(self.token);
            }
        }
    }
}

struct NativeTask {
    task: Task,
    delta: Rc<Cell<f64>>,
    last_poll: Option<u64>,
    cadence: sys::MvCadence,
    fps: u32,
    first: bool,
    wait: Rc<WaitState>,
}
impl Drop for NativeTask {
    fn drop(&mut self) {
        self.wait.token.set(0);
        self.wait.waker.take();
    }
}
unsafe extern "C" fn step(ctx: *mut sys::MvContext, id: u64, user: *mut c_void) -> i32 {
    let outcome = contain(|| {
        // SAFETY: successful spawn gives C this Box until safe-point cleanup.
        let process = unsafe { &mut *user.cast::<NativeTask>() };
        if process.first {
            process.first = false;
        }
        // SAFETY: validated fps and exclusively callback-owned cadence state.
        else if unsafe { sys::mv_cadence_step(&mut process.cadence, process.fps) } == 0 {
            return Step::Yield;
        }
        let cancel = process.wait.cancel.replace(0);
        if cancel != 0 {
            // SAFETY: this is the owner callback; native checks the token.
            if unsafe { sys::mv_process_wait_cancel(ctx, id, cancel) } != sys::MV_OK {
                return Step::Error;
            }
            if process.wait.token.get() == cancel {
                process.wait.token.set(0);
            }
        }
        let mut ready = -1;
        // SAFETY: this is the owner callback, after cadence has advanced.
        if unsafe { sys::mv_process_wait_ready(ctx, id, &mut ready) } != sys::MV_OK {
            return Step::Error;
        }
        if ready == 0 {
            return Step::Yield;
        }
        if ready == 1 {
            process.wait.token.set(0);
            let waker = process.wait.waker.take();
            if let Some(waker) = waker {
                waker.wake();
            }
        }
        process.task.poll_due(ready == 1, || {
            let mut tick = 0;
            // SAFETY: native callback supplies its live context and the output is valid.
            if unsafe { sys::mv_game_ticks(ctx, &mut tick) } != sys::MV_OK {
                return false;
            }
            let delta = process
                .last_poll
                .replace(tick)
                .map_or(0.0, |last| (tick - last) as f64 / f64::from(SIMULATION_HZ));
            process.delta.set(delta);
            let mut reference = sys::MvProcessRef::default();
            // SAFETY: native callback supplies its live context/id. Clear only
            // after cadence and readiness permit an actual future poll.
            unsafe {
                sys::mv_process_ref_create(ctx, id, &mut reference) == sys::MV_OK
                    && sys::mv_process_draw_clear(ctx, reference) == sys::MV_OK
            }
        })
    });
    match outcome {
        Ok(Step::Yield) => sys::MV_STEP_YIELD,
        Ok(Step::Done) => sys::MV_STEP_DONE,
        _ => sys::MV_STEP_ERROR,
    }
}
unsafe extern "C" fn destroy(user: *mut c_void) {
    // SAFETY: C invokes this exactly once, after poll has returned.
    let _ = contain(|| unsafe {
        drop(Box::from_raw(user.cast::<NativeTask>()));
    });
}
fn validate_fps(fps: u32) -> Result<(), Error> {
    if fps > SIMULATION_HZ {
        return Err(Error::InvalidArgument);
    }
    Ok(())
}

fn spawn<F, Fut>(
    runtime: &Rc<Runtime>,
    creator: u64,
    owner: u64,
    options: SpawnOptions,
    run: F,
) -> Result<Handle, Error>
where
    F: FnOnce(ProcessContext) -> Fut + 'static,
    Fut: Future<Output = Result<(), Error>> + 'static,
{
    if !options.alpha.is_finite() || !(0.0..=1.0).contains(&options.alpha) {
        return Err(Error::InvalidArgument);
    }
    let fps = options.fps.unwrap_or_else(|| runtime.default_fps.get());
    validate_fps(fps)?;
    let ctx = runtime.live()?;
    let delta = Rc::new(Cell::new(0.0));
    let wait = Rc::new(WaitState::default());
    let task = Box::new(NativeTask {
        task: Task::empty(),
        delta: delta.clone(),
        last_poll: None,
        cadence: sys::MvCadence::default(),
        fps,
        first: true,
        wait: wait.clone(),
    });
    let user = Box::into_raw(task);
    let mut id = 0;
    // SAFETY: the allocation remains stable; spawn never invokes the callbacks.
    let code = unsafe {
        sys::mv_process_spawn_related_with_visual(
            ctx,
            creator,
            owner,
            options.priority,
            Some(step),
            Some(destroy),
            user.cast(),
            sys::MvProcessVisual {
                alpha: options.alpha,
                tint: options.tint,
                blend: options.blend as i32,
            },
            &mut id,
        )
    };
    if let Err(error) = result(code) {
        // SAFETY: failed spawn never takes responsibility for user.
        unsafe {
            drop(Box::from_raw(user));
        }
        return Err(error);
    }
    let mut reference = sys::MvProcessRef::default();
    let mut native = std::ptr::null_mut();
    // SAFETY: newly spawned ID is live; all output storage is valid.
    let setup = unsafe {
        result(sys::mv_process_ref_create(ctx, id, &mut reference))
            .and_then(|()| result(sys::mv_process_handle_create(ctx, reference, &mut native)))
            .and_then(|()| result(sys::mv_process_set_type(ctx, id, options.type_id)))
    };
    if let Err(error) = setup {
        // SAFETY: cleanup is deferred by the same native scheduler. No future
        // was installed, and the caller's factory is dropped on this error.
        unsafe {
            sys::mv_process_signal(ctx, id, sys::MV_SIGNAL_KILL, 0);
            if !native.is_null() {
                sys::mv_process_handle_destroy(native);
            }
        }
        return Err(error);
    }
    let handle = Handle {
        inner: Rc::new(HandleInner {
            native: NonNull::new(native).unwrap(),
            runtime: runtime.clone(),
            reference,
        }),
    };
    let process = ProcessContext {
        current: handle.clone(),
        delta,
        wait,
    };
    // SAFETY: spawn cannot run until the next tick, so C has no active borrow.
    // Lazy construction puts factory panics inside the poll panic boundary.
    unsafe {
        (*user).task.install(async move { run(process).await });
    }
    Ok(handle)
}

/// Select the native ownership or historical creation relation explicitly.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Relation {
    Ownership,
    Creation,
}

/// A copied retained creation node. IDs belong to the engine returning it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct LineageEntry {
    pub id: u64,
    pub creator_id: u64,
    pub alive: bool,
}

pub(crate) fn collect_native<T: Default + Clone>(
    mut read: impl FnMut(*mut T, usize, *mut usize) -> i32,
) -> Result<Vec<T>, Error> {
    let mut total = 0;
    result(read(std::ptr::null_mut(), 0, &mut total))?;
    let mut records = Vec::new();
    records
        .try_reserve_exact(total)
        .map_err(|_| Error::OutOfMemory)?;
    records.resize(total, T::default());
    result(read(records.as_mut_ptr(), records.len(), &mut total))?;
    if total > records.len() {
        return Err(Error::BufferTooSmall);
    }
    records.truncate(total);
    Ok(records)
}

fn handles(runtime: &Rc<Runtime>, records: Vec<sys::MvProcessInfo>) -> Result<Vec<Handle>, Error> {
    records
        .into_iter()
        .map(|record| acquire(runtime, record.id))
        .collect()
}

pub(crate) fn acquire(runtime: &Rc<Runtime>, id: u64) -> Result<Handle, Error> {
    let ctx = runtime.live()?;
    let mut reference = sys::MvProcessRef::default();
    let mut native = std::ptr::null_mut();
    // SAFETY: the native APIs validate the ID and copy/allocate owned outputs.
    unsafe {
        result(sys::mv_process_ref_create(ctx, id, &mut reference))?;
        result(sys::mv_process_handle_create(ctx, reference, &mut native))?;
    }
    Ok(Handle {
        inner: Rc::new(HandleInner {
            native: NonNull::new(native).expect("successful owned handle allocation"),
            runtime: runtime.clone(),
            reference,
        }),
    })
}

#[cfg(test)]
mod query_tests {
    use super::*;

    // This test uses the native process clock, which Miri cannot execute.
    #[cfg(not(miri))]
    #[test]
    fn delta_uses_native_ticks_even_when_the_host_does_not_call_game_tick() -> Result<(), Error> {
        let mut game = Game::new()?;
        let samples = Rc::new(RefCell::new(Vec::new()));
        let trace = samples.clone();
        game.spawn(move |p| async move {
            trace.borrow_mut().push((p.game_ticks()?, p.delta()));
            p.frame().await;
            trace.borrow_mut().push((p.game_ticks()?, p.delta()));
            Ok(())
        })?;
        // SAFETY: this test owns the context and does not tick it recursively.
        result(unsafe { sys::mv_process_tick(game.runtime.live()?) })?;
        game.tick()?;
        assert_eq!(&*samples.borrow(), &[(1, 0.0), (2, 1.0 / 60.0)]);
        Ok(())
    }

    #[test]
    fn copied_query_buffers_handle_empty_shrinking_and_growing_counts() {
        for (needed, actual) in [(0, 0), (4, 3), (2, 3)] {
            let result = collect_native::<u64>(|out, capacity, total| {
                // SAFETY: collect_native supplies one count slot and capacity
                // initialized output slots. Never write beyond that capacity.
                unsafe {
                    *total = if capacity == 0 { needed } else { actual };
                    for index in 0..capacity.min(actual) {
                        *out.add(index) = index as u64;
                    }
                }
                sys::MV_OK
            });
            if actual > needed {
                assert_eq!(result, Err(Error::BufferTooSmall));
            } else {
                assert_eq!(result.unwrap(), (0..actual as u64).collect::<Vec<_>>());
            }
        }
        assert_eq!(
            collect_native::<u64>(|_, _, _| sys::MV_NOT_FOUND),
            Err(Error::NotFound)
        );
    }
}
