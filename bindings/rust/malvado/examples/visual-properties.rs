// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    Error, Game, ProcessContext, Signal,
    graphic::Color,
    image::Image,
    window::{Color as WindowColor, Window},
};
use std::{path::Path, rc::Rc};

fn actor(p: ProcessContext) -> impl std::future::Future<Output = Result<(), Error>> {
    async move {
        p.set_position(55.0, 90.0)?;
        loop {
            p.frame().await;
        }
    }
}

fn controller(
    p: ProcessContext,
    actor: malvado::Handle,
) -> impl std::future::Future<Output = Result<(), Error>> {
    async move {
        p.frame().await;
        p.signal(&actor, Signal::Freeze)?;
        actor.set_alpha(0.25)?;
        loop {
            p.frame().await;
        }
    }
}

fn main() -> Result<(), Error> {
    let mut game = Game::new()?;
    let window = Rc::new(Window::open(320, 180, "Process visual properties")?);
    let image = Image::load(
        window.clone(),
        Path::new(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../../../examples/features/image/assets/tile.png"
        )),
    )?;
    let sprite = image.sprite((image.size().0 as f64 / 2.0, image.size().1 as f64 / 2.0))?;

    let plain = game.spawn(actor)?;
    plain.set_sprite(&sprite)?;
    let styled = game.spawn(|p| async move {
        p.set_position(160.0, 90.0)?;
        loop {
            p.frame().await;
        }
    })?;
    styled.set_sprite(&sprite)?;
    styled.set_alpha(0.65)?;
    styled.set_tint(Color {
        r: 255,
        g: 180,
        b: 120,
        a: 255,
    })?;
    styled.set_blend(malvado::Blend::Add)?;
    let multiply = game.spawn(|p| async move {
        p.set_position(265.0, 90.0)?;
        loop {
            p.frame().await;
        }
    })?;
    multiply.set_sprite(&sprite)?;
    multiply.set_blend(malvado::Blend::Multiply)?;
    game.spawn(move |p| controller(p, styled))?;

    while !window.should_close() {
        window.input_tick();
        game.tick()?;
        let frame = window.frame(WindowColor {
            r: 40,
            g: 80,
            b: 120,
            a: 255,
        })?;
        frame.process_graphics(&game)?;
    }
    Ok(())
}
