// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Retained process commands. Native storage owns order, copied text and images.
use crate::{
    Error, Handle,
    engine::result,
    graphic::{Color, Style, TextAlignment},
};
use malvado_sys as sys;
use std::ffi::CString;

impl Handle {
    /// Append a world-space box. Graph transforms do not affect commands.
    pub fn draw_box(
        &self,
        position: (i32, i32),
        size: (i32, i32),
        filled: bool,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context and copied values validated by C.
        result(unsafe {
            sys::mv_process_draw_box(
                self.inner.runtime.live()?,
                self.inner.reference,
                position.0,
                position.1,
                size.0,
                size.1,
                filled.into(),
                color,
            )
        })
    }
    pub fn draw_circle(
        &self,
        center: (i32, i32),
        radius: i32,
        filled: bool,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live identity and copied values; C checks integer boundaries.
        result(unsafe {
            sys::mv_process_draw_circle(
                self.inner.runtime.live()?,
                self.inner.reference,
                center.0,
                center.1,
                radius,
                filled.into(),
                color,
            )
        })
    }
    /// One pixel.
    pub fn draw_point(&self, position: (i32, i32), color: Color) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_point(
                self.inner.runtime.live()?,
                self.inner.reference,
                position.0,
                position.1,
                color,
            )
        })
    }
    /// A line. Thickness 1 is a thin line.
    pub fn draw_line(
        &self,
        from: (i32, i32),
        to: (i32, i32),
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_line(
                self.inner.runtime.live()?,
                self.inner.reference,
                from.0,
                from.1,
                to.0,
                to.1,
                thickness,
                color,
            )
        })
    }
    /// A rectangle with a corner radius, limited to half the smaller side.
    pub fn draw_rect(
        &self,
        position: (i32, i32),
        size: (i32, i32),
        radius: f64,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_rect(
                self.inner.runtime.live()?,
                self.inner.reference,
                position.0,
                position.1,
                size.0,
                size.1,
                radius,
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// A circle with an outline thickness.
    pub fn draw_circle_styled(
        &self,
        center: (i32, i32),
        radius: i32,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_circle_styled(
                self.inner.runtime.live()?,
                self.inner.reference,
                center.0,
                center.1,
                radius,
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// A triangle with corners in either winding.
    pub fn draw_triangle(
        &self,
        corners: [(i32, i32); 3],
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_triangle(
                self.inner.runtime.live()?,
                self.inner.reference,
                corners[0].0,
                corners[0].1,
                corners[1].0,
                corners[1].1,
                corners[2].0,
                corners[2].1,
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// An ellipse with two radii, turned clockwise by `angle` degrees.
    pub fn draw_ellipse(
        &self,
        center: (i32, i32),
        radii: (i32, i32),
        angle: f64,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_ellipse(
                self.inner.runtime.live()?,
                self.inner.reference,
                center.0,
                center.1,
                radii.0,
                radii.1,
                angle,
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// A polygon with 3..=256 points. Its edges must not touch or cross.
    pub fn draw_polygon(
        &self,
        points: &[(i32, i32)],
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        let copied = crate::graphic::native_points(points)?;
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_polygon(
                self.inner.runtime.live()?,
                self.inner.reference,
                copied.as_ptr(),
                points.len(),
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// Connected lines through 2..=256 points. They can cross.
    pub fn draw_polyline(
        &self,
        points: &[(i32, i32)],
        closed: bool,
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        let copied = crate::graphic::native_points(points)?;
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_polyline(
                self.inner.runtime.live()?,
                self.inner.reference,
                copied.as_ptr(),
                points.len(),
                closed.into(),
                thickness,
                color,
            )
        })
    }
    /// A curved line. `angles` is start and sweep in degrees; positive is clockwise.
    pub fn draw_arc(
        &self,
        center: (i32, i32),
        radius: i32,
        angles: (f64, f64),
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_arc(
                self.inner.runtime.live()?,
                self.inner.reference,
                center.0,
                center.1,
                radius,
                angles.0,
                angles.1,
                thickness,
                color,
            )
        })
    }
    /// A circle sector. `angles` is start and sweep in degrees; positive is clockwise.
    pub fn draw_sector(
        &self,
        center: (i32, i32),
        radius: i32,
        angles: (f64, f64),
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_sector(
                self.inner.runtime.live()?,
                self.inner.reference,
                center.0,
                center.1,
                radius,
                angles.0,
                angles.1,
                style.filled(),
                style.thickness(),
                color,
            )
        })
    }
    /// A curve through three (quadratic) or four (cubic) points, with both ends.
    pub fn draw_bezier(
        &self,
        points: &[(i32, i32)],
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        let copied = crate::graphic::native_points(points)?;
        // SAFETY: live owner-thread context; C checks and copies the values.
        result(unsafe {
            sys::mv_process_draw_bezier(
                self.inner.runtime.live()?,
                self.inner.reference,
                copied.as_ptr(),
                points.len(),
                thickness,
                color,
            )
        })
    }
    /// Copy text into the native list. Embedded NUL bytes are rejected.
    pub fn draw_text(
        &self,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
    ) -> Result<(), Error> {
        self.draw_text_aligned(text, position, size, color, TextAlignment::Left)
    }

    /// Append built-in text anchored horizontally at `position.0`.
    pub fn draw_text_aligned(
        &self,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
        alignment: TextAlignment,
    ) -> Result<(), Error> {
        let text = CString::new(text).map_err(|_| Error::InvalidArgument)?;
        // SAFETY: C copies the borrowed C string before return.
        result(unsafe {
            sys::mv_process_draw_text_aligned(
                self.inner.runtime.live()?,
                self.inner.reference,
                text.as_ptr(),
                position.0,
                position.1,
                size,
                alignment.native(),
                color,
            )
        })
    }

    /// Append custom font text in size 1..=1024. The command keeps the font
    /// and its window alive through sleep or freeze until the queue is cleared.
    #[cfg(feature = "graphics")]
    pub fn draw_text_with_font(
        &self,
        font: &crate::font::Font,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
        alignment: TextAlignment,
    ) -> Result<(), Error> {
        let text = CString::new(text).map_err(|_| Error::InvalidArgument)?;
        let ctx = self.inner.runtime.live()?;
        let owner = Box::into_raw(Box::new(font.clone()));
        // SAFETY: C retains the font and takes the boxed owner on success.
        let status = unsafe {
            sys::graphics::mv_process_draw_text_font_owned(
                ctx,
                self.inner.reference,
                text.as_ptr(),
                position.0,
                position.1,
                size,
                alignment.native(),
                color,
                font.native(),
                owner.cast(),
                Some(crate::text::release_text_owner::<crate::font::Font>),
            )
        };
        if let Err(error) = result(status) {
            // SAFETY: on failure C leaves ownership with this caller.
            unsafe { drop(Box::from_raw(owner)) };
            return Err(error);
        }
        Ok(())
    }

    pub fn draw_count(&self) -> Result<usize, Error> {
        let mut count = 0;
        // SAFETY: distinct output; C validates the context-bound identity.
        result(unsafe {
            sys::mv_process_draw_count(self.inner.runtime.live()?, self.inner.reference, &mut count)
        })?;
        Ok(count)
    }
    /// Release commands now. Actual future polls also clear the previous list.
    pub fn clear_draw_commands(&self) -> Result<(), Error> {
        // SAFETY: owner-thread context; native cleanup releases each owner once.
        result(unsafe {
            sys::mv_process_draw_clear(self.inner.runtime.live()?, self.inner.reference)
        })
    }
}

impl crate::ProcessContext {
    pub fn draw_text(
        &self,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_text(text, position, size, color)
    }

    pub fn draw_text_aligned(
        &self,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
        alignment: TextAlignment,
    ) -> Result<(), Error> {
        self.current
            .draw_text_aligned(text, position, size, color, alignment)
    }

    #[cfg(feature = "graphics")]
    pub fn draw_text_with_font(
        &self,
        font: &crate::font::Font,
        text: &str,
        position: (i32, i32),
        size: i32,
        color: Color,
        alignment: TextAlignment,
    ) -> Result<(), Error> {
        self.current
            .draw_text_with_font(font, text, position, size, color, alignment)
    }

    pub fn draw_box(
        &self,
        position: (i32, i32),
        size: (i32, i32),
        filled: bool,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_box(position, size, filled, color)
    }

    pub fn draw_circle(
        &self,
        center: (i32, i32),
        radius: i32,
        filled: bool,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_circle(center, radius, filled, color)
    }
    pub fn draw_point(&self, position: (i32, i32), color: Color) -> Result<(), Error> {
        self.current.draw_point(position, color)
    }
    pub fn draw_line(
        &self,
        from: (i32, i32),
        to: (i32, i32),
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_line(from, to, thickness, color)
    }
    pub fn draw_rect(
        &self,
        position: (i32, i32),
        size: (i32, i32),
        radius: f64,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_rect(position, size, radius, style, color)
    }
    pub fn draw_circle_styled(
        &self,
        center: (i32, i32),
        radius: i32,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current
            .draw_circle_styled(center, radius, style, color)
    }
    pub fn draw_triangle(
        &self,
        corners: [(i32, i32); 3],
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_triangle(corners, style, color)
    }
    pub fn draw_ellipse(
        &self,
        center: (i32, i32),
        radii: (i32, i32),
        angle: f64,
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current
            .draw_ellipse(center, radii, angle, style, color)
    }
    pub fn draw_polygon(
        &self,
        points: &[(i32, i32)],
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_polygon(points, style, color)
    }
    pub fn draw_polyline(
        &self,
        points: &[(i32, i32)],
        closed: bool,
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_polyline(points, closed, thickness, color)
    }
    pub fn draw_arc(
        &self,
        center: (i32, i32),
        radius: i32,
        angles: (f64, f64),
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        self.current
            .draw_arc(center, radius, angles, thickness, color)
    }
    pub fn draw_sector(
        &self,
        center: (i32, i32),
        radius: i32,
        angles: (f64, f64),
        style: Style,
        color: Color,
    ) -> Result<(), Error> {
        self.current
            .draw_sector(center, radius, angles, style, color)
    }
    pub fn draw_bezier(
        &self,
        points: &[(i32, i32)],
        thickness: f64,
        color: Color,
    ) -> Result<(), Error> {
        self.current.draw_bezier(points, thickness, color)
    }
}
