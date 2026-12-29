// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Native primitive geometry and copied process graph values.
use crate::engine::result;
use crate::{Error, Handle, ProcessContext, collision::Shape};
use malvado_sys as sys;
pub use malvado_sys::MvColor as Color;

pub const BLACK: Color = Color::rgb(0, 0, 0);
pub const WHITE: Color = Color::rgb(255, 255, 255);
pub const RED: Color = Color::rgb(255, 0, 0);
pub const GREEN: Color = Color::rgb(0, 255, 0);
pub const BLUE: Color = Color::rgb(0, 0, 255);
pub const CYAN: Color = Color::rgb(0, 255, 255);
pub const ORANGE: Color = Color::rgb(255, 165, 0);
pub const TRANSPARENT: Color = Color::rgba(0, 0, 0, 0);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Pivot {
    Center,
    TopLeft,
}
/// Copied immutable local geometry. Color and process ownership are separate.
#[derive(Clone, Copy, Debug)]
pub struct Geometry {
    shape: Shape,
}
impl Geometry {
    pub fn rectangle(width: f64, height: f64, pivot: Pivot) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let mut native = sys::MvCollisionShape::default();
        // SAFETY: distinct initialized output; native validates dimensions/pivot.
        let valid = unsafe {
            sys::mv_graphic_rect(
                width,
                height,
                i32::from(pivot == Pivot::TopLeft),
                &mut native,
            )
        };
        Self::checked(valid, native)
    }
    pub fn circle(radius: f64) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let mut native = sys::MvCollisionShape::default();
        // SAFETY: borrowed stack output; native retains no pointers.
        let valid = unsafe { sys::mv_graphic_circle(radius, &mut native) };
        Self::checked(valid, native)
    }
    fn checked(valid: i32, native: sys::MvCollisionShape) -> Result<Self, Error> {
        if valid != 1 {
            return Err(Error::InvalidArgument);
        }
        Ok(Self {
            shape: Shape::validated(native)?,
        })
    }
    pub fn collider(self) -> Shape {
        self.shape
    }
}

#[cfg(feature = "graphics")]
impl crate::window::Frame<'_> {
    /// Draw a copied geometry with native transform validation. Clip/scroll
    /// scopes apply. No geometry or color is retained after the call.
    pub fn graphic(
        &self,
        geometry: Geometry,
        transform: crate::collision::Transform,
        color: crate::window::Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread frame and copied geometry/transform values.
        crate::drawing::valid(unsafe {
            sys::graphics::mv_window_draw_graphic(geometry.shape.native, transform.native(), color)
        })
    }
}

/// Copied primitive graph. Assignment retains no external resource.
/// ```
/// use malvado::{Game, graphic::{Graphic, Geometry, Pivot, Color}};
/// let game = Game::new()?;
/// let actor = game.spawn(|p| async move {
///     loop { p.frame().await; }
/// })?;
/// actor.set_graphic(Graphic {
///     geometry: Geometry::rectangle(20.0, 10.0, Pivot::Center)?,
///     color: Color { r: 255, g: 0, b: 0, a: 255 },
/// })?;
/// assert_eq!(actor.graphic()?.unwrap().color.r, 255);
/// actor.clear_graphic()?;
/// assert!(actor.graphic()?.is_none());
/// # Ok::<(), malvado::Error>(())
/// ```
#[derive(Clone, Copy, Debug)]
pub struct Graphic {
    pub geometry: Geometry,
    pub color: Color,
}

/// Reusable primitive settings. Geometry is checked when assigned to a process.
#[derive(Clone, Copy, Debug)]
pub struct GraphicDescriptor {
    primitive: Primitive,
    color: Color,
}

#[derive(Clone, Copy, Debug)]
enum Primitive {
    Rectangle(f64, f64),
    Circle(f64),
    Explicit(Geometry),
}

/// A centered white rectangle. Width and height must be positive and finite.
pub fn rect(width: f64, height: f64) -> GraphicDescriptor {
    GraphicDescriptor {
        primitive: Primitive::Rectangle(width, height),
        color: WHITE,
    }
}

/// A centered white circle. The radius must be positive and finite.
pub fn circle(radius: f64) -> GraphicDescriptor {
    GraphicDescriptor {
        primitive: Primitive::Circle(radius),
        color: WHITE,
    }
}

impl GraphicDescriptor {
    pub fn color(mut self, color: Color) -> Self {
        self.color = color;
        self
    }
}

impl From<Graphic> for GraphicDescriptor {
    fn from(graphic: Graphic) -> Self {
        Self {
            primitive: Primitive::Explicit(graphic.geometry),
            color: graphic.color,
        }
    }
}

impl ProcessContext {
    /// Assign a primitive graph or an explicit checked graphic to this process.
    pub fn set_graphic(&self, graphic: impl Into<GraphicDescriptor>) -> Result<(), Error> {
        let graphic = graphic.into();
        let geometry = match graphic.primitive {
            Primitive::Rectangle(w, h) => Geometry::rectangle(w, h, Pivot::Center)?,
            Primitive::Circle(radius) => Geometry::circle(radius)?,
            Primitive::Explicit(geometry) => geometry,
        };
        self.current.set_graphic(Graphic {
            geometry,
            color: graphic.color,
        })
    }

    pub fn graphic(&self) -> Result<Option<Graphic>, Error> {
        self.current.graphic()
    }

    pub fn clear_graphic(&self) -> Result<(), Error> {
        self.current.clear_graphic()
    }
}

impl Handle {
    pub fn set_graphic(&self, graphic: Graphic) -> Result<(), Error> {
        // SAFETY: live owner-thread context and copied validated geometry/color.
        result(unsafe {
            sys::mv_process_graphic_set(
                self.inner.runtime.live()?,
                self.inner.reference,
                sys::MvGraphic {
                    shape: graphic.geometry.shape.native,
                    color: graphic.color,
                },
            )
        })
    }
    pub fn graphic(&self) -> Result<Option<Graphic>, Error> {
        let mut native = sys::MvGraphic::default();
        let mut present = 0;
        // SAFETY: live context and separate initialized outputs; no retention.
        result(unsafe {
            sys::mv_process_graphic_get(
                self.inner.runtime.live()?,
                self.inner.reference,
                &mut native,
                &mut present,
            )
        })?;
        if present == 0 {
            return Ok(None);
        }
        Ok(Some(Graphic {
            geometry: Geometry::checked(1, native.shape)?,
            color: native.color,
        }))
    }
    pub fn clear_graphic(&self) -> Result<(), Error> {
        // SAFETY: fixed identity and live owner-thread runtime.
        result(unsafe {
            sys::mv_process_graphic_clear(self.inner.runtime.live()?, self.inner.reference)
        })
    }
}
#[cfg(feature = "graphics")]
impl crate::window::Frame<'_> {
    /// Draw stored process graphs and commands in native visual order. This explicit
    /// pass uses registered camera selection and restores host clip/scroll scopes.
    /// It does not tick or advance animations.
    pub fn process_graphics(&self, engine: &crate::Game) -> Result<(), Error> {
        // SAFETY: frame-bound call and borrowed live engine on its owner thread.
        crate::drawing::valid(unsafe {
            sys::graphics::mv_window_draw_process_graphics(engine.native_context()?)
        })
    }
}

/// Fill a shape, or draw an outline of the given thickness, centered on the edge.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Style {
    Fill,
    Stroke(f64),
}
impl Style {
    pub(crate) fn filled(self) -> i32 {
        i32::from(self == Self::Fill)
    }
    pub(crate) fn thickness(self) -> f64 {
        match self {
            Self::Fill => 1.0,
            Self::Stroke(thickness) => thickness,
        }
    }
}

/// Copy points to the native layout. Too many points return InvalidArgument.
pub(crate) fn native_points(
    points: &[(i32, i32)],
) -> Result<[sys::MvDrawPoint; sys::MV_DRAW_MAX_POINTS], Error> {
    let mut copied = [sys::MvDrawPoint::default(); sys::MV_DRAW_MAX_POINTS];
    if points.len() > copied.len() {
        return Err(Error::InvalidArgument);
    }
    for (copy, &(x, y)) in copied.iter_mut().zip(points) {
        *copy = sys::MvDrawPoint { x, y };
    }
    Ok(copied)
}

/// Horizontal text alignment using a measured pixel width.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TextAlignment {
    Left,
    Center,
    Right,
}
impl TextAlignment {
    pub(crate) fn native(self) -> i32 {
        match self {
            Self::Left => sys::MV_TEXT_ALIGN_LEFT,
            Self::Center => sys::MV_TEXT_ALIGN_CENTER,
            Self::Right => sys::MV_TEXT_ALIGN_RIGHT,
        }
    }

    /// Return the native aligned coordinate, saturating at i32::MIN.
    /// Negative measured widths return InvalidArgument. No window is required.
    pub fn aligned_x(self, x: i32, width: i32) -> Result<i32, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let mut out = 0;
        // SAFETY: initialized stack output, no retained pointers.
        if unsafe { sys::mv_text_aligned_x(x, width, self.native(), &mut out) } == 0 {
            return Err(Error::InvalidArgument);
        }
        Ok(out)
    }
}
