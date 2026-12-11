// Malvado 2; SPDX-License-Identifier: Apache-2.0

#[cfg(feature = "assets")]
mod common;

use malvado::{Error, Game};
use std::path::Path;

#[test]
fn asset_read_returns_owned_bytes_and_checked_errors() -> Result<(), Error> {
    let root = std::env::temp_dir().join(format!("malvado asset read {}", std::process::id()));
    std::fs::create_dir_all(root.join("configured")).expect("create asset test directory");
    std::fs::write(root.join("configured/payload.bin"), b"asset\0bytes")
        .expect("write asset test payload");
    std::fs::write(root.join("configured/empty.bin"), b"").expect("write empty asset");
    std::fs::File::create(root.join("configured/oversized.bin"))
        .and_then(|file| file.set_len(64 * 1024 * 1024 + 1))
        .expect("size oversized asset");
    let game = Game::with_game_dir(&root)?;
    let mut game = game;
    game.set_assets_dir("configured")?;
    let payload = game.asset_read("payload.bin")?;
    assert_eq!(payload, b"asset\0bytes");
    assert_eq!(game.asset_read("empty.bin")?, b"");
    assert_eq!(game.asset_read("missing.bin"), Err(Error::NotFound));
    assert_eq!(game.asset_read("oversized.bin"), Err(Error::Overflow));
    assert_eq!(game.asset_read("."), Err(Error::Io));
    assert_eq!(game.asset_read("bad\0path"), Err(Error::InvalidArgument));
    drop(game);
    assert_eq!(payload, b"asset\0bytes");
    std::fs::remove_dir_all(root).expect("remove asset test directory");
    Ok(())
}

#[test]
fn game_directories_are_independent() -> Result<(), Error> {
    let root = std::env::temp_dir().join("game assets ñ");
    let mut first = Game::with_game_dir(&root)?;
    let second = Game::with_game_dir(&root)?;
    assert_eq!(first.game_dir()?, root);
    first.set_assets_dir("one")?;
    first.set_assets_dir("two")?;
    assert_eq!(second.assets_dir()?, root);
    assert_eq!(first.set_assets_dir(""), Err(Error::InvalidArgument));
    assert_eq!(
        first.set_assets_dir("bad\0path"),
        Err(Error::InvalidArgument)
    );
    assert_eq!(
        first.resolve_asset_path("sprite.png")?,
        root.join("two/sprite.png")
    );
    assert_eq!(first.resolve_asset_path(&root)?, root);
    #[cfg(unix)]
    {
        use std::os::unix::ffi::OsStringExt;
        let filename = std::ffi::OsString::from_vec(b"tile-\xff.png".to_vec());
        assert_eq!(
            first.resolve_asset_path(&filename)?,
            root.join("two").join(filename)
        );
    }
    first.reset_assets_dir()?;
    assert_eq!(first.assets_dir()?, root);
    assert!(Path::new(&Game::new()?.game_dir()?).is_absolute());
    Ok(())
}

#[cfg(feature = "assets")]
#[test]
fn metadata_loads_follow_the_game_directory() -> Result<(), Error> {
    let source_dir = common::root().join("examples/aseprite");
    let game = Game::with_game_dir(&source_dir)?;
    let library = game.load_asset("sheet.json", None)?;
    assert_eq!(library.source().format(), malvado::asset::Format::Aseprite);
    assert_eq!(library.source().path(), source_dir.join("sheet.json"));
    Ok(())
}
