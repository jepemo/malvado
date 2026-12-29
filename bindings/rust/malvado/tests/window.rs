// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Bounded owner-thread executable; requires a real or virtual display.
use malvado::{
    Error,
    window::{Color, GameResolution, ScaleMode, Window},
};
fn main() {
    std::thread::spawn(|| {
        assert!(matches!(
            Window::open(160, 120, "wrong thread"),
            Err(Error::Platform(_))
        ));
    })
    .join()
    .unwrap();
    assert!(matches!(
        Window::open(0, 120, "invalid"),
        Err(Error::InvalidArgument)
    ));
    assert!(matches!(
        Window::open_with_game_resolution(
            160,
            120,
            "invalid game resolution",
            malvado::window::WindowMode::Windowed,
            Some(GameResolution {
                width: 4097,
                height: 1,
                scale_mode: ScaleMode::Integer,
            }),
        ),
        Err(Error::InvalidArgument)
    ));
    assert!(matches!(
        Window::open(160, 120, "bad\0title"),
        Err(Error::InvalidArgument)
    ));
    let virtual_window = Window::open_with_game_resolution(
        160,
        120,
        "Malvado Rust virtual window",
        malvado::window::WindowMode::Windowed,
        Some(GameResolution {
            width: 80,
            height: 60,
            scale_mode: ScaleMode::Integer,
        }),
    )
    .unwrap();
    assert_eq!(virtual_window.game_size(), (80, 60));
    assert_eq!(
        virtual_window.window_to_game(80.0, 60.0),
        Some((40.0, 30.0))
    );
    if let Some((x, y)) = virtual_window.mouse_game_position() {
        assert!(x.is_finite() && y.is_finite());
        assert!((0.0..80.0).contains(&x) && (0.0..60.0).contains(&y));
    }
    drop(virtual_window);
    let fixed = Window::open_resizable(160, 120, "Fixed-size Rust window", false).unwrap();
    drop(fixed);
    let fixed_virtual = Window::open_with_game_resolution_resizable(
        160,
        120,
        "Fixed virtual Rust window",
        malvado::window::WindowMode::Windowed,
        Some(GameResolution {
            width: 80,
            height: 60,
            scale_mode: ScaleMode::Integer,
        }),
        false,
    )
    .unwrap();
    drop(fixed_virtual);
    for _ in 0..2 {
        let window = Window::open(160, 120, "Malvado Rust window").unwrap();
        assert_eq!(window.size(), (160, 120));
        window.set_title("Malvado Rust window renamed").unwrap();
        assert_eq!(window.set_title("bad\0title"), Err(Error::InvalidArgument));
        assert_eq!(window.set_size(-1, 140), Err(Error::InvalidArgument));
        assert_eq!(window.set_size(200, 0), Err(Error::InvalidArgument));
        assert!(matches!(Window::open(160, 120, "other"), Err(Error::Busy)));
        assert!(!window.should_close());
        let frame = window
            .frame(Color {
                r: 10,
                g: 20,
                b: 30,
                a: 255,
            })
            .unwrap();
        assert!(matches!(window.frame(Color::default()), Err(Error::Busy)));
        assert_eq!(window.set_size(200, 140), Err(Error::Busy));
        drop(frame);
        assert_eq!(window.size(), (160, 120));
        window.set_size(200, 140).unwrap();
        assert_eq!(window.size(), (200, 140));
        drop(window.frame(Color::default()).unwrap());
        window.set_size(200, 140).unwrap();
        window.set_size(180, 130).unwrap();
        assert_eq!(window.size(), (180, 130));
        let unwound = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
            let _frame = window.frame(Color::default()).unwrap();
            panic!("verify frame cleanup during unwind");
        }));
        assert!(unwound.is_err());
        drop(window.frame(Color::default()).unwrap());
        // Forget is safe: owner cleanup must finish the active native frame.
        std::mem::forget(window.frame(Color::default()).unwrap());
        assert_eq!(window.set_size(160, 120), Err(Error::Busy));
    }
    let managed = malvado::Game::windowed_with_options(
        160,
        120,
        "Fixed managed Rust window",
        malvado::GameOptions {
            resizable: Some(false),
            ..Default::default()
        },
    )
    .unwrap();
    drop(managed);
}
