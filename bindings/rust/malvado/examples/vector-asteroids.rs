// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{collision::Shape, graphic::TextAlignment, math, prelude::*};
use std::{cell::Cell, rc::Rc};

const WIDTH: f64 = 640.0;
const HEIGHT: f64 = 480.0;
const ROCK: u64 = 1; // Process type for collisions.
const ROCK_RADIUS: f64 = 40.0;
const ROCK_SHAPE: [f64; 8] = [1.0, 0.75, 1.0, 0.85, 0.7, 1.0, 0.8, 0.95]; // In rock radii.

#[derive(Default)]
struct Score {
    points: Cell<u32>,
    rocks: Cell<u32>,
    lost: Cell<bool>,
}

/// Get the world position of a corner. It turns and scales with the process.
fn corner(p: &ProcessContext, angle: f64, distance: f64) -> Result<(i32, i32), Error> {
    let (x, y) = p.position()?;
    let (dx, dy) = math::displacement(p.angle()? + angle, distance * p.scale()?)?;
    Ok(((x + dx + 0.5).floor() as i32, (y + dy + 0.5).floor() as i32))
}

fn stay_on_screen(p: &ProcessContext) -> Result<(), Error> {
    let (x, y) = p.position()?;
    p.set_position(math::wrap(x, 0.0, WIDTH)?, math::wrap(y, 0.0, HEIGHT)?)
}

fn place(p: &ProcessContext, at: (f64, f64), angle: f64, radius: f64) -> Result<(), Error> {
    p.set_position(at.0, at.1)?;
    p.set_angle(angle)?;
    p.current().bind_collider(Some(Shape::circle(radius)?))
}

/// An independent rock lives after the process that creates it ends.
fn rock_options() -> SpawnOptions {
    SpawnOptions {
        type_id: ROCK,
        attached: false,
        ..Default::default()
    }
}

async fn rock(p: ProcessContext, at: (f64, f64), direction: f64, size: f64) -> Result<(), Error> {
    p.set_scale(size)?;
    place(&p, at, direction, ROCK_RADIUS)?;
    loop {
        p.advance_at(1.5, direction)?;
        stay_on_screen(&p)?;
        p.turn(1.0)?;

        let mut points = [(0, 0); ROCK_SHAPE.len()];
        for (i, distance) in ROCK_SHAPE.iter().enumerate() {
            points[i] = corner(&p, (i + 1) as f64 * 45.0, distance * ROCK_RADIUS)?;
        }
        p.draw_polygon(&points, Style::Stroke(2.0), WHITE)?;
        p.frame().await;
    }
}

async fn shot(
    p: ProcessContext,
    at: (f64, f64),
    angle: f64,
    score: Rc<Score>,
) -> Result<(), Error> {
    place(&p, at, angle, 3.0)?;
    for _ in 0..60 {
        p.advance(8.0)?;
        stay_on_screen(&p)?;

        if let Some(target) = p.first_collision(ROCK)? {
            score.rocks.set(score.rocks.get() - 1);
            if target.scale()? == 1.0 {
                let (at, angle) = (target.position()?, target.angle()?);
                for side in [-40.0, 40.0] {
                    p.spawn_with(rock_options(), move |p| rock(p, at, angle + side, 0.5))?;
                    score.rocks.set(score.rocks.get() + 1);
                }
            }
            target.kill()?;
            score.points.set(score.points.get() + 1);
            return Ok(());
        }

        let (x, y) = p.position()?;
        p.draw_circle((x as i32, y as i32), 3, true, ORANGE)?;
        p.frame().await;
    }
    Ok(())
}

async fn ship(p: ProcessContext, score: Rc<Score>) -> Result<(), Error> {
    place(&p, (WIDTH / 2.0, HEIGHT / 2.0), -90.0, 12.0)?;
    while p.first_collision(ROCK)?.is_none() {
        if p.key_down(Key::Left) {
            p.turn(-4.0)?;
        }
        if p.key_down(Key::Right) {
            p.turn(4.0)?;
        }
        if p.key_down(Key::Up) {
            p.advance(3.0)?;
            stay_on_screen(&p)?;
            let flame = [
                corner(&p, 150.0, 14.0)?,
                corner(&p, 180.0, 28.0)?,
                corner(&p, 210.0, 14.0)?,
            ];
            p.draw_polyline(&flame, false, 3.0, ORANGE)?;
        }
        if p.key_pressed(Key::Space) {
            let (at, angle, score) = (p.position()?, p.angle()?, score.clone());
            p.spawn(move |p| shot(p, at, angle, score))?;
        }

        // The corner at the back is inside the outline, so the polygon is concave.
        let hull = [
            corner(&p, 0.0, 18.0)?,
            corner(&p, 140.0, 18.0)?,
            corner(&p, 180.0, 8.0)?,
            corner(&p, 220.0, 18.0)?,
        ];
        p.draw_polygon(&hull, Style::Fill, CYAN)?;
        p.frame().await;
    }
    score.lost.set(true);
    Ok(())
}

async fn show_score(p: ProcessContext, score: Rc<Score>) -> Result<(), Error> {
    loop {
        p.draw_text(
            &format!("Score: {}", score.points.get()),
            (20, 20),
            20,
            WHITE,
        )?;
        let message = if score.rocks.get() == 0 {
            "You win!"
        } else if score.lost.get() {
            "Game over"
        } else {
            ""
        };
        p.draw_text_aligned(message, (320, 220), 40, WHITE, TextAlignment::Center)?;
        p.frame().await;
    }
}

fn spawn_game(game: &Game) -> Result<Rc<Score>, Error> {
    let score = Rc::new(Score::default());
    score.rocks.set(4);
    let (shown, ship_score) = (score.clone(), score.clone());
    game.spawn(move |p| show_score(p, shown))?;
    game.spawn(move |p| ship(p, ship_score))?;
    for i in 0..4 {
        let at = (
            80.0 + f64::from(i) * 160.0,
            if i % 2 == 0 { 80.0 } else { 400.0 },
        );
        let angle = 35.0 + f64::from(i) * 90.0;
        game.spawn_with(rock_options(), move |p| rock(p, at, angle, 1.0))?;
    }
    Ok(score)
}

fn main() -> Result<(), Error> {
    let game = Game::windowed(WIDTH as u32, HEIGHT as u32, "Vector asteroids")?;
    spawn_game(&game)?;
    game.run()
}
