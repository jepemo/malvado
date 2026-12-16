// Malvado 2; SPDX-License-Identifier: Apache-2.0
use crate::Error;
use crate::engine::{Runtime, result};
use malvado_sys as sys;
use std::ptr::{self, NonNull};
use std::rc::{Rc, Weak};
use std::time::Duration;

/// Monotonic time in milliseconds with an unspecified origin.
pub fn time_ms() -> Result<f64, Error> {
    let mut out = 0.0;
    // SAFETY: valid output pointer. No game or device needed.
    result(unsafe { sys::mv_time_ms(&mut out) })?;
    Ok(out)
}

pub(crate) fn game_ms(runtime: &Runtime) -> Result<f64, Error> {
    let mut out = 0.0;
    // SAFETY: checked context and valid output.
    result(unsafe { sys::mv_game_time_ms(runtime.live()?, &mut out) })?;
    Ok(out)
}

pub(crate) fn ticks(runtime: &Runtime) -> Result<u64, Error> {
    let mut out = 0;
    // SAFETY: checked context and valid output.
    result(unsafe { sys::mv_game_ticks(runtime.live()?, &mut out) })?;
    Ok(out)
}

pub(crate) fn duration_ms(duration: Duration) -> Result<f64, Error> {
    let ns = duration.as_nanos();
    if ns > 1 << 53 {
        return Err(Error::Overflow);
    }
    let ns = ns as f64;
    let ms = ns / 1e6;
    // Use the nearest millisecond value that is not shorter than the input.
    // The integer nanosecond value is exact in this range.
    Ok(if ms.mul_add(1e6, -ns) < 0.0 {
        ms.next_up()
    } else {
        ms
    })
}

/// An owned one-shot countdown on the game's logical clock.
/// Can outlive the game, but operations then return [`Error::Closed`].
/// Wrap in `Rc<RefCell<_>>` to share the same state between processes.
pub struct Timer {
    native: NonNull<sys::MvTimer>,
    runtime: Weak<Runtime>,
}

impl Timer {
    pub(crate) fn new(runtime: &Rc<Runtime>, duration: Duration) -> Result<Self, Error> {
        let mut out = ptr::null_mut();
        // SAFETY: checked game context and valid output.
        result(unsafe { sys::mv_timer_create(runtime.live()?, duration_ms(duration)?, &mut out) })?;
        Ok(Self {
            native: NonNull::new(out).ok_or(Error::OutOfMemory)?,
            runtime: Rc::downgrade(runtime),
        })
    }

    fn with_context<T>(
        &self,
        f: impl FnOnce(*mut sys::MvContext, *mut sys::MvTimer) -> Result<T, Error>,
    ) -> Result<T, Error> {
        let runtime = self.runtime.upgrade().ok_or(Error::Closed)?;
        f(runtime.live()?, self.native.as_ptr())
    }

    /// Elapsed running time, clamped to the configured duration, in milliseconds.
    pub fn elapsed_ms(&self) -> Result<f64, Error> {
        self.read(sys::mv_timer_elapsed)
    }
    /// Milliseconds left until expiration.
    pub fn remaining_ms(&self) -> Result<f64, Error> {
        self.read(sys::mv_timer_remaining)
    }
    /// Whether this countdown reached its deadline.
    pub fn finished(&self) -> Result<bool, Error> {
        self.read(sys::mv_timer_finished).map(|value| value != 0)
    }
    /// Whether elapsed time is explicitly paused.
    pub fn paused(&self) -> Result<bool, Error> {
        self.read(sys::mv_timer_paused).map(|value| value != 0)
    }
    fn read<T: Default>(
        &self,
        operation: unsafe extern "C" fn(*mut sys::MvContext, *const sys::MvTimer, *mut T) -> i32,
    ) -> Result<T, Error> {
        self.with_context(|ctx, timer| {
            let mut out = T::default();
            // SAFETY: timer is owned here, the game is live, and the output is valid.
            result(unsafe { operation(ctx, timer, &mut out) })?;
            Ok(out)
        })
    }
    /// Restart with the stored duration and clear explicit pause.
    pub fn reset(&mut self) -> Result<(), Error> {
        // SAFETY: the live context owns the clock for this timer; null reuses its duration.
        self.with_context(|ctx, timer| {
            result(unsafe { sys::mv_timer_reset(ctx, timer, ptr::null()) })
        })
    }
    /// Restart with a new duration and clear explicit pause.
    pub fn reset_with(&mut self, duration: Duration) -> Result<(), Error> {
        let ms = duration_ms(duration)?;
        // SAFETY: checked context, owned timer, and duration copied during the call.
        self.with_context(|ctx, timer| result(unsafe { sys::mv_timer_reset(ctx, timer, &ms) }))
    }
    /// Stop counting until resumed. Finished timers stay finished.
    pub fn pause(&mut self) -> Result<(), Error> {
        // SAFETY: checked context and owned timer.
        self.with_context(|ctx, timer| result(unsafe { sys::mv_timer_pause(ctx, timer) }))
    }
    /// Continue counting from the saved elapsed time.
    pub fn resume(&mut self) -> Result<(), Error> {
        // SAFETY: checked context and owned timer.
        self.with_context(|ctx, timer| result(unsafe { sys::mv_timer_resume(ctx, timer) }))
    }
}

impl Drop for Timer {
    fn drop(&mut self) {
        // SAFETY: timer is released once; native does not need a live context.
        unsafe { sys::mv_timer_destroy(self.native.as_ptr()) }
    }
}
