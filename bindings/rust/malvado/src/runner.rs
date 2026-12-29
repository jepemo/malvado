// Malvado 2; SPDX-License-Identifier: Apache-2.0
use crate::{
    Error, Game,
    audio::Audio,
    graphic::BLACK,
    window::{Key, Window},
};
use std::{rc::Rc, time::Instant};

impl Game {
    /// Create a game and its window on the application main thread.
    /// Dimensions must be positive and fit the native signed size.
    pub fn windowed(width: u32, height: u32, title: &str) -> Result<Self, Error> {
        Self::windowed_with_options(width, height, title, crate::GameOptions::default())
    }

    /// Create a game with startup options and its window on the application
    /// main thread. Options configure the game context before the window opens.
    /// Dimensions must be positive and fit the native signed size.
    pub fn windowed_with_options(
        width: u32,
        height: u32,
        title: &str,
        options: crate::GameOptions,
    ) -> Result<Self, Error> {
        let width = i32::try_from(width).map_err(|_| Error::InvalidArgument)?;
        let height = i32::try_from(height).map_err(|_| Error::InvalidArgument)?;
        let resizable = options.resizable.unwrap_or(true);
        let mut game = Self::with_options(options)?;
        game.attach_window(Window::open_resizable(width, height, title, resizable)?);
        Ok(game)
    }

    /// Share the window of a game made with [`Game::windowed`]. Use it to create
    /// images before `run`. The window stays open after `run` while you keep it
    /// or one of its images.
    pub fn window(&self) -> Result<Rc<Window>, Error> {
        self.window
            .clone()
            .ok_or(Error::Platform("no managed window"))
    }

    /// Open the managed audio device on demand. The runner services this
    /// device every render iteration. Call before moving the game into run.
    pub fn audio(&mut self) -> Result<Rc<Audio>, Error> {
        if self.window.is_none() {
            return Err(Error::Platform("no managed window"));
        }
        if let Some(audio) = &self.audio {
            return Ok(audio.clone());
        }
        let audio = Rc::new(Audio::open()?);
        self.audio = Some(audio.clone());
        Ok(audio)
    }

    /// Run a windowed game until close, Escape, a quit request, or the end of
    /// its last process. Errors propagate after native safe-point cleanup.
    /// The game is consumed so all remaining processes are cancelled on exit.
    pub fn run(mut self) -> Result<(), Error> {
        let window = self.window()?;
        let mut previous = Instant::now();
        while !self.quit_requested() && self.process_count() != 0 && !window.should_close() {
            let now = Instant::now();
            for _ in 0..self.advance_time((now - previous).as_secs_f64())? {
                window.input_tick();
                if window.key_down(Key::Escape) || window.key_pressed(Key::Escape) {
                    return Ok(());
                }
                self.tick()?;
                if self.quit_requested() || self.process_count() == 0 {
                    return Ok(());
                }
            }
            previous = now;
            if let Some(audio) = &self.audio {
                audio.update()?;
            }
            let frame = window.frame(BLACK)?;
            frame.process_graphics(&self)?;
            frame.texts(&self)?;
            // Draw the HUD last. It presents the virtual canvas before drawing.
            crate::drawing::valid(unsafe {
                malvado_sys::graphics::mv_window_draw_debug_hud(self.native_context()?)
            })?;
        }
        Ok(())
    }
}
