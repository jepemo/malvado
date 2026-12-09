// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{Error, Game, math};

fn idle_game() -> Game {
    Game::new().unwrap()
}

#[test]
fn shared_scalar_and_coordinate_math() {
    assert_eq!(math::lerp(2.0, 6.0, 0.25).unwrap(), 3.0);
    assert_eq!(math::lerp(2.0, 6.0, 2.0).unwrap(), 10.0);
    assert_eq!(math::inverse_lerp(10.0, 0.0, 5.0).unwrap(), 0.5);
    assert_eq!(math::clamp(3.0, 5.0, 5.0).unwrap(), 5.0);
    assert_eq!(math::wrap(-1.25, 0.0, 3.0).unwrap(), 1.75);
    assert_eq!(math::wrap(5.0, -2.5, 2.5).unwrap(), 0.0);
    assert_eq!(math::remap(15.0, 10.0, 20.0, 100.0, 0.0).unwrap(), 50.0);
    assert_eq!(math::approach(1.0, 8.0, 2.0).unwrap(), 3.0);
    assert_eq!(math::normalize_angle(-720.0).unwrap(), 0.0);
    assert_eq!(math::angle_difference(10.0, 350.0).unwrap(), -20.0);
    assert_eq!(math::lerp_angle(350.0, 10.0, 0.5).unwrap(), 0.0);
    assert_eq!(math::angle_towards(350.0, 10.0, 5.0).unwrap(), 355.0);
    assert_eq!(math::displacement(90.0, 2.0).unwrap(), (0.0, 2.0));
    assert_eq!(math::distance((-3.0, 4.0), (0.0, 0.0)).unwrap(), 5.0);
    assert_eq!(math::direction((0.0, 0.0), (0.0, 1.0)).unwrap(), (0.0, 1.0));
    assert_eq!(math::angle_between((0.0, 0.0), (0.0, 1.0)).unwrap(), 90.0);
    assert_eq!(math::angle_between((0.0, 0.0), (0.0, 0.0)).unwrap(), 0.0);
    assert_eq!(
        math::inverse_lerp(1.0, 1.0, 2.0),
        Err(Error::InvalidArgument)
    );
    assert_eq!(math::approach(1.0, 2.0, -1.0), Err(Error::InvalidArgument));
    assert_eq!(math::lerp(f64::NAN, 1.0, 1.0), Err(Error::InvalidArgument));
}

#[test]
fn process_movement_targets_limits_and_atomic_errors() {
    let game = idle_game();
    let actor = game
        .spawn(|p| async move {
            loop {
                p.frame().await;
            }
        })
        .unwrap();
    let target = game
        .spawn(|p| async move {
            loop {
                p.frame().await;
            }
        })
        .unwrap();
    actor.set_position(1.0, 1.0).unwrap();
    actor.set_angle(90.0).unwrap();
    actor.advance(2.0).unwrap();
    assert!((actor.position().unwrap().0 - 1.0).abs() < 1e-14);
    assert_eq!(actor.position().unwrap().1, 3.0);
    actor.move_by(3.0, -1.0).unwrap();
    actor.advance_at(-2.0, 0.0).unwrap();
    assert_eq!(actor.position().unwrap(), (2.0, 2.0));
    target.set_position(6.0, 2.0).unwrap();
    actor.move_towards(&target, 2.0).unwrap();
    assert_eq!(actor.position().unwrap(), (4.0, 2.0));
    assert_eq!(actor.distance_to(&target).unwrap(), 2.0);
    assert_eq!(actor.angle_to(&target).unwrap(), 0.0);
    assert_eq!(actor.direction_to(&target).unwrap(), (1.0, 0.0));
    actor.turn(450.0).unwrap();
    assert_eq!(actor.angle().unwrap(), 540.0);
    actor.turn_towards_limited((4.0, 7.0), 30.0).unwrap();
    assert_eq!(actor.angle().unwrap(), 150.0);
    actor.turn_towards((6.0, 2.0)).unwrap();
    assert_eq!(actor.angle().unwrap(), 0.0);

    actor.set_position(f64::MAX, f64::MAX).unwrap();
    assert_eq!(actor.move_by(f64::MAX, 0.0), Err(Error::Overflow));
    assert_eq!(actor.position().unwrap(), (f64::MAX, f64::MAX));
    assert_eq!(
        actor.move_towards((0.0, 0.0), -1.0),
        Err(Error::InvalidArgument)
    );
    assert_eq!(actor.position().unwrap(), (f64::MAX, f64::MAX));

    let other_game = idle_game();
    let foreign = other_game
        .spawn(|p| async move {
            loop {
                p.frame().await;
            }
        })
        .unwrap();
    assert_eq!(actor.distance_to(&foreign), Err(Error::ForeignContext));
    assert_eq!(
        actor.move_towards(&foreign, 1.0),
        Err(Error::ForeignContext)
    );
    target.kill().unwrap();
    assert_eq!(actor.direction_to(&target), Err(Error::NotFound));
    actor.kill().unwrap();
    assert_eq!(actor.turn(1.0), Err(Error::NotFound));
    drop(other_game);
    drop(game);
    assert_eq!(actor.advance(1.0), Err(Error::Closed));
}

#[test]
fn process_context_exposes_the_same_movement_operations() {
    let mut game = idle_game();
    let p = game
        .spawn(|p| async move {
            p.move_by(2.0, 3.0)?;
            p.advance_at(2.0, 0.0)?;
            p.turn(90.0)?;
            p.turn_towards_limited((2.0, 8.0), 10.0)?;
            p.frame().await;
            Ok(())
        })
        .unwrap();
    game.tick().unwrap();
    assert_eq!(p.position().unwrap(), (4.0, 3.0));
    assert_eq!(p.angle().unwrap(), 100.0);
}
