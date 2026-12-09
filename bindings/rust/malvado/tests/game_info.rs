use malvado::{Error, Game, GameInfo};
use std::cell::RefCell;
use std::rc::Rc;

#[test]
fn game_and_process_context_return_owned_identity_snapshots() {
    let input = GameInfo {
        name: Some("My game".into()),
        version: Some("1.2".into()),
        id: Some("example.game".into()),
    };
    let mut game = Game::with_game_info(input.clone()).unwrap();
    assert_eq!(game.game_info().unwrap(), input);
    let observed = Rc::new(RefCell::new(None));
    let observed_in_process = observed.clone();
    game.spawn(move |process| async move {
        *observed_in_process.borrow_mut() = Some(process.game_info()?);
        Ok(())
    })
    .unwrap();
    game.tick().unwrap();
    assert_eq!(*observed.borrow(), Some(input));
}

#[test]
fn game_info_rejects_empty_control_and_oversized_values() {
    let invalid = GameInfo {
        name: Some(String::new()),
        ..GameInfo::default()
    };
    assert_eq!(
        Game::with_game_info(invalid).err(),
        Some(Error::InvalidArgument)
    );
    let invalid = GameInfo {
        id: Some("id\u{0085}".into()),
        ..GameInfo::default()
    };
    assert_eq!(
        Game::with_game_info(invalid).err(),
        Some(Error::InvalidArgument)
    );
    let invalid = GameInfo {
        version: Some("x".repeat(4097)),
        ..GameInfo::default()
    };
    assert_eq!(
        Game::with_game_info(invalid).err(),
        Some(Error::InvalidArgument)
    );
    let invalid = GameInfo {
        name: Some("a".repeat(4096)),
        version: Some("b".repeat(4096)),
        id: Some("c".to_owned()),
    };
    assert_eq!(
        Game::with_game_info(invalid).err(),
        Some(Error::InvalidArgument)
    );
}
