// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{Error, Game, SpawnOptions};
use std::cell::{Cell, RefCell};
use std::future::{Future, poll_fn};
use std::pin::pin;
use std::rc::Rc;
use std::task::Poll;
use std::time::Duration;

#[test]
fn logical_deadline_preserves_cadence_and_does_not_need_a_waker() -> Result<(), Error> {
    let mut game = Game::new()?;
    let mut timer = game.timer(Duration::from_millis(100))?;
    let observed = Rc::new(RefCell::new(Vec::new()));
    let trace = observed.clone();
    let actor = game.spawn_with(
        SpawnOptions {
            fps: Some(17),
            ..Default::default()
        },
        move |p| async move {
            trace.borrow_mut().push(p.game_ticks()?);
            p.wait(Duration::from_millis(100)).await?;
            assert_eq!(p.delta(), 8.0 / 60.0);
            trace.borrow_mut().push(p.game_ticks()?);
            p.frame().await;
            trace.borrow_mut().push(p.game_ticks()?);
            Ok(())
        },
    )?;
    assert_eq!(game.advance_time(1.0)?, 5);
    assert_eq!(game.game_ticks()?, 0);
    for _ in 0..5 {
        game.tick()?;
    }
    assert!(!timer.finished()?);
    timer.pause()?;
    for _ in 0..7 {
        game.tick()?;
    }
    assert_eq!(&*observed.borrow(), &[1, 9, 12]);
    assert_eq!(game.game_time_ms()?, 200.0);
    assert!(!timer.finished()?);
    timer.resume()?;
    game.tick()?;
    assert!(timer.finished()?);
    drop(actor);
    drop(game);
    assert!(matches!(timer.remaining_ms(), Err(Error::Closed)));
    Ok(())
}

#[test]
fn dropping_a_pending_wait_allows_frame_and_another_wait() -> Result<(), Error> {
    let mut game = Game::new()?;
    let result = Rc::new(Cell::new(0));
    let reached = result.clone();
    game.spawn(move |p| async move {
        {
            let mut future = pin!(p.wait(Duration::from_secs(60)));
            poll_fn(|cx| {
                assert!(future.as_mut().poll(cx).is_pending());
                Poll::Ready(())
            })
            .await;
        }
        p.frame().await;
        p.wait(Duration::ZERO).await?;
        reached.set(p.game_ticks()?);
        Ok(())
    })?;
    for _ in 0..3 {
        game.tick()?;
    }
    assert_eq!(result.get(), 3);
    Ok(())
}
