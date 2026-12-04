use malvado::{DebugConfig, DebugPatch, Game};
use std::{cell::Cell, rc::Rc};

#[test]
fn debug_configuration_is_copied_patched_and_shared_with_process_context() {
    let mut game = Game::new().unwrap();
    assert_eq!(game.debug_config().unwrap(), DebugConfig::default());
    game.set_debug(DebugPatch {
        fps: Some(true),
        ..Default::default()
    })
    .unwrap();
    let copy = game.debug_config().unwrap();
    game.set_debug(DebugPatch {
        stats: Some(true),
        ..Default::default()
    })
    .unwrap();
    assert!(copy.fps && !copy.stats);
    assert_eq!(
        game.debug_config().unwrap(),
        DebugConfig {
            fps: true,
            stats: true,
            ..Default::default()
        }
    );
    let observed = Rc::new(Cell::new(false));
    let record = observed.clone();
    game.spawn(move |process| async move {
        assert!(process.debug_config()?.fps);
        process.set_debug(DebugPatch {
            fps: Some(false),
            ..Default::default()
        })?;
        record.set(true);
        Ok(())
    })
    .unwrap();
    game.tick().unwrap();
    assert!(observed.get());
    assert!(!game.debug_config().unwrap().fps);
}
