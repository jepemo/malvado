// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    Error, Game, SpawnOptions,
    graphic::{Color, Style, TextAlignment},
};
use std::{
    cell::{Cell, RefCell},
    future::poll_fn,
    rc::Rc,
    task::{Poll, Waker},
};
const WHITE: Color = Color {
    r: 255,
    g: 255,
    b: 255,
    a: 255,
};

#[test]
fn copied_commands_validate_and_clear_only_on_actual_low_cadence_activation() {
    let mut game = Game::new().unwrap();
    let activations = Rc::new(Cell::new(0));
    let observed = activations.clone();
    let actor = game
        .spawn_with(
            SpawnOptions {
                fps: Some(5),
                ..Default::default()
            },
            move |p| async move {
                loop {
                    let actor = p.current();
                    assert_eq!(actor.draw_count()?, 0);
                    actor.draw_box((0, 0), (4, 4), true, WHITE)?;
                    actor.draw_circle((10, 10), 2, false, WHITE)?;
                    p.draw_text_aligned("", (0, 0), 20, WHITE, TextAlignment::Right)?;
                    observed.set(observed.get() + 1);
                    p.frame().await;
                }
            },
        )
        .unwrap();
    actor
        .draw_text("before activation", (0, 0), 20, WHITE)
        .unwrap();
    assert_eq!(actor.draw_count().unwrap(), 1);
    game.tick().unwrap();
    assert_eq!(activations.get(), 1);
    assert_eq!(actor.draw_count().unwrap(), 3);
    actor
        .draw_text(&String::from("copied"), (0, 0), -1, WHITE)
        .unwrap();
    for invalid in [
        actor.draw_box((i32::MAX, 0), (1, 1), true, WHITE),
        actor.draw_box((0, 0), (0, 1), true, WHITE),
        actor.draw_circle((i32::MIN, 0), 1, true, WHITE),
        actor.draw_text_aligned("bad\0text", (0, 0), 20, WHITE, TextAlignment::Center),
    ] {
        assert_eq!(invalid, Err(Error::InvalidArgument));
    }
    for _ in 0..11 {
        game.tick().unwrap();
        assert_eq!(actor.draw_count().unwrap(), 4);
    }
    game.tick().unwrap();
    assert_eq!(activations.get(), 2);
    assert_eq!(actor.draw_count().unwrap(), 3);
    actor.clear_draw_commands().unwrap();
    actor.clear_draw_commands().unwrap();
    assert_eq!(actor.draw_count().unwrap(), 0);
    actor.kill().unwrap();
    assert_eq!(actor.draw_count(), Err(Error::NotFound));
    assert_eq!(
        actor.draw_box((0, 0), (1, 1), true, WHITE),
        Err(Error::NotFound)
    );
}

#[test]
fn vector_commands_copy_their_points_and_reject_bad_values() {
    let game = Game::new().unwrap();
    let actor = game.spawn(|_| async { Ok(()) }).unwrap();
    let outline = Style::Stroke(2.5);
    {
        let points = vec![(0, 0), (9, 0), (9, 9), (4, 2)];
        actor.draw_polygon(&points, Style::Fill, WHITE).unwrap();
        actor.draw_polygon(&points, outline, WHITE).unwrap();
        actor.draw_polyline(&points, true, 3.0, WHITE).unwrap();
        actor.draw_bezier(&points, 2.0, WHITE).unwrap();
        actor.draw_bezier(&points[..3], 1.0, WHITE).unwrap();
    }
    actor.draw_point((i32::MIN, 0), WHITE).unwrap();
    actor.draw_line((0, 0), (9, 9), 1.0, WHITE).unwrap();
    actor
        .draw_rect((0, 0), (9, 9), 3.0, outline, WHITE)
        .unwrap();
    actor.draw_circle_styled((9, 9), 5, outline, WHITE).unwrap();
    let corners = [(0, 0), (9, 0), (0, 9)];
    actor.draw_triangle(corners, Style::Fill, WHITE).unwrap();
    actor
        .draw_ellipse((9, 9), (5, 3), 30.0, outline, WHITE)
        .unwrap();
    actor.draw_arc((9, 9), 5, (0.0, -90.0), 2.0, WHITE).unwrap();
    actor
        .draw_sector((9, 9), 5, (0.0, 90.0), Style::Fill, WHITE)
        .unwrap();
    assert_eq!(actor.draw_count().unwrap(), 13);
    // A zero sweep is valid and draws nothing.
    actor.draw_arc((9, 9), 5, (0.0, 0.0), 2.0, WHITE).unwrap();

    let many: Vec<_> = (0..257).map(|i| (i, i * i)).collect();
    actor
        .draw_polyline(&many[..256], false, 1.0, WHITE)
        .unwrap();
    let bow_tie = [(0, 0), (9, 9), (9, 0), (0, 9)];
    for invalid in [
        actor.draw_polygon(&many, Style::Fill, WHITE),
        actor.draw_polyline(&many, false, 1.0, WHITE),
        actor.draw_bezier(&many, 1.0, WHITE),
        actor.draw_polygon(&bow_tie, Style::Fill, WHITE),
        actor.draw_polyline(&[], false, 1.0, WHITE),
        actor.draw_bezier(&bow_tie[..2], 1.0, WHITE),
        actor.draw_line((0, 0), (9, 9), f64::NAN, WHITE),
        actor.draw_rect((0, 0), (9, 9), -1.0, Style::Fill, WHITE),
        actor.draw_circle_styled((9, 9), 5, Style::Stroke(0.0), WHITE),
        actor.draw_triangle([(0, 0), (5, 5), (9, 9)], outline, WHITE),
        actor.draw_ellipse((9, 9), (5, 0), 0.0, Style::Fill, WHITE),
        actor.draw_sector((9, 9), 5, (0.0, 361.0), Style::Fill, WHITE),
    ] {
        assert_eq!(invalid, Err(Error::InvalidArgument));
    }
    assert_eq!(actor.draw_count().unwrap(), 14);
}

#[test]
fn pending_without_wake_keeps_commands_until_the_next_real_poll() {
    let mut game = Game::new().unwrap();
    let saved = Rc::new(RefCell::new(None::<Waker>));
    let output = saved.clone();
    let actor = game
        .spawn(move |p| async move {
            let actor = p.current();
            let mut first = true;
            poll_fn(move |cx| {
                assert_eq!(actor.draw_count().unwrap(), 0);
                if first {
                    first = false;
                    actor.draw_box((1, 1), (2, 2), true, WHITE).unwrap();
                    *output.borrow_mut() = Some(cx.waker().clone());
                    Poll::Pending
                } else {
                    Poll::Ready(Ok(()))
                }
            })
            .await
        })
        .unwrap();
    game.tick().unwrap();
    actor.draw_text("retained", (0, 0), 20, WHITE).unwrap();
    for _ in 0..5 {
        game.tick().unwrap();
        assert_eq!(actor.draw_count().unwrap(), 2);
    }
    saved.borrow().as_ref().unwrap().wake_by_ref();
    game.tick().unwrap();
    assert_eq!(actor.draw_count(), Err(Error::NotFound));
}
