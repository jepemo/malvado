// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Gameplay math backed by the native C core. Angles use degrees, with +X right,
//! +Y down, and positive angles clockwise.
use crate::{Error, engine::result};
use malvado_sys as sys;

fn scalar(call: impl FnOnce(*mut f64) -> i32) -> Result<f64, Error> {
    let mut value = 0.0;
    result(call(&mut value))?;
    Ok(value)
}

/// Interpolate from `a` to `b` by `amount`; amounts outside 0..=1 extrapolate.
pub fn lerp(a: f64, b: f64, amount: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_lerp(a, b, amount, out) })
}
/// Return the normalized position of `value` between `a` and `b`.
pub fn inverse_lerp(a: f64, b: f64, value: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_inverse_lerp(a, b, value, out) })
}
/// Restrict `value` to the inclusive `[minimum, maximum]` interval.
pub fn clamp(value: f64, minimum: f64, maximum: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_clamp(value, minimum, maximum, out) })
}
/// Wrap `value` into the half-open interval `[minimum, maximum)`.
pub fn wrap(value: f64, minimum: f64, maximum: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_wrap(value, minimum, maximum, out) })
}
/// Convert a value from one interval to another. The output interval may descend.
pub fn remap(
    value: f64,
    input_minimum: f64,
    input_maximum: f64,
    output_minimum: f64,
    output_maximum: f64,
) -> Result<f64, Error> {
    scalar(|out| unsafe {
        sys::mv_remap(
            value,
            input_minimum,
            input_maximum,
            output_minimum,
            output_maximum,
            out,
        )
    })
}
/// Move `value` toward `target` by no more than `maximum_delta`.
pub fn approach(value: f64, target: f64, maximum_delta: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_approach(value, target, maximum_delta, out) })
}
/// Normalize a degree angle into `[0, 360)`.
pub fn normalize_angle(angle: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_normalize_angle(angle, out) })
}
/// Interpolate along the shortest angular path. `amount` may extrapolate.
pub fn lerp_angle(from: f64, to: f64, amount: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_lerp_angle(from, to, amount, out) })
}
/// Return the signed shortest turn from `from` to `to` in degrees.
pub fn angle_difference(from: f64, to: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_angle_difference(from, to, out) })
}
/// Move an angle toward another angle by at most `maximum_delta` degrees.
pub fn angle_towards(from: f64, to: f64, maximum_delta: f64) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_angle_towards(from, to, maximum_delta, out) })
}
/// Convert clockwise screen-coordinate degrees and a distance to `(dx, dy)`.
pub fn displacement(angle: f64, distance: f64) -> Result<(f64, f64), Error> {
    let (mut dx, mut dy) = (0.0, 0.0);
    result(unsafe { sys::mv_displacement(angle, distance, &mut dx, &mut dy) })?;
    Ok((dx, dy))
}
/// Return the Euclidean distance between two `(x, y)` points.
pub fn distance(a: (f64, f64), b: (f64, f64)) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_distance(a.0, a.1, b.0, b.1, out) })
}
/// Return the clockwise screen-coordinate angle from `a` to `b` in degrees.
pub fn angle_between(a: (f64, f64), b: (f64, f64)) -> Result<f64, Error> {
    scalar(|out| unsafe { sys::mv_angle_between(a.0, a.1, b.0, b.1, out) })
}
/// Return a unit `(dx, dy)` direction from `a` to `b`; coincident points return `(0, 0)`.
pub fn direction(a: (f64, f64), b: (f64, f64)) -> Result<(f64, f64), Error> {
    let (mut dx, mut dy) = (0.0, 0.0);
    result(unsafe { sys::mv_direction(a.0, a.1, b.0, b.1, &mut dx, &mut dy) })?;
    Ok((dx, dy))
}
