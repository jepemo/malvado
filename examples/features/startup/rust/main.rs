// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{Error, Game};

fn main() -> Result<(), Error> {
    let game = Game::new()?;
    let info = game.game_info()?;
    println!("game version: {}", info.version.as_deref().unwrap_or("(none)"));
    println!("ready");
    Ok(())
}
