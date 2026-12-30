// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! One owner-thread window. The caller controls simulation and render timing.
use crate::Error;
use malvado_sys::{self as sys, graphics as ffi};
use std::{
    cell::{Cell, RefCell},
    ffi::CString,
    marker::PhantomData,
    rc::Rc,
    sync::atomic::{AtomicBool, Ordering},
};

pub use ffi::MvColor as Color;
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(i32)]
pub enum WindowMode {
    Windowed = ffi::MV_WINDOW_MODE_WINDOWED,
    Borderless = ffi::MV_WINDOW_MODE_BORDERLESS,
    Fullscreen = ffi::MV_WINDOW_MODE_FULLSCREEN,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WindowState {
    Normal,
    Minimized,
    Maximized,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ScaleMode {
    Integer,
    Fit,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct GameResolution {
    pub width: i32,
    pub height: i32,
    pub scale_mode: ScaleMode,
}
static WINDOW_OWNED: AtomicBool = AtomicBool::new(false);

/// The only safe Rust window owner. Open it on the application main thread.
/// It is independent of Game; dropping it closes the native window.
/// Do not open/close the same native window through another host while owned.
pub struct Window {
    drawing: Cell<bool>,
    local: PhantomData<Rc<()>>,
}
impl Window {
    pub fn open(width: i32, height: i32, title: &str) -> Result<Self, Error> {
        Self::open_with_mode(width, height, title, WindowMode::Windowed)
    }
    pub fn open_with_mode(
        width: i32,
        height: i32,
        title: &str,
        mode: WindowMode,
    ) -> Result<Self, Error> {
        Self::open_configured(width, height, title, mode, None, true)
    }
    /// Open with an explicit user-resizing policy.
    pub fn open_resizable(
        width: i32,
        height: i32,
        title: &str,
        resizable: bool,
    ) -> Result<Self, Error> {
        Self::open_configured(width, height, title, WindowMode::Windowed, None, resizable)
    }
    /// Open with an explicit mode and user-resizing policy.
    pub fn open_with_mode_resizable(
        width: i32,
        height: i32,
        title: &str,
        mode: WindowMode,
        resizable: bool,
    ) -> Result<Self, Error> {
        Self::open_configured(width, height, title, mode, None, resizable)
    }
    /// Open a window with an optional virtual game resolution.
    pub fn open_with_game_resolution(
        width: i32,
        height: i32,
        title: &str,
        mode: WindowMode,
        game: Option<GameResolution>,
    ) -> Result<Self, Error> {
        Self::open_configured(width, height, title, mode, game, true)
    }
    /// Open with an optional virtual game resolution and explicit resize policy.
    pub fn open_with_game_resolution_resizable(
        width: i32,
        height: i32,
        title: &str,
        mode: WindowMode,
        game: Option<GameResolution>,
        resizable: bool,
    ) -> Result<Self, Error> {
        Self::open_configured(width, height, title, mode, game, resizable)
    }
    fn open_configured(
        width: i32,
        height: i32,
        title: &str,
        mode: WindowMode,
        game: Option<GameResolution>,
        resizable: bool,
    ) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        if width <= 0 || height <= 0 {
            return Err(Error::InvalidArgument);
        }
        let title = CString::new(title).map_err(|_| Error::InvalidArgument)?;
        if !main_thread() {
            return Err(Error::Platform(
                "window requires the application main thread",
            ));
        }
        WINDOW_OWNED
            .compare_exchange(false, true, Ordering::AcqRel, Ordering::Acquire)
            .map_err(|_| Error::Busy)?;
        // SAFETY: this thread acquired the single window lease. C copies title.
        let native_game = game.map(|game| ffi::MvGameResolution {
            width: game.width,
            height: game.height,
            scale_mode: match game.scale_mode {
                ScaleMode::Integer => ffi::MV_SCALE_INTEGER,
                ScaleMode::Fit => ffi::MV_SCALE_FIT,
            },
        });
        if native_game.is_some_and(|game| {
            game.width <= 0
                || game.height <= 0
                || game.width > 4096
                || game.height > 4096
                || i64::from(game.width) * i64::from(game.height) > 4_194_304
        }) {
            WINDOW_OWNED.store(false, Ordering::Release);
            return Err(Error::InvalidArgument);
        }
        let opened = if let Some(game) = native_game.as_ref() {
            let options = ffi::MvWindowOptions {
                width,
                height,
                title: title.as_ptr(),
                mode: mode as i32,
            };
            // SAFETY: this thread owns the lease; both options and game remain valid for the call.
            if resizable {
                unsafe { ffi::mv_window_open_game(&options, game) }
            } else {
                unsafe { ffi::mv_window_open_game_resizable(&options, game, 0) }
            }
        } else if mode == WindowMode::Windowed && resizable {
            // Keep the established entry point for the ordinary window path.
            unsafe { ffi::mv_window_open(width, height, title.as_ptr()) }
        } else {
            let options = ffi::MvWindowOptions {
                width,
                height,
                title: title.as_ptr(),
                mode: mode as i32,
            };
            // SAFETY: this thread owns the lease. C copies the title.
            if resizable {
                unsafe { ffi::mv_window_open_options(&options) }
            } else {
                unsafe { ffi::mv_window_open_options_resizable(&options, 0) }
            }
        };
        if opened == 0 {
            WINDOW_OWNED.store(false, Ordering::Release);
            return Err(Error::Platform("window open failed"));
        }
        Ok(Self {
            drawing: Cell::new(false),
            local: PhantomData,
        })
    }
    pub fn set_mode(&self, mode: WindowMode) -> Result<(), Error> {
        if self.drawing.get() {
            return Err(Error::Busy);
        }
        if unsafe { ffi::mv_window_set_mode(mode as i32) } == 0 {
            return Err(Error::Platform("window mode change failed"));
        }
        Ok(())
    }
    pub fn mode(&self) -> Result<WindowMode, Error> {
        let mut mode = ffi::MV_WINDOW_MODE_WINDOWED;
        if unsafe { ffi::mv_window_mode(&mut mode) } == 0 {
            return Err(Error::Platform("window mode is unavailable"));
        }
        match mode {
            ffi::MV_WINDOW_MODE_WINDOWED => Ok(WindowMode::Windowed),
            ffi::MV_WINDOW_MODE_BORDERLESS => Ok(WindowMode::Borderless),
            ffi::MV_WINDOW_MODE_FULLSCREEN => Ok(WindowMode::Fullscreen),
            _ => Err(Error::Platform("window returned an invalid mode")),
        }
    }
    pub fn set_title(&self, title: &str) -> Result<(), Error> {
        let title = CString::new(title).map_err(|_| Error::InvalidArgument)?;
        // SAFETY: owner thread, live window and terminated string.
        if unsafe { ffi::mv_window_set_title(title.as_ptr()) } == 0 {
            return Err(Error::Platform("window title failed"));
        }
        Ok(())
    }
    /// Request positive logical dimensions for the current desktop window.
    /// Read the effective dimensions with [Self::size].
    pub fn set_size(&self, width: i32, height: i32) -> Result<(), Error> {
        if width <= 0 || height <= 0 {
            return Err(Error::InvalidArgument);
        }
        if self.drawing.get() {
            return Err(Error::Busy);
        }
        // SAFETY: live owner-thread window outside a render frame.
        if unsafe { ffi::mv_window_set_size(width, height) } == 0 {
            return Err(Error::Platform("window resize failed"));
        }
        Ok(())
    }
    pub fn size(&self) -> (i32, i32) {
        let (mut width, mut height) = (0, 0);
        // SAFETY: distinct stack outputs and owner-thread window.
        unsafe {
            ffi::mv_window_size(&mut width, &mut height);
        }
        (width, height)
    }
    pub fn position(&self) -> Result<(i32, i32), Error> {
        let (mut x, mut y) = (0, 0);
        if unsafe { ffi::mv_window_position(&mut x, &mut y) } == 0 {
            return Err(Error::Platform("window position is unavailable"));
        }
        Ok((x, y))
    }
    pub fn set_position(&self, x: i32, y: i32) -> Result<(), Error> {
        if self.drawing.get() {
            return Err(Error::Busy);
        }
        if unsafe { ffi::mv_window_set_position(x, y) } == 0 {
            return Err(Error::Platform("window position request failed"));
        }
        Ok(())
    }
    pub fn center(&self) -> Result<(), Error> {
        if self.drawing.get() {
            return Err(Error::Busy);
        }
        if unsafe { ffi::mv_window_center() } == 0 {
            return Err(Error::Platform("window centering is unsupported"));
        }
        Ok(())
    }
    pub fn state(&self) -> Result<WindowState, Error> {
        let mut state = ffi::MV_WINDOW_STATE_NORMAL;
        if unsafe { ffi::mv_window_state(&mut state) } == 0 {
            return Err(Error::Platform("window state is unavailable"));
        }
        match state {
            ffi::MV_WINDOW_STATE_NORMAL => Ok(WindowState::Normal),
            ffi::MV_WINDOW_STATE_MINIMIZED => Ok(WindowState::Minimized),
            ffi::MV_WINDOW_STATE_MAXIMIZED => Ok(WindowState::Maximized),
            _ => Err(Error::Platform("window returned an invalid state")),
        }
    }
    pub fn focused(&self) -> Result<bool, Error> {
        match unsafe { ffi::mv_window_focused() } {
            0 => Ok(false),
            1 => Ok(true),
            _ => Err(Error::Platform("window focus is unsupported")),
        }
    }
    pub fn minimize(&self) -> Result<(), Error> {
        self.request_state(0)
    }
    pub fn maximize(&self) -> Result<(), Error> {
        self.request_state(1)
    }
    pub fn restore(&self) -> Result<(), Error> {
        self.request_state(2)
    }
    fn request_state(&self, operation: u8) -> Result<(), Error> {
        if self.drawing.get() {
            return Err(Error::Busy);
        }
        let accepted = unsafe {
            match operation {
                0 => ffi::mv_window_minimize(),
                1 => ffi::mv_window_maximize(),
                _ => ffi::mv_window_restore(),
            }
        };
        if accepted == 0 {
            Err(Error::Platform("window state request failed"))
        } else {
            Ok(())
        }
    }
    pub fn resized(&self) -> bool {
        unsafe { ffi::mv_window_resized() != 0 }
    }
    /// Configured virtual dimensions, or the logical window size when unset.
    pub fn game_size(&self) -> (i32, i32) {
        let (mut width, mut height) = (0, 0);
        // SAFETY: distinct stack outputs and owner-thread window.
        unsafe {
            ffi::mv_game_size(&mut width, &mut height);
        }
        (width, height)
    }
    /// Convert window-relative logical pixels. Bars and unavailable windows return `None`.
    pub fn window_to_game(&self, x: f64, y: f64) -> Option<(f64, f64)> {
        let (mut game_x, mut game_y) = (0.0, 0.0);
        // SAFETY: distinct valid outputs; the window remains owned by self.
        if unsafe { ffi::mv_window_to_game(x, y, &mut game_x, &mut game_y) } == 0 {
            None
        } else {
            Some((game_x, game_y))
        }
    }
    /// Current fractional mouse coordinates in game space, or `None` outside
    /// the presented game area or when mouse coordinates are unavailable.
    pub fn mouse_game_position(&self) -> Option<(f64, f64)> {
        let (mut game_x, mut game_y) = (0.0, 0.0);
        // SAFETY: distinct valid outputs; the window remains owned by self.
        if unsafe { ffi::mv_mouse_game_position(&mut game_x, &mut game_y) } == 0 {
            None
        } else {
            Some((game_x, game_y))
        }
    }
    pub fn should_close(&self) -> bool {
        // SAFETY: live owner-thread window.
        unsafe { ffi::mv_window_should_close() != 0 }
    }
    /// Begin one render frame. Dropping its guard ends drawing and polls events.
    /// Nested frames return Busy. This does not advance the process scheduler.
    pub fn frame(&self, background: Color) -> Result<Frame<'_>, Error> {
        if self.drawing.replace(true) {
            return Err(Error::Busy);
        }
        // SAFETY: this window owns the only active frame.
        unsafe {
            ffi::mv_window_begin(background);
        }
        Ok(Frame {
            window: self,
            images: RefCell::new(Vec::new()),
            fonts: RefCell::new(Vec::new()),
        })
    }
}
impl Drop for Window {
    fn drop(&mut self) {
        // SAFETY: the unique window owner runs on its creating thread. Finish
        // a forgotten frame before closing; ordinary guards already ended it.
        unsafe {
            if self.drawing.replace(false) {
                ffi::mv_window_end();
            }
            ffi::mv_window_close();
        }
        WINDOW_OWNED.store(false, Ordering::Release);
    }
}
/// A live render frame borrows its window and cannot outlive it.
pub struct Frame<'a> {
    pub(crate) window: &'a Window,
    pub(crate) images: RefCell<Vec<crate::image::Image>>,
    pub(crate) fonts: RefCell<Vec<crate::font::Font>>,
}
impl Drop for Frame<'_> {
    fn drop(&mut self) {
        // SAFETY: the borrowed window remains live; only one guard can exist.
        unsafe {
            ffi::mv_window_end();
        }
        self.window.drawing.set(false);
    }
}
/// Window and frame ownership stay on the creating thread.
/// ```compile_fail
/// use malvado::window::Window;
/// fn invalid(window: Window) { std::thread::spawn(move || drop(window)); }
/// ```
/// A frame cannot outlive its window.
/// ```compile_fail
/// use malvado::window::{Window, Color};
/// let frame = {
///     let window = Window::open(160, 120, "game").unwrap();
///     window.frame(Color::default()).unwrap()
/// };
/// drop(frame);
/// ```
mod ownership_contract {}

#[cfg(target_os = "macos")]
pub(crate) fn main_thread() -> bool {
    unsafe extern "C" {
        fn pthread_main_np() -> std::ffi::c_int;
    }
    // SAFETY: this system query has no pointers or initialization requirement.
    unsafe { pthread_main_np() != 0 }
}
#[cfg(target_os = "linux")]
pub(crate) fn main_thread() -> bool {
    unsafe extern "C" {
        fn gettid() -> std::ffi::c_int;
    }
    // SAFETY: the Linux thread ID query has no arguments or retained state.
    unsafe { gettid() as u32 == std::process::id() }
}

#[cfg(target_os = "android")]
pub(crate) fn main_thread() -> bool {
    unsafe extern "C" {
        fn mv_rust_android_app_thread() -> std::ffi::c_int;
    }
    // SAFETY: the helper compares this thread with the NativeActivity app thread.
    unsafe { mv_rust_android_app_thread() != 0 }
}

/// Supported physical keys. Values are checked against the installed C enum.
#[repr(i32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Key {
    Digit0 = ffi::MV_KEY_0,
    Digit1 = ffi::MV_KEY_1,
    Digit2 = ffi::MV_KEY_2,
    Digit3 = ffi::MV_KEY_3,
    Digit4 = ffi::MV_KEY_4,
    Digit5 = ffi::MV_KEY_5,
    Digit6 = ffi::MV_KEY_6,
    Digit7 = ffi::MV_KEY_7,
    Digit8 = ffi::MV_KEY_8,
    Digit9 = ffi::MV_KEY_9,
    A = ffi::MV_KEY_A,
    B = ffi::MV_KEY_B,
    C = ffi::MV_KEY_C,
    D = ffi::MV_KEY_D,
    E = ffi::MV_KEY_E,
    F = ffi::MV_KEY_F,
    G = ffi::MV_KEY_G,
    H = ffi::MV_KEY_H,
    I = ffi::MV_KEY_I,
    J = ffi::MV_KEY_J,
    K = ffi::MV_KEY_K,
    L = ffi::MV_KEY_L,
    M = ffi::MV_KEY_M,
    N = ffi::MV_KEY_N,
    O = ffi::MV_KEY_O,
    P = ffi::MV_KEY_P,
    Q = ffi::MV_KEY_Q,
    R = ffi::MV_KEY_R,
    S = ffi::MV_KEY_S,
    T = ffi::MV_KEY_T,
    U = ffi::MV_KEY_U,
    V = ffi::MV_KEY_V,
    W = ffi::MV_KEY_W,
    X = ffi::MV_KEY_X,
    Y = ffi::MV_KEY_Y,
    Z = ffi::MV_KEY_Z,
    Escape = ffi::MV_KEY_ESCAPE,
    Space = ffi::MV_KEY_SPACE,
    Left = ffi::MV_KEY_LEFT,
    Right = ffi::MV_KEY_RIGHT,
    Up = ffi::MV_KEY_UP,
    Down = ffi::MV_KEY_DOWN,
    Enter = ffi::MV_KEY_ENTER,
    Tab = ffi::MV_KEY_TAB,
    Backspace = ffi::MV_KEY_BACKSPACE,
}
impl Window {
    /// Commit buffered transitions once before a shared logical simulation tick.
    /// Do not call this per process. Reads never consume a transition.
    pub fn input_tick(&self) {
        // SAFETY: live owner-thread window, native global snapshot update.
        unsafe {
            ffi::mv_input_tick();
        }
    }
    pub fn key_down(&self, key: Key) -> bool {
        // SAFETY: typed supported key and live owner-thread window.
        unsafe { ffi::mv_key_down(key as i32) != 0 }
    }
    pub fn key_pressed(&self, key: Key) -> bool {
        // SAFETY: reads the shared native snapshot without mutation.
        unsafe { ffi::mv_key_pressed(key as i32) != 0 }
    }
    pub fn key_released(&self, key: Key) -> bool {
        // SAFETY: reads the shared native snapshot without mutation.
        unsafe { ffi::mv_key_released(key as i32) != 0 }
    }
}

#[repr(i32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MouseButton {
    Left = ffi::MV_MOUSE_LEFT,
    Middle = ffi::MV_MOUSE_MIDDLE,
    Right = ffi::MV_MOUSE_RIGHT,
}
#[repr(i32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PadButton {
    A = ffi::MV_PAD_A,
    B = ffi::MV_PAD_B,
    X = ffi::MV_PAD_X,
    Y = ffi::MV_PAD_Y,
    Up = ffi::MV_PAD_UP,
    Down = ffi::MV_PAD_DOWN,
    Left = ffi::MV_PAD_LEFT,
    Right = ffi::MV_PAD_RIGHT,
    LeftBumper = ffi::MV_PAD_LB,
    RightBumper = ffi::MV_PAD_RB,
    Back = ffi::MV_PAD_BACK,
    Start = ffi::MV_PAD_START,
}
#[repr(i32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PadAxis {
    LeftX = ffi::MV_PAD_LEFT_X,
    LeftY = ffi::MV_PAD_LEFT_Y,
    RightX = ffi::MV_PAD_RIGHT_X,
    RightY = ffi::MV_PAD_RIGHT_Y,
    LeftTrigger = ffi::MV_PAD_LEFT_TRIGGER,
    RightTrigger = ffi::MV_PAD_RIGHT_TRIGGER,
}

impl Window {
    /// Logical-window pointer coordinates, without camera or scroll transforms.
    pub fn mouse_position(&self) -> (i32, i32) {
        let (mut x, mut y) = (0, 0);
        // SAFETY: distinct live outputs and the retained owner-thread window.
        unsafe {
            ffi::mv_mouse_position(&mut x, &mut y);
        }
        (x, y)
    }
    /// Non-consuming held state for one supported pointer button.
    pub fn mouse_down(&self, button: MouseButton) -> bool {
        // SAFETY: supported typed button on the live native window.
        unsafe { ffi::mv_mouse_down(button as i32) != 0 }
    }
    /// Whether a press was observed for the current logical tick. Reads are non-consuming.
    pub fn mouse_pressed(&self, button: MouseButton) -> bool {
        // SAFETY: supported typed button on the live native window.
        unsafe { ffi::mv_mouse_pressed(button as i32) != 0 }
    }
    /// Whether a release was observed for the current logical tick. Reads are non-consuming.
    pub fn mouse_released(&self, button: MouseButton) -> bool {
        // SAFETY: supported typed button on the live native window.
        unsafe { ffi::mv_mouse_released(button as i32) != 0 }
    }
    /// Native slots are 0..3. Invalid/disconnected slots return neutral values.
    pub fn pad_connected(&self, slot: u8) -> bool {
        // SAFETY: integer slot; native code validates availability and bounds.
        unsafe { ffi::mv_pad_connected(slot.into()) != 0 }
    }
    /// Non-consuming held state; unavailable or invalid slots return false.
    pub fn pad_button_down(&self, slot: u8, button: PadButton) -> bool {
        // SAFETY: supported typed button; C validates the slot and connection.
        unsafe { ffi::mv_pad_button_down(slot.into(), button as i32) != 0 }
    }
    /// Whether a press was observed for the current logical tick. Connection establishes a baseline.
    pub fn pad_button_pressed(&self, slot: u8, button: PadButton) -> bool {
        // SAFETY: supported typed button; C validates the slot and connection.
        unsafe { ffi::mv_pad_button_pressed(slot.into(), button as i32) != 0 }
    }
    /// Whether a release was observed for the current logical tick. Disconnected slots return false.
    pub fn pad_button_released(&self, slot: u8, button: PadButton) -> bool {
        // SAFETY: supported typed button; C validates the slot and connection.
        unsafe { ffi::mv_pad_button_released(slot.into(), button as i32) != 0 }
    }
    /// Sticks use -1..1 and triggers 0..1. Missing slots/axes return zero.
    pub fn pad_axis(&self, slot: u8, axis: PadAxis) -> f32 {
        // SAFETY: supported typed axis; C handles missing devices/axes and clamps.
        unsafe { ffi::mv_pad_axis(slot.into(), axis as i32) }
    }
    /// Request the Android on-screen keyboard. True means the request was submitted.
    /// Returns false when the Activity has no editor bridge or on other platforms.
    pub fn set_text_input_keyboard(&self, visible: bool) -> bool {
        // SAFETY: a live Window belongs to the current thread.
        unsafe { ffi::mv_text_input_set_keyboard(i32::from(visible)) != 0 }
    }

    /// Pop one Unicode scalar from the shared native queue. This consumes input;
    /// key, mouse, and controller held-state and transition queries are non-consuming.
    pub fn text_input_next(&self) -> Option<char> {
        let mut codepoint = 0;
        // SAFETY: exclusive valid output on the live window owner thread.
        if unsafe { ffi::mv_text_input_next(&mut codepoint) } == 0 {
            return None;
        }
        char::from_u32(codepoint)
    }
}

#[cfg(windows)]
pub(crate) fn main_thread() -> bool {
    unsafe extern "C" {
        fn malvado_rust_main_thread() -> std::ffi::c_int;
    }
    // SAFETY: read-only native thread inventory; no pointers or callbacks.
    unsafe { malvado_rust_main_thread() != 0 }
}

// The weak game service does not keep the window alive after the game ends.
impl crate::ProcessContext {
    pub fn key_down(&self, key: Key) -> bool {
        self.managed_window()
            .is_some_and(|window| window.key_down(key))
    }

    pub fn key_pressed(&self, key: Key) -> bool {
        self.managed_window()
            .is_some_and(|window| window.key_pressed(key))
    }

    pub fn key_released(&self, key: Key) -> bool {
        self.managed_window()
            .is_some_and(|window| window.key_released(key))
    }

    pub fn mouse_position(&self) -> (i32, i32) {
        self.managed_window()
            .map_or((0, 0), |window| window.mouse_position())
    }

    pub fn mouse_down(&self, button: MouseButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.mouse_down(button))
    }

    pub fn mouse_pressed(&self, button: MouseButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.mouse_pressed(button))
    }

    pub fn mouse_released(&self, button: MouseButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.mouse_released(button))
    }

    pub fn pad_connected(&self, slot: u8) -> bool {
        self.managed_window()
            .is_some_and(|window| window.pad_connected(slot))
    }

    pub fn pad_button_down(&self, slot: u8, button: PadButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.pad_button_down(slot, button))
    }

    pub fn pad_button_pressed(&self, slot: u8, button: PadButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.pad_button_pressed(slot, button))
    }

    pub fn pad_button_released(&self, slot: u8, button: PadButton) -> bool {
        self.managed_window()
            .is_some_and(|window| window.pad_button_released(slot, button))
    }

    pub fn pad_axis(&self, slot: u8, axis: PadAxis) -> f32 {
        self.managed_window()
            .map_or(0.0, |window| window.pad_axis(slot, axis))
    }

    pub fn text_input_next(&self) -> Option<char> {
        self.managed_window()
            .and_then(|window| window.text_input_next())
    }

    pub fn set_text_input_keyboard(&self, visible: bool) -> bool {
        self.managed_window()
            .is_some_and(|window| window.set_text_input_keyboard(visible))
    }
}
