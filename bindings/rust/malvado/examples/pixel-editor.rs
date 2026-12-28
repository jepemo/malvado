// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    drawing::Rectangle,
    image::{Blit, BlitMode, Image, Transform},
    prelude::*,
};

const SIZE: i32 = 32; // Canvas width and height in pixels.
const SCALE: i32 = 10; // Screen pixels for each canvas pixel.
const TILE: i32 = 8; // Width and height of the stamp.
const FILE: &str = "pixel-editor.png";
const HELP: &str = "C clear  U undo  X copy  Space stamp  S save";

// Build all pixels in one buffer. This is faster than many set_pixel calls.
fn checkerboard(p: &ProcessContext) -> Result<Image, Error> {
    let mut pixels = Vec::new();
    for y in 0..TILE {
        for x in 0..TILE {
            let shade = if (x + y) % 2 == 0 { 0 } else { 255 };
            pixels.extend([shade, 255, 255, 255]);
        }
    }
    let image = Image::create(p.window()?, TILE, TILE, TRANSPARENT)?;
    image.set_pixels(&pixels, None)?;
    Ok(image)
}

async fn editor(p: ProcessContext) -> Result<(), Error> {
    let canvas = Image::create(p.window()?, SIZE, SIZE, BLACK)?;
    let mut stamp = checkerboard(&p)?;
    let mut backup = canvas.deep_copy()?; // clone would share the pixels.
    let mut status = HELP.to_string();
    canvas.blit(&stamp, Blit::default())?;

    loop {
        let (mouse_x, mouse_y) = p.mouse_position();
        let (x, y) = (mouse_x.div_euclid(SCALE), mouse_y.div_euclid(SCALE));
        let inside = (0..SIZE).contains(&x) && (0..SIZE).contains(&y);

        if inside && p.mouse_down(MouseButton::Left) {
            canvas.set_pixel(x, y, ORANGE)?;
        }
        if p.key_pressed(Key::C) {
            backup = canvas.deep_copy()?;
            canvas.clear(BLACK)?;
        }
        if p.key_pressed(Key::U) {
            let replace = Blit {
                mode: BlitMode::Replace,
                ..Default::default()
            };
            canvas.blit(&backup, replace)?;
        }
        // A crop region must fit in the image. A blit clips at the edges.
        if inside && x + TILE <= SIZE && y + TILE <= SIZE && p.key_pressed(Key::X) {
            stamp = canvas.crop(Rectangle {
                x,
                y,
                width: TILE,
                height: TILE,
            })?;
        }
        if inside && p.key_pressed(Key::Space) {
            let at_pointer = Blit {
                position: (x, y),
                ..Default::default()
            };
            canvas.blit(&stamp, at_pointer)?;
        }
        // Save once for each key press. Never write a file in every frame.
        if p.key_pressed(Key::S) {
            match canvas.save(FILE) {
                Ok(()) => {
                    status = format!("Saved {FILE}");
                    println!("{status}");
                }
                Err(error) => {
                    status = "Could not save the image".to_string();
                    println!("{error}");
                }
            }
        }

        let whole = Rectangle {
            x: 0,
            y: 0,
            width: SIZE,
            height: SIZE,
        };
        let scaled = Transform {
            scale: SCALE as f32,
            ..Default::default()
        };
        p.current().draw_image_region(&canvas, whole, scaled)?;
        p.draw_text(&status, (6, SIZE * SCALE + 8), 10, WHITE)?;
        p.frame().await;
    }
}

fn main() -> Result<(), Error> {
    let width = (SIZE * SCALE) as u32;
    let game = Game::windowed(width, width + 28, "Pixel editor")?;
    game.spawn(editor)?;
    game.run()
}
