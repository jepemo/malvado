use malvado::{Error, Game, LogLevel};

#[test]
fn diagnostics_work_without_a_platform_backend() {
    let mut game = Game::new().unwrap();
    assert_eq!(game.log_level().unwrap(), LogLevel::Info);
    game.set_log_level(LogLevel::Off).unwrap();
    game.log(LogLevel::Trace, "filtered message").unwrap();
    assert_eq!(game.log_level().unwrap(), LogLevel::Off);
    assert!(game.log(LogLevel::Off, "not a severity").is_err());
    game.set_log_level(LogLevel::Error).unwrap();
    game.log(LogLevel::Error, "fatal severity is accepted")
        .unwrap();
    let _process = game.spawn(|_| async { Ok::<(), Error>(()) }).unwrap();
    assert_eq!(game.stats().unwrap().processes.total, 1);
    game.tick().unwrap();
    let _resource = game.resource(String::from("managed")).unwrap();
    let stats = game.stats().unwrap();
    assert_eq!(stats.processes.total, 0);
    assert_eq!(stats.scheduler.spawned, 1);
    assert_eq!(stats.scheduler.terminated, 1);
    assert!(stats.resources.managed >= 1);
    assert!(stats.resources.window.is_none());
    assert!(stats.resources.audio.is_none());
    assert!(stats.rendering.is_none());
    assert_eq!(stats.runtime.id.len(), 48);
}

#[test]
fn process_context_uses_shared_diagnostics_and_current_process_attribution() {
    use std::{cell::RefCell, rc::Rc};

    let mut game = Game::new().unwrap();
    let observed = Rc::new(RefCell::new(None));
    let process_observed = observed.clone();
    let handle = game
        .spawn(move |process| async move {
            let current = process.current();
            let stats = process.stats()?;
            process.log(LogLevel::Info, "process-scoped diagnostic")?;
            process.set_log_level(LogLevel::Warn)?;
            *process_observed.borrow_mut() = Some((current.id(), stats.process));
            Ok(())
        })
        .unwrap();
    game.tick().unwrap();

    let (id, current) = observed.borrow_mut().take().unwrap();
    let current = current.expect("stats from a process callback include that process");
    assert_eq!(current.id, id);
    assert_eq!(game.log_level().unwrap(), LogLevel::Warn);
    assert!(!handle.snapshot().unwrap().alive);
}
