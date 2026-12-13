use malvado::{Palette, graphic::Color};

#[test]
fn color_operations_use_checked_native_results() {
    let red = Color::from_hex("#FF0000").unwrap();
    assert_eq!(red, Color::rgb(255, 0, 0));
    assert_eq!(red.to_hex().unwrap(), "#FF0000");
    assert_eq!(red.to_hsv().unwrap(), (0.0, 1.0, 1.0, 255));
    assert_eq!(Color::hsv(0.0, 1.0, 1.0).unwrap(), red);
    assert_eq!(Color::hsla(0.0, 1.0, 0.5, 12).unwrap().a, 12);
    assert_eq!(red.with_alpha(12).unwrap().a, 12);
    assert_eq!(red.grayscale().unwrap(), Color::rgba(54, 54, 54, 255));
    assert!(Color::from_hex("#fff").is_err());
    assert!(red.lerp(Color::rgb(0, 0, 255), f64::NAN).is_err());
}

#[test]
fn palette_owns_storage_and_returns_owned_copies() {
    let mut palette = Palette::new(&[Color::rgb(255, 0, 0), Color::rgb(0, 255, 0)]).unwrap();
    assert_eq!(palette.size().unwrap(), 2);
    assert_eq!(palette.find(Color::rgba(0, 255, 0, 0)).unwrap(), 1);
    let mut clone = palette.try_clone().unwrap();
    let mut snapshot = palette.colors().unwrap();
    palette.set(0, Color::rgb(0, 0, 255)).unwrap();
    assert_eq!(snapshot[0], Color::rgb(255, 0, 0));
    assert_eq!(clone.get(0).unwrap(), Color::rgb(255, 0, 0));
    palette.rotate(0, 1, i64::MIN).unwrap();
    clone.rotate(0, 1, 1).unwrap();
    assert_eq!(palette.get(0).unwrap(), Color::rgb(0, 0, 255));
    assert!(palette.get(2).is_err());
    assert!(Palette::new(&[]).is_err());
    snapshot.clear();
}

#[test]
fn palette_nearest_ties_choose_lowest_index() {
    let palette = Palette::new(&[Color::rgb(0, 0, 0), Color::rgb(2, 0, 0)]).unwrap();
    assert_eq!(palette.find(Color::rgb(1, 0, 0)).unwrap(), 0);
}

#[test]
fn color_errors_are_standard_errors_and_convert_losslessly() {
    let color_error = Color::hsv(0.0, 2.0, 1.0).unwrap_err();
    let engine_error: malvado::Error = color_error.into();
    assert_eq!(engine_error, malvado::Error::Color(color_error));
    assert!(!color_error.to_string().is_empty());
    let _: &dyn std::error::Error = &color_error;
}

#[test]
fn color_and_palette_documented_result_example_compiles() -> Result<(), malvado::Error> {
    let orange = Color::hsv(30.0, 1.0, 1.0)?;
    let pale = orange.lighten(0.4)?;
    let palette = Palette::new(&[orange, pale])?;
    assert_eq!(palette.find(orange)?, 0);
    Ok(())
}
