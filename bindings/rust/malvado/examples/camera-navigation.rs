// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    camera::{CameraHandle, Selection},
    graphic::Graphic,
    prelude::*,
};
use std::{cell::Cell, rc::Rc};

async fn idle(p: ProcessContext) -> Result<(), Error> {
    loop {
        p.frame().await;
    }
}

async fn marker_process(p: ProcessContext, marker: Rc<Cell<(f64, f64)>>) -> Result<(), Error> {
    loop {
        let (x, y) = marker.get();
        p.set_position(x, y)?;
        p.frame().await;
    }
}

async fn hud(
    p: ProcessContext,
    camera: CameraHandle,
    marker: Rc<Cell<(f64, f64)>>,
) -> Result<(), Error> {
    p.current().set_camera(Selection::Screen)?;
    loop {
        let (x, y) = marker.get();
        p.draw_text("Arrows: pan  Z/X: zoom  Click: select", (8, 8), 10, WHITE)?;
        p.draw_text(
            &format!("Marker: {x:.0}, {y:.0}  Zoom: {:.2}", camera.zoom()?),
            (8, 22),
            10,
            WHITE,
        )?;
        p.frame().await;
    }
}

async fn grid_process(p: ProcessContext) -> Result<(), Error> {
    let grid = Color::rgb(45, 55, 70);
    loop {
        for x in (-200..=400).step_by(20) {
            p.draw_line((x, -200), (x, 300), 1.0, grid)?;
        }
        for y in (-200..=300).step_by(20) {
            p.draw_line((-200, y), (400, y), 1.0, grid)?;
        }
        p.frame().await;
    }
}

async fn navigate(
    p: ProcessContext,
    camera: CameraHandle,
    marker: Rc<Cell<(f64, f64)>>,
) -> Result<(), Error> {
    loop {
        let dx = if p.key_down(Key::Right) { 2.0 } else { 0.0 }
            - if p.key_down(Key::Left) { 2.0 } else { 0.0 };
        let dy = if p.key_down(Key::Down) { 2.0 } else { 0.0 }
            - if p.key_down(Key::Up) { 2.0 } else { 0.0 };
        if dx != 0.0 || dy != 0.0 {
            camera.move_by(dx, dy)?;
        }
        if p.key_pressed(Key::Z) {
            camera.set_zoom((camera.zoom()? / 2.0).max(1.0 / 16.0))?;
        }
        if p.key_pressed(Key::X) {
            camera.set_zoom((camera.zoom()? * 2.0).min(16.0))?;
        }
        if p.mouse_pressed(MouseButton::Left)
            && let Some(screen) = p.window()?.mouse_game_position()
        {
            let (x, y) = camera.to_world(screen)?;
            marker.set((
                (x / 10.0 + 0.5).floor() * 10.0,
                (y / 10.0 + 0.5).floor() * 10.0,
            ));
        }
        p.frame().await;
    }
}

fn main() -> Result<(), Error> {
    let game = Game::windowed(320, 200, "Camera navigation")?;
    let camera = game.main_camera()?;
    let marker = Rc::new(Cell::new((80.0, 60.0)));
    game.spawn(grid_process)?;
    let sprite = game.spawn(idle)?;
    sprite.set_position(80.0, 60.0)?;
    sprite.set_graphic(Graphic {
        geometry: malvado::graphic::Geometry::rectangle(
            16.0,
            16.0,
            malvado::graphic::Pivot::Center,
        )?,
        color: CYAN,
    })?;
    let marker_handle = game.spawn({
        let marker = marker.clone();
        move |p| marker_process(p, marker)
    })?;
    marker_handle.set_graphic(Graphic {
        geometry: malvado::graphic::Geometry::rectangle(8.0, 8.0, malvado::graphic::Pivot::Center)?,
        color: Color::rgb(255, 255, 0),
    })?;
    game.spawn({
        let camera = camera.clone();
        let marker = marker.clone();
        move |p| hud(p, camera, marker)
    })?;
    game.spawn(move |p| navigate(p, camera, marker))?;
    game.run()
}
