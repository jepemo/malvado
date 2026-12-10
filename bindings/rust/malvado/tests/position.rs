// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{Blend, Error, Game, Signal, SpawnOptions, graphic::Color};
use std::{cell::Cell, rc::Rc};

#[test]
fn atomic_position_and_handle_lifetime() {
    let mut game = Game::new().unwrap();
    let actor = game
        .spawn(|p| async move {
            loop {
                p.frame().await;
            }
        })
        .unwrap();
    assert_eq!(actor.position().unwrap(), (0.0, 0.0));
    assert_eq!(actor.angle().unwrap(), 0.0);
    assert_eq!(actor.scale().unwrap(), 1.0);
    assert_eq!(actor.alpha().unwrap(), 1.0);
    assert_eq!(actor.tint().unwrap(), Color::rgb(255, 255, 255));
    assert_eq!(actor.blend().unwrap(), Blend::Alpha);
    let visual_actor = game
        .spawn_with(
            SpawnOptions {
                alpha: 0.35,
                tint: Color::rgba(3, 4, 5, 6),
                blend: Blend::Add,
                ..SpawnOptions::default()
            },
            |process| async move {
                loop {
                    process.frame().await;
                }
            },
        )
        .unwrap();
    assert_eq!(visual_actor.alpha().unwrap(), 0.35);
    assert_eq!(visual_actor.tint().unwrap(), Color::rgba(3, 4, 5, 6));
    assert_eq!(visual_actor.blend().unwrap(), Blend::Add);
    let before_invalid_spawn = game.process_count();
    let factory_called = Rc::new(Cell::new(false));
    let factory_called_in = Rc::clone(&factory_called);
    assert_eq!(
        game.spawn_with(
            SpawnOptions {
                alpha: f64::NAN,
                ..SpawnOptions::default()
            },
            move |_| {
                factory_called_in.set(true);
                async { Ok(()) }
            },
        )
        .err(),
        Some(Error::InvalidArgument)
    );
    assert_eq!(game.process_count(), before_invalid_spawn);
    assert!(!factory_called.get());
    actor.set_alpha(0.25).unwrap();
    actor.set_tint(Color::rgba(1, 2, 3, 4)).unwrap();
    actor.set_blend(Blend::Multiply).unwrap();
    assert_eq!(actor.alpha().unwrap(), 0.25);
    assert_eq!(actor.tint().unwrap(), Color::rgba(1, 2, 3, 4));
    assert_eq!(actor.blend().unwrap(), Blend::Multiply);
    for value in [f64::NAN, f64::INFINITY, -0.1, 1.1] {
        assert_eq!(actor.set_alpha(value), Err(Error::InvalidArgument));
        assert_eq!(actor.alpha().unwrap(), 0.25);
    }
    for value in [-f64::MAX, f64::MAX, -360.5, 0.0, 0.25] {
        actor.set_angle(value).unwrap();
        actor.set_scale(value).unwrap();
        assert_eq!(actor.angle().unwrap(), value);
        assert_eq!(actor.scale().unwrap(), value);
    }
    actor.set_position(-f64::MAX, f64::MAX).unwrap();
    for value in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        assert_eq!(actor.set_position(value, 1.0), Err(Error::InvalidArgument));
        assert_eq!(actor.set_position(1.0, value), Err(Error::InvalidArgument));
        assert_eq!(actor.position().unwrap(), (-f64::MAX, f64::MAX));
        assert_eq!(actor.set_angle(value), Err(Error::InvalidArgument));
        assert_eq!(actor.set_scale(value), Err(Error::InvalidArgument));
        assert_eq!(actor.angle().unwrap(), 0.25);
        assert_eq!(actor.scale().unwrap(), 0.25);
    }
    actor.set_position(-1.5, 2.25).unwrap();
    let copied = actor.position().unwrap();
    let alias = actor.clone();
    alias.set_position(7.0, 8.0).unwrap();
    assert_eq!(copied, (-1.5, 2.25));
    assert_eq!(actor.position().unwrap(), (7.0, 8.0));
    for signal in [Signal::Sleep, Signal::Freeze, Signal::Wake] {
        game.signal(&actor, signal).unwrap();
        game.tick().unwrap();
        assert_eq!(actor.position().unwrap(), (7.0, 8.0));
    }
    actor.kill().unwrap();
    visual_actor.kill().unwrap();
    assert_eq!(actor.angle(), Err(Error::NotFound));
    assert_eq!(actor.scale(), Err(Error::NotFound));
    assert_eq!(actor.alpha(), Err(Error::NotFound));
    assert_eq!(actor.set_angle(0.0), Err(Error::NotFound));
    assert_eq!(actor.set_scale(1.0), Err(Error::NotFound));
    assert_eq!(actor.position(), Err(Error::NotFound));
    assert_eq!(actor.set_position(0.0, 0.0), Err(Error::NotFound));
    drop(game);
    assert_eq!(alias.angle(), Err(Error::Closed));
    assert_eq!(alias.scale(), Err(Error::Closed));
    assert_eq!(alias.alpha(), Err(Error::Closed));
    assert_eq!(alias.set_angle(0.0), Err(Error::Closed));
    assert_eq!(alias.set_scale(1.0), Err(Error::Closed));
    assert_eq!(alias.position(), Err(Error::Closed));
    assert_eq!(alias.set_position(0.0, 0.0), Err(Error::Closed));
}
