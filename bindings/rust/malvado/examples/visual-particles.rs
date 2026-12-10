// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    Error, Game, ProcessContext,
    atlas::SpriteImage,
    image::Image,
    window::{Color, Window},
};
use std::{path::Path, rc::Rc};

async fn particle(
    p: ProcessContext,
    sprite: SpriteImage,
    x: f64,
    y: f64,
    vx: f64,
    vy: f64,
) -> Result<(), Error> {
    p.current().set_sprite(&sprite)?;
    p.set_position(x, y)?;
    let mut age = 0.0;
    while age < 1.4 {
        age += p.delta();
        p.set_position(p.x()? + vx * p.delta(), p.y()? + vy * p.delta())?;
        p.set_alpha((1.0 - age / 1.4).max(0.0))?;
        p.frame().await;
    }
    Ok(())
}

async fn emitter(p: ProcessContext, sprite: SpriteImage) -> Result<(), Error> {
    let mut phase = 0.0;
    let mut index: u32 = 0;
    loop {
        phase += p.delta();
        if phase >= 0.2 {
            phase -= 0.2;
            index += 1;
            let angle = f64::from(index) * 2.399;
            let velocity = 55.0;
            let particle_sprite = sprite.clone();
            p.spawn(move |particle_context| async move {
                particle(
                    particle_context,
                    particle_sprite,
                    160.0,
                    90.0,
                    angle.cos() * velocity,
                    angle.sin() * velocity,
                )
                .await
            })?;
        }
        p.frame().await;
    }
}

fn main() -> Result<(), Error> {
    let mut game = Game::new()?;
    let window = Rc::new(Window::open(320, 180, "Process particles")?);
    let image = Image::load(
        window.clone(),
        Path::new("examples/features/image/assets/tile.png"),
    )?;
    let size = image.size();
    let sprite = image.sprite((size.0 as f64 / 2.0, size.1 as f64 / 2.0))?;
    game.spawn(move |p| emitter(p, sprite))?;

    while !window.should_close() {
        window.input_tick();
        game.tick()?;
        let frame = window.frame(Color {
            r: 0,
            g: 0,
            b: 0,
            a: 255,
        })?;
        frame.process_graphics(&game)?;
    }
    Ok(())
}
