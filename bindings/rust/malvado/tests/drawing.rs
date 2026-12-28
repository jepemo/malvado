// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    Error,
    drawing::Rectangle,
    graphic::Style,
    window::{Color, Window},
};
unsafe extern "C" {
    fn malvado_test_pixel(x: i32, y: i32, r: i32, g: i32, b: i32) -> i32;
}
fn pixel(x: i32, y: i32, color: Color) {
    // SAFETY: tests call only during a live main-thread frame; helper retains nothing.
    assert_eq!(
        unsafe { malvado_test_pixel(x, y, color.r.into(), color.g.into(), color.b.into()) },
        1,
        "pixel at {x},{y}"
    );
}
fn main() {
    let window = Window::open(160, 120, "Rust drawing").unwrap();
    {
        let mut state = malvado::drawing::DrawState::new().unwrap();
        state.set_background((10, 20, 30));
        state.set_color(Color {
            r: 255,
            g: 0,
            b: 0,
            a: 128,
        });
        let copy = state;
        let frame = window.frame(state.background()).unwrap();
        frame
            .rectangle(
                Rectangle {
                    x: 10,
                    y: 10,
                    width: 20,
                    height: 20,
                },
                true,
                state.color(),
            )
            .unwrap();
        pixel(
            15,
            15,
            Color {
                r: 132,
                g: 10,
                b: 15,
                a: 255,
            },
        );
        state.set_color(Color {
            r: 0,
            g: 0,
            b: 255,
            a: 255,
        });
        state.set_background((40, 50, 60));
        pixel(
            15,
            15,
            Color {
                r: 132,
                g: 10,
                b: 15,
                a: 255,
            },
        );
        pixel(5, 5, copy.background());
        assert_eq!(copy.color().a, 128);
        drop(frame);
        let _frame = window.frame(state.background()).unwrap();
        pixel(5, 5, state.background());
    }
    let black = Color {
        r: 0,
        g: 0,
        b: 0,
        a: 255,
    };
    let red = Color {
        r: 255,
        g: 0,
        b: 0,
        a: 255,
    };
    let green = Color {
        r: 0,
        g: 255,
        b: 0,
        a: 255,
    };
    let blue = Color {
        r: 0,
        g: 0,
        b: 255,
        a: 255,
    };
    let area = Rectangle {
        x: 10,
        y: 10,
        width: 20,
        height: 20,
    };
    assert!(window.text_width("Hello", 20).unwrap() > 0);
    assert_eq!(window.text_width("", 20).unwrap(), 0);
    assert_eq!(
        window.text_width("bad\0text", 20),
        Err(Error::InvalidArgument)
    );
    let frame = window.frame(black).unwrap();
    assert!(
        frame
            .rectangle(Rectangle { width: 0, ..area }, true, red)
            .is_err()
    );
    assert!(frame.circle((i32::MAX, 0), 1, true, red).is_err());
    assert!(frame.filled_circle((f32::NAN, 0.0), 1.0, red).is_err());
    assert!(
        frame
            .transformed_rectangle((0.0, 0.0), (0.0, 1.0), (0.0, 0.0), 0.0, red)
            .is_err()
    );
    assert!(frame.text("bad\0text", (0, 0), 20, red).is_err());
    assert!(frame.text("Hello", (0, 0), 0, red).is_err());
    assert!(
        frame
            .with_clip(Rectangle { x: -1, ..area }, |_| Ok(()))
            .is_err()
    );
    frame
        .with_clip(area, |frame| {
            assert!(frame.with_clip(area, |_| Ok(())).is_err());
            frame.with_scroll((5.0, 5.0), |frame| {
                assert!(frame.with_clip(area, |_| Ok(())).is_err());
                assert!(frame.with_scroll((0.0, 0.0), |_| Ok(())).is_err());
                frame.rectangle(
                    Rectangle {
                        x: 0,
                        y: 0,
                        width: 100,
                        height: 100,
                    },
                    true,
                    red,
                )
            })
        })
        .unwrap();
    pixel(15, 15, red);
    pixel(5, 15, black);
    frame.circle((50, 20), 8, true, green).unwrap();
    frame.circle((50, 20), 10, false, green).unwrap();
    frame
        .transformed_rectangle((70.0, 20.0), (10.0, 10.0), (5.0, 5.0), 45.0, blue)
        .unwrap();
    frame.filled_circle((90.0, 20.0), 8.0, green).unwrap();
    pixel(50, 20, green);
    pixel(70, 20, blue);
    pixel(90, 20, green);
    let unwind = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let _: Result<(), Error> = frame.with_clip(area, |frame| {
            frame.with_scroll((5.0, 5.0), |_| panic!("scope cleanup"))
        });
    }));
    assert!(unwind.is_err());
    assert_eq!(
        frame.with_clip(area, |_| Err::<(), _>(Error::Process)),
        Err(Error::Process)
    );
    frame.with_scroll((0.0, 0.0), |_| Ok(())).unwrap();
    frame
        .rectangle(
            Rectangle {
                x: 110,
                y: 50,
                width: 10,
                height: 10,
            },
            true,
            blue,
        )
        .unwrap();
    pixel(115, 55, blue);
    frame.text("Hello", (5, 80), 20, green).unwrap();
    drop(frame);
    drop(window.frame(black).unwrap());

    // Vector shapes. One see-through command has one layer, also at a crossing.
    let frame = window.frame(black).unwrap();
    let see_through = Color { a: 128, ..red };
    let half = Color { r: 128, ..black };
    let crossing = [(10, 10), (40, 40), (40, 10), (10, 40)];
    frame.polyline(&crossing, false, 6.0, see_through).unwrap();
    pixel(25, 25, half);
    pixel(40, 25, half);
    let outline = Style::Stroke(3.0);
    frame.point((3, 3), blue).unwrap();
    frame.line((50, 5), (80, 5), 3.0, green).unwrap();
    let area = Rectangle { x: 50, ..area };
    frame.rect(area, 6.0, Style::Fill, blue).unwrap();
    frame.circle_styled((90, 20), 10, outline, green).unwrap();
    frame
        .triangle([(110, 10), (110, 30), (130, 30)], Style::Fill, red)
        .unwrap();
    frame
        .ellipse((25, 60), (15, 5), 90.0, Style::Fill, green)
        .unwrap();
    let notched = [(50, 50), (80, 50), (80, 70), (65, 55), (50, 70)];
    frame.polygon(&notched, Style::Fill, red).unwrap();
    frame.arc((100, 60), 10, (0.0, 90.0), 3.0, blue).unwrap();
    frame
        .sector((130, 60), 12, (0.0, -90.0), Style::Fill, green)
        .unwrap();
    frame
        .bezier(&[(10, 90), (60, 90), (110, 90)], 5.0, blue)
        .unwrap();
    for (x, y, color) in [
        (3, 3, blue),
        (65, 5, green),
        (60, 20, blue),
        (50, 10, black),
        (100, 20, green),
        (90, 20, black),
        (113, 27, red),
        (25, 72, green),
        (37, 60, black),
        (52, 55, red),
        (65, 65, black),
        (107, 67, blue),
        (107, 53, black),
        (135, 55, green),
        (135, 65, black),
        (60, 90, blue),
    ] {
        pixel(x, y, color);
    }
    let bow_tie = frame.polygon(&crossing, Style::Fill, red);
    assert_eq!(bow_tie, Err(Error::InvalidArgument));
    let many = [(0, 0); 257];
    assert!(frame.polyline(&many, false, 1.0, red).is_err());
    drop(frame);

    // World debug overlay: an explicit frame call borrows a caller-owned
    // world and draws its obstacle outlines only while the layer is enabled.
    let game = malvado::Game::new().unwrap();
    let mut world = malvado::collision::World::new().unwrap();
    world
        .add_rect(malvado::collision::Rect {
            x: 30.0,
            y: 50.0,
            width: 10.0,
            height: 6.0,
        })
        .unwrap();
    let walker = game
        .spawn(|process| async move {
            loop {
                process.frame().await;
            }
        })
        .unwrap();
    let orange = Color {
        r: 255,
        g: 161,
        b: 0,
        a: 255,
    };
    let frame = window.frame(black).unwrap();
    assert!(!frame.debug_world(&game, &world, None).unwrap());
    game.set_debug(malvado::DebugPatch {
        world: Some(true),
        ..Default::default()
    })
    .unwrap();
    assert!(frame.debug_world(&game, &world, None).unwrap());
    assert!(frame.debug_world(&game, &world, Some(&walker)).unwrap());
    pixel(30, 50, orange);
    pixel(35, 53, black);
    game.set_debug(malvado::DebugPatch {
        world: Some(false),
        ..Default::default()
    })
    .unwrap();
    assert!(!frame.debug_world(&game, &world, Some(&walker)).unwrap());
    drop(frame);
    drop(window.frame(black).unwrap());
    drop(walker);
    drop(world);
    drop(game);
}
