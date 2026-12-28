// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Experimental Rust gameplay SDK for Malvado 2.0.
//!
//! The SDK is functional and tested. Its public API may change in future 2.x
//! releases before Rust support is declared stable. Significant changes include
//! migration guidance. This label does not apply to the native C core.
//!
//! Start windowed gameplay with the `graphics` feature and the prelude.
//! Owned async processes run on the native C scheduler.
//!
#![cfg_attr(
    feature = "graphics",
    doc = r#"
```no_run
use malvado::prelude::*;

async fn hello(p: ProcessContext) -> Result<(), Error> {
    loop {
        p.draw_text("Hello, Malvado!", (40, 40), 48, WHITE)?;
        p.frame().await;
    }
}

fn main() -> Result<(), Error> {
    let game = Game::windowed(800, 600, "Hello world")?;
    game.spawn(hello)?;
    game.run()
}
```
"#
)]
//! Use `Game::new()` for a headless game or an explicit host loop. Handles and
//! contexts are local to one thread. A cloned waker may cross threads; waking
//! never calls C.
//!
//! ```
//! use malvado::prelude::*;
//! async fn worker(p: ProcessContext) -> Result<(), Error> {
//!     p.frame().await;
//!     Ok(())
//! }
//! let mut game = Game::new()?;
//! game.spawn(worker)?;
//! while game.process_count() != 0 { game.tick()?; }
//! # Ok::<(), Error>(())
//! ```
pub mod android;
pub mod animation;
#[cfg(feature = "assets")]
pub mod asset;
#[cfg(feature = "assets")]
pub mod atlas;
#[cfg(feature = "graphics")]
pub mod audio;
pub mod camera;
pub mod collision;
pub mod commands;
#[cfg(feature = "graphics")]
pub mod drawing;
mod engine;
mod timing;
pub use engine::Wait;
pub use timing::{Timer, time_ms};
#[cfg(feature = "graphics")]
pub mod fade;
#[cfg(feature = "graphics")]
pub mod font;
#[cfg(feature = "assets")]
pub mod fpg;
pub mod graphic;
#[cfg(feature = "graphics")]
pub mod image;
pub mod math;
pub mod palette;
mod resource;
#[cfg(feature = "graphics")]
mod runner;
pub mod storage;
mod task;
#[cfg(feature = "graphics")]
pub mod window;

pub use engine::{
    Blend, Game, GameInfo, GameOptions, Handle, LineageEntry, PointTarget, ProcessContext,
    Relation, Snapshot, SpawnOptions,
};
pub use malvado_sys::ColorError;
pub use palette::Palette;
pub use resource::Resource;
pub use storage::{Storage, StorageEntry, StorageEntryKind, StorageError, StorageOptions};
pub use task::Frame;

pub const MV_DEBUG_FPS: u32 = 1 << 0;
pub const MV_DEBUG_STATS: u32 = 1 << 1;
pub const MV_DEBUG_COLLIDERS: u32 = 1 << 2;
pub const MV_DEBUG_WORLD: u32 = 1 << 3;
pub const MV_DEBUG_BOUNDS: u32 = 1 << 4;
pub const MV_DEBUG_PIVOTS: u32 = 1 << 5;
pub const MV_DEBUG_PROCESS_IDS: u32 = 1 << 6;
pub const MV_DEBUG_ALL: u32 = (1 << 7) - 1;
pub const MV_DEBUG_DEFAULT: u32 = malvado_sys::MV_DEBUG_DEFAULT;

/// Context-owned visual-debug layers used by the window process renderer.
/// Setting these options does not open a window. The managed Lua runner also
/// prepares process-retained worlds; Rust draws a world through its frame API.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct DebugConfig {
    pub fps: bool,
    pub stats: bool,
    pub colliders: bool,
    pub world: bool,
    pub bounds: bool,
    pub pivots: bool,
    pub process_ids: bool,
}

/// Selected visual-debug settings to change. `None` leaves a setting unchanged.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct DebugPatch {
    pub fps: Option<bool>,
    pub stats: Option<bool>,
    pub colliders: Option<bool>,
    pub world: Option<bool>,
    pub bounds: Option<bool>,
    pub pivots: Option<bool>,
    pub process_ids: Option<bool>,
}

/// Native diagnostic severity. `Off` disables context logging and cannot label a record.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LogLevel {
    Trace,
    Debug,
    Info,
    Warn,
    Error,
    Off,
}
/// Copied context and shared-platform diagnostic values.
#[derive(Clone, Debug, PartialEq)]
pub struct DebugStats {
    pub runtime: RuntimeStats,
    pub tick: TickStats,
    pub processes: ProcessStats,
    pub process: Option<CurrentProcessStats>,
    pub scheduler: SchedulerStats,
    pub messages: MessageStats,
    pub resources: ResourceStats,
    pub rendering: Option<RenderingStats>,
}
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RuntimeStats {
    pub id: String,
    pub time_ms: u64,
    pub timestamp_available: bool,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TickStats {
    pub planned: u64,
    pub actual: u64,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ProcessStats {
    pub total: u64,
    pub running: u64,
    pub sleeping: u64,
    pub frozen: u64,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CurrentProcessStats {
    pub id: u64,
    pub parent: u64,
    pub type_id: u64,
    pub status: crate::Status,
}
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct SchedulerStats {
    pub spawned: u64,
    pub terminated: u64,
    pub native_callbacks: u64,
    pub planned_ticks: u64,
    pub dropped_ms: f64,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MessageStats {
    pub pending: u64,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ResourceStats {
    pub managed: u64,
    pub window: Option<WindowResourceStats>,
    pub audio: Option<AudioResourceStats>,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct WindowResourceStats {
    pub textures: u64,
    pub fonts: u64,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct AudioResourceStats {
    pub decoded_sound_samples: u64,
    pub music_streams: u64,
    pub sound_instances: u64,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct RenderingStats {
    pub frames: u64,
    pub retained_commands: Option<u64>,
}

/// Common types, shapes, and colors for gameplay code.
pub mod prelude {
    #[cfg(feature = "graphics")]
    pub use crate::window::{Key, MouseButton, PadAxis, PadButton};
    pub use crate::{
        Blend, ColorError, DebugConfig, DebugPatch, Error, Game, GameOptions, Handle, Palette,
        ProcessContext, Signal, SpawnOptions,
        graphic::{
            BLACK, BLUE, CYAN, Color, GREEN, ORANGE, RED, Style, TRANSPARENT, WHITE, circle, rect,
        },
    };
}

/// Typed failures from the engine. Process includes an async return error or
/// a contained panic; its native end reason is Error.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    Abi(&'static str),
    Color(ColorError),
    Storage(crate::StorageError),
    /// Static diagnostic from the native asset parser.
    Asset(&'static str),
    /// Failure from an initialized or requested platform service.
    Platform(&'static str),
    Closed,
    ForeignContext,
    InvalidArgument,
    Overflow,
    NotFound,
    OutOfMemory,
    Busy,
    Process,
    QueueFull,
    QueueEmpty,
    BufferTooSmall,
    Io,
    /// Native rectangle insertion rejected input, allocation, or capacity.
    WorldInsert,
    UnexpectedNative(i32),
}
impl std::fmt::Display for Error {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(out, "{self:?}")
    }
}
impl std::error::Error for Error {}
impl From<ColorError> for Error {
    fn from(error: ColorError) -> Self {
        Self::Color(error)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Signal {
    Sleep,
    Freeze,
    Wake,
    Kill,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Status {
    Running,
    Sleeping,
    Frozen,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum EndReason {
    Killed,
    Returned,
    Error,
}
/// Game access is local to its owner thread. Moving it to another thread is
/// rejected, also when a process is suspended.
/// ```compile_fail
/// let mut game = malvado::Game::new().unwrap();
/// std::thread::spawn(move || game.tick());
/// ```
/// Process futures own their state. A borrowed mutable local cannot escape
/// into a native process whose lifetime extends past the spawn call.
/// ```compile_fail
/// use malvado::Game;
/// let game = Game::new().unwrap();
/// let mut state = 0;
/// game.spawn(|_| async {
///     state += 1;
///     Ok(())
/// }).unwrap();
/// state += 1;
/// ```
/// Once state moves into a process, external code cannot keep another mutable
/// owner. This prevents aliases to data across an await.
/// ```compile_fail
/// use malvado::Game;
/// let game = Game::new().unwrap();
/// let mut state = vec![1];
/// game.spawn(move |p| async move {
///     let borrowed = &mut state;
///     p.frame().await;
///     borrowed.push(2);
///     Ok(())
/// }).unwrap();
/// state.push(3);
/// ```
/// A process token cannot recursively drive the native scheduler.
/// ```compile_fail
/// use malvado::Game;
/// let game = Game::new().unwrap();
/// game.spawn(|mut p| async move {
///     p.tick()?;
///     Ok(())
/// }).unwrap();
/// ```
mod ownership_contract {}

pub mod text;

mod native_path;
