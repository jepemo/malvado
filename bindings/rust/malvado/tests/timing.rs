// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{Error, Game, Signal, SpawnOptions, Wait};
use std::cell::{Cell, RefCell};
use std::future::{Future, poll_fn};
use std::pin::pin;
use std::rc::Rc;
use std::sync::{
    Arc,
    atomic::{AtomicUsize, Ordering},
};
use std::task::{Context, Poll, Wake, Waker};
use std::time::Duration;

#[derive(Default)]
struct ChildWake(AtomicUsize);

impl Wake for ChildWake {
    fn wake(self: Arc<Self>) {
        self.0.fetch_add(1, Ordering::Relaxed);
    }
}

#[test]
fn expired_wait_wakes_the_child_after_sleep_and_freeze() -> Result<(), Error> {
    let mut game = Game::new()?;
    let outer = Rc::new(RefCell::new(None::<Waker>));
    let saved_outer = outer.clone();
    let completed = Rc::new(Cell::new(0));
    let observed = completed.clone();
    let child = Arc::new(ChildWake::default());
    let child_wake = child.clone();
    let task_polls = Rc::new(Cell::new(0));
    let polls = task_polls.clone();
    let actor = game.spawn(move |p| async move {
        let waker = Waker::from(child_wake.clone());
        let mut wait = pin!(p.wait(Duration::from_millis(50)));
        let mut first = true;
        poll_fn(|cx| {
            polls.set(polls.get() + 1);
            if first {
                *saved_outer.borrow_mut() = Some(cx.waker().clone());
                first = false;
            } else if child_wake.0.load(Ordering::Relaxed) == 0 {
                return Poll::Pending;
            }
            wait.as_mut().poll(&mut Context::from_waker(&waker))
        })
        .await?;
        assert_eq!(p.delta(), 5.0 / 60.0);
        observed.set(p.game_ticks()?);
        Ok(())
    })?;
    game.tick()?;
    outer.borrow().as_ref().unwrap().wake_by_ref();
    game.tick()?;
    assert_eq!(child.0.load(Ordering::Relaxed), 0);
    assert_eq!(task_polls.get(), 1);
    game.signal(&actor, Signal::Sleep)?;
    game.tick()?;
    game.signal(&actor, Signal::Freeze)?;
    game.tick()?;
    game.tick()?;
    assert_eq!(child.0.load(Ordering::Relaxed), 0);
    game.signal(&actor, Signal::Wake)?;
    game.tick()?;
    assert_eq!(completed.get(), 6);
    assert_eq!(task_polls.get(), 2);
    assert_eq!(child.0.load(Ordering::Relaxed), 1);
    Ok(())
}

#[test]
fn killing_waiter_releases_waker_and_rejects_foreign_or_closed_polls() -> Result<(), Error> {
    let mut game = Game::new()?;
    let escaped = Rc::new(RefCell::new(None::<Wait>));
    let output = escaped.clone();
    let child = Arc::new(ChildWake::default());
    let weak = Arc::downgrade(&child);
    let actor = game.spawn(move |p| async move {
        let mut wait = p.wait(Duration::from_secs(60));
        poll_fn(|_| {
            let waker = Waker::from(child.clone());
            assert!(
                std::pin::Pin::new(&mut wait)
                    .poll(&mut Context::from_waker(&waker))
                    .is_pending()
            );
            Poll::Ready(())
        })
        .await;
        *output.borrow_mut() = Some(wait);
        p.frame().await;
        panic!("a killed waiter must not resume");
    })?;
    game.tick()?;
    let mut other = Game::new()?;
    let foreign = escaped.clone();
    let foreign_actor = other.spawn(move |_| async move {
        poll_fn(|cx| {
            let mut slot = foreign.borrow_mut();
            assert!(matches!(
                std::pin::Pin::new(slot.as_mut().unwrap()).poll(cx),
                Poll::Ready(Err(Error::InvalidArgument))
            ));
            Poll::Ready(())
        })
        .await;
        Ok(())
    })?;
    assert_eq!(actor.id(), foreign_actor.id());
    other.tick()?;
    game.signal(&actor, Signal::Kill)?;
    game.tick()?;
    assert!(weak.upgrade().is_none());
    drop(game);
    let mut wait = escaped.borrow_mut().take().unwrap();
    let mut cx = Context::from_waker(Waker::noop());
    assert!(matches!(
        std::pin::Pin::new(&mut wait).poll(&mut cx),
        Poll::Ready(Err(Error::Closed))
    ));
    Ok(())
}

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
