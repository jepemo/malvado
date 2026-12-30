// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    EndReason,
    drawing::Rectangle,
    image::{Blit, Image, Transform},
    prelude::*,
    window::Window,
};
use std::{cell::Cell, rc::Rc, time::Duration};

unsafe extern "C" {
    fn mv_keyboard_sample(key: i32, pressed: i32, released: i32);
    fn malvado_test_frame_hash(light: *mut i32) -> u64;
    fn malvado_test_pixel(x: i32, y: i32, r: i32, g: i32, b: i32) -> i32;
    #[cfg(target_os = "linux")]
    fn malvado_test_pin_providers();
}

fn press(key: Key) {
    // SAFETY: inject a buffered observation on the live window owner thread.
    unsafe { mv_keyboard_sample(key as i32, 1, 0) };
}

fn frame_hash() -> u64 {
    let mut light = 0;
    // SAFETY: read back the live main-thread frame into an initialized output.
    let hash = unsafe { malvado_test_frame_hash(&mut light) };
    assert!(light > 0);
    hash
}

#[allow(
    dead_code,
    reason = "exercise the real example processes from the test host"
)]
mod catch {
    include!("../examples/catch.rs");

    pub fn verify() -> Result<(), Error> {
        use malvado::{
            collision::Transform,
            graphic::{Geometry, Pivot},
            window::Window,
        };

        let window = Window::open(WIDTH as i32, HEIGHT as i32, "Catch check")?;
        let mut game = Game::new()?;
        let player = game.spawn(player)?;
        let target = player.clone();
        let actor = game.spawn(move |p| ball(p, target))?;

        fn check_frame(
            window: &Window,
            game: &Game,
            ball: (f64, f64),
            score: &str,
        ) -> Result<(), Error> {
            let actual = {
                let frame = window.frame(BLACK)?;
                frame.process_graphics(game)?;
                super::frame_hash()
            };
            let reference = window.frame(BLACK)?;
            reference.graphic(
                Geometry::rectangle(80.0, 16.0, Pivot::Center)?,
                Transform {
                    x: 320.0,
                    y: 320.0,
                    ..Default::default()
                },
                CYAN,
            )?;
            reference.graphic(
                Geometry::circle(12.0)?,
                Transform {
                    x: ball.0,
                    y: ball.1,
                    ..Default::default()
                },
                ORANGE,
            )?;
            reference.text(score, (20, 20), 24, WHITE)?;
            assert_eq!(actual, super::frame_hash(), "{score} at {ball:?}");
            Ok(())
        }

        assert!(actor.graphic()?.is_none());
        game.tick()?;
        assert_eq!(player.position()?, (320.0, 320.0));
        assert_eq!(actor.position()?, (80.0, 0.0));
        check_frame(&window, &game, (80.0, 0.0), "Score: 0")?;

        // Only the position after movement overlaps the player.
        actor.set_position(320.0, 298.0)?;
        assert!(!actor.collides_with(&player)?);
        game.tick()?;
        assert_eq!(actor.position()?, (480.0, -12.0));
        check_frame(&window, &game, (480.0, -12.0), "Score: 1")?;
        game.tick()?;
        assert_eq!(actor.position()?, (480.0, -9.0));
        check_frame(&window, &game, (480.0, -9.0), "Score: 1")?;

        actor.set_position(480.0, 372.0)?;
        game.tick()?;
        assert_eq!(actor.position()?, (0.0, -12.0));
        check_frame(&window, &game, (0.0, -12.0), "Score: 1")?;
        Ok(())
    }
}

#[allow(dead_code, reason = "exercise the lesson with a bounded managed host")]
mod hello {
    include!("../../../../examples/rust/hello.rs");

    pub fn verify() -> Result<(), Error> {
        let game = Game::windowed(800, 600, "Hello world")?;
        let actor = game.spawn(hello)?;
        game.spawn(move |p| async move {
            p.frame().await;
            assert_eq!(actor.draw_count()?, 1);
            p.quit()
        })?;
        game.run()
    }
}

#[allow(dead_code, reason = "exercise the lesson with a bounded managed host")]
mod moving_balls {
    include!("../../../../examples/rust/moving-balls.rs");

    pub fn verify() -> Result<(), Error> {
        let game = Game::windowed(WIDTH, HEIGHT, "Moving balls")?;
        let cyan = game.spawn(|p| ball(p, 90.0, 120.0, CYAN))?;
        let orange = game.spawn(|p| ball(p, 180.0, 240.0, ORANGE))?;
        game.spawn(move |p| async move {
            p.frame().await;
            assert_eq!(cyan.position()?, (RADIUS + 2.0, 90.0));
            assert_eq!(orange.position()?, (RADIUS + 4.0, 180.0));
            p.quit()
        })?;
        game.run()
    }
}

#[allow(dead_code, reason = "exercise the lesson with a bounded managed host")]
mod pixel_editor {
    include!("../examples/pixel-editor.rs");

    /// Press one key, let the editor read it, and return the saved top-left pixel.
    async fn save_after(p: &ProcessContext, key: Option<Key>) -> Result<Color, Error> {
        for key in key.into_iter().chain([Key::S]) {
            super::press(key);
            p.frame().await;
            p.frame().await;
        }
        let bytes = std::fs::read(FILE).unwrap();
        std::fs::remove_file(FILE).unwrap();
        Image::mutable_from_png(p.window()?, &bytes)?.get_pixel(0, 0)
    }

    pub fn verify() -> Result<(), Error> {
        let original = std::env::current_dir().unwrap();
        let folder = std::env::temp_dir().join(format!("malvado editor {}", std::process::id()));
        std::fs::create_dir(&folder).unwrap();
        std::env::set_current_dir(&folder).unwrap();
        let game = Game::windowed(320, 348, "Pixel editor")?;
        game.spawn(editor)?;
        let driver = game.spawn(|p| async move {
            p.frame().await;
            assert_eq!(save_after(&p, None).await?, CYAN);
            assert_eq!(save_after(&p, Some(Key::C)).await?, BLACK);
            assert_eq!(save_after(&p, Some(Key::U)).await?, CYAN);
            p.quit()
        })?;
        game.run()?;
        assert_eq!(
            driver.snapshot()?.reason,
            Some(malvado::EndReason::Returned)
        );
        std::env::set_current_dir(original).unwrap();
        std::fs::remove_dir(&folder).unwrap();
        Ok(())
    }
}

#[allow(dead_code, reason = "exercise the lesson with a test host")]
mod drawing_showcase {
    include!("../examples/drawing-showcase.rs");

    /// The C and Lua test reads the same list of pixels.
    const PIXELS: &str = include_str!("../../../../tests/drawing_showcase_pixels.inc");

    pub fn verify() -> Result<(), Error> {
        let window = super::Window::open(640, 450, "Showcase check")?;
        let mut game = Game::new()?;
        game.spawn(showcase)?;
        game.tick()?;
        let frame = window.frame(BLACK)?;
        frame.process_graphics(&game)?;
        for line in PIXELS.lines() {
            let values: Vec<i32> = line
                .split(|c: char| !c.is_ascii_digit())
                .filter_map(|word| word.parse().ok())
                .collect();
            let [x, y, r, g, b] = values[..] else {
                panic!("bad pixel line: {line}");
            };
            // SAFETY: a live main-thread frame; the helper keeps nothing.
            let found = unsafe { super::malvado_test_pixel(x, y, r, g, b) };
            assert_eq!(found, 1, "pixel {line}");
        }
        Ok(())
    }
}

#[allow(dead_code, reason = "exercise the game with scripted keys")]
mod vector_asteroids {
    include!("../examples/vector-asteroids.rs");

    pub fn verify() -> Result<(), Error> {
        // Processes read keys only in a game with a window.
        let mut game = Game::windowed(WIDTH as u32, HEIGHT as u32, "Asteroids check")?;
        let window = game.window()?;
        let score = spawn_game(&game)?;
        for tick in 1..=300 {
            if tick % 10 == 0 {
                super::press(Key::Space);
            }
            window.input_tick();
            game.tick()?;
            let frame = window.frame(BLACK)?;
            frame.process_graphics(&game)?;
        }
        // The ship stays still. It hits two rocks before a rock hits it.
        assert_eq!((score.points.get(), score.lost.get()), (2, true));
        Ok(())
    }
}

struct MarkDrop(Rc<Cell<bool>>);
impl Drop for MarkDrop {
    fn drop(&mut self) {
        self.0.set(true);
    }
}

fn exits_and_input() -> Result<(), Error> {
    let game = Game::windowed(160, 120, "Managed input")?;
    let dropped = Rc::new(Cell::new(false));
    let guard = MarkDrop(dropped.clone());
    let monitor = game.spawn(move |p| async move {
        let _guard = guard;
        assert!(!p.key_pressed(Key::Space));
        press(Key::Space);
        // Force the next render to have multiple logical ticks due.
        std::thread::sleep(Duration::from_millis(65));
        p.frame().await;
        assert!(p.key_pressed(Key::Space) && p.key_pressed(Key::Space));
        p.frame().await;
        assert!(!p.key_pressed(Key::Space));
        press(Key::Escape);
        for _ in 0..10 {
            p.frame().await;
            if p.key_pressed(Key::Escape) {
                panic!("the runner must consume its exit policy before polling processes");
            }
        }
        panic!("the runner did not observe Escape");
    })?;
    game.spawn(|p| async move {
        p.frame().await;
        assert!(p.key_pressed(Key::Space));
        Ok(())
    })?;
    game.run()?;
    assert!(dropped.get());
    assert_eq!(monitor.snapshot()?.reason, Some(EndReason::Killed));

    let mut game = Game::windowed(160, 120, "Finish")?;
    let audio = game.audio()?;
    assert!(Rc::ptr_eq(&audio, &game.audio()?));
    let service = Rc::downgrade(&audio);
    drop(audio);
    let finished = game.spawn(|p| async move {
        p.frame().await;
        Ok(())
    })?;
    game.run()?;
    assert_eq!(finished.snapshot()?.reason, Some(EndReason::Returned));
    assert!(service.upgrade().is_none());

    let game = Game::windowed(160, 120, "Process failure")?;
    let failure = game.spawn(|_| async { Err(Error::InvalidArgument) })?;
    assert_eq!(game.run(), Err(Error::Process));
    assert_eq!(failure.snapshot()?.reason, Some(EndReason::Error));
    drop(Window::open(160, 120, "Window lease released")?);
    Ok(())
}

fn managed_images() -> Result<(), Error> {
    let fixtures = concat!(env!("CARGO_MANIFEST_DIR"), "/../../../tests/fixtures");
    let output = std::env::temp_dir().join(format!("malvado managed {}.png", std::process::id()));
    let path = output.clone();
    let mut game = Game::windowed(160, 120, "Managed images")?;
    // This test runs before pixel readback, which normally pins the drivers.
    // SAFETY: the live graphics context is on this thread.
    #[cfg(target_os = "linux")]
    unsafe {
        malvado_test_pin_providers();
    }
    game.set_assets_dir(fixtures)?;
    let before = game.load_mutable_image(game.window()?, "red.png")?;
    let actor = game.spawn(move |p| async move {
        assert!(!p.load_image("red.png")?.is_mutable());
        assert_eq!(
            p.load_image("missing.png").err(),
            Some(Error::Platform("image load or creation failed"))
        );
        assert_eq!(
            p.load_mutable_image("missing.png").err(),
            Some(Error::NotFound)
        );
        let canvas = Image::create(p.window()?, 16, 16, BLUE)?;
        before.clear(GREEN)?;
        // Loads return independent pixels.
        canvas.blit(&p.load_mutable_image("red.png")?, Blit::default())?;
        p.current().draw_image_region(
            &canvas,
            Rectangle {
                x: 0,
                y: 0,
                width: 16,
                height: 16,
            },
            Transform::default(),
        )?;
        p.frame().await;
        canvas.save(&path)?;
        assert_eq!(canvas.get_pixel(0, 0)?, RED);
        assert_eq!(canvas.get_pixel(15, 15)?, BLUE);
        p.quit()
    })?;
    game.run()?;
    assert_eq!(actor.snapshot()?.reason, Some(EndReason::Returned));
    assert_eq!(&std::fs::read(&output).unwrap()[..4], b"\x89PNG");
    std::fs::remove_file(&output).unwrap();
    // The game and its images released the window.
    drop(Window::open(160, 120, "Window after managed images")?);

    let mut game = Game::new()?;
    assert_eq!(
        game.window().err(),
        Some(Error::Platform("no managed window"))
    );
    let actor = game.spawn(|p| async move {
        assert_eq!(p.window().err(), Some(Error::Platform("no managed window")));
        assert!(p.load_mutable_image("red.png").is_err());
        Ok(())
    })?;
    game.tick()?;
    assert_eq!(actor.snapshot()?.reason, Some(EndReason::Returned));

    // A frame guard kept over a tick blocks the managed runner.
    let game = Game::windowed(160, 120, "Kept frame")?;
    game.spawn(|p| async move {
        let window = p.window()?;
        let _frame = window.frame(BLACK)?;
        loop {
            p.frame().await;
        }
    })?;
    assert_eq!(game.run(), Err(Error::Busy));
    drop(Window::open(160, 120, "Window after kept frame")?);
    Ok(())
}

fn main() -> Result<(), Error> {
    managed_images()?;
    exits_and_input()?;
    catch::verify()?;
    hello::verify()?;
    moving_balls::verify()?;
    pixel_editor::verify()?;
    drawing_showcase::verify()?;
    vector_asteroids::verify()
}
