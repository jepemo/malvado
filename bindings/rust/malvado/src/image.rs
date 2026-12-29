// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Owned native images retain their window and any queued frame uses.
use crate::{
    Error,
    drawing::{Rectangle, valid},
    engine::result,
    window::{Color, Frame, Window},
};
use malvado_sys::graphics as ffi;
use std::{ffi::CStr, path::Path, ptr::NonNull, rc::Rc};

/// Position uses double-precision pixels. Pivot uses pixels; rotation is clockwise and scale is positive.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Transform {
    pub position: (f64, f64),
    pub pivot: (f32, f32),
    pub scale: f32,
    pub rotation: f32,
}
impl Default for Transform {
    fn default() -> Self {
        Self {
            position: (0.0, 0.0),
            pivot: (0.0, 0.0),
            scale: 1.0,
            rotation: 0.0,
        }
    }
}
impl Transform {
    fn native(self) -> ffi::MvImageTransform {
        ffi::MvImageTransform {
            x: self.position.0,
            y: self.position.1,
            pivot_x: self.pivot.0,
            pivot_y: self.pivot.1,
            scale: self.scale,
            rotation: self.rotation,
        }
    }
}
/// Encoded file formats for [`Image::encode`].
#[non_exhaustive]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ImageFormat {
    Png,
}
/// How [`Image::blit`] combines pixels.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum BlitMode {
    /// Draw the source over the destination.
    #[default]
    Alpha,
    /// Copy all four channels, also from transparent pixels.
    Replace,
}
/// Options for [`Image::blit`]. The defaults draw the whole source at (0, 0).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Blit {
    pub position: (i32, i32),
    /// Source region. `None` selects the whole image.
    pub source: Option<Rectangle>,
    pub mode: BlitMode,
}
/// Clone shares this owned reference, also for a mutable image. Use
/// [`Image::deep_copy`] for independent pixels. Native loads also use the C
/// path cache. Neither operation copies pixels or creates another texture.
#[derive(Clone)]
pub struct Image {
    inner: Rc<Inner>,
}
struct Inner {
    native: NonNull<ffi::MvImage>,
    window: Rc<Window>,
}
impl Image {
    pub fn load(window: Rc<Window>, path: impl AsRef<Path>) -> Result<Self, Error> {
        let path = crate::native_path::native_path(path.as_ref())?;
        // SAFETY: retained owner-thread window; native load copies the path and
        // returns one owned reference, including for an existing cached image.
        let native = unsafe { ffi::mv_image_load(path.as_ptr()) };
        Self::owned(native, window)
    }
    /// Decode PNG bytes through the native backend without a path cache.
    /// Input is borrowed only during this call; the image retains its window.
    pub fn from_png(window: Rc<Window>, bytes: &[u8]) -> Result<Self, Error> {
        // SAFETY: live owner-thread window and a borrowed complete byte slice.
        Self::owned(
            unsafe { ffi::mv_image_from_png(bytes.as_ptr(), bytes.len()) },
            window,
        )
    }
    /// Decode indexed PNG bytes using `source` as their original palette.
    /// The image retains `source` as its live default palette.
    /// Invalid pixel or palette data returns `Error::InvalidArgument` without
    /// the pixel coordinates reported by the native diagnostic buffer.
    pub fn from_indexed_png(
        window: Rc<Window>,
        bytes: &[u8],
        source: &crate::Palette,
    ) -> Result<Self, Error> {
        let mut native = std::ptr::null_mut();
        // SAFETY: the byte slice and palette remain live for the complete call;
        // native decodes the bytes and retains its own reference to the palette.
        let status = unsafe {
            ffi::mv_image_from_indexed_png(
                bytes.as_ptr(),
                bytes.len(),
                source.native(),
                &mut native,
                std::ptr::null_mut(),
                0,
            )
        };
        result(status)?;
        Self::owned(native, window)
    }
    /// Copy packed RGBA bytes into a native texture. No caller buffer is retained.
    pub fn from_rgba(
        window: Rc<Window>,
        width: i32,
        height: i32,
        pixels: &[u8],
    ) -> Result<Self, Error> {
        if !(1..=8192).contains(&width)
            || !(1..=8192).contains(&height)
            || pixels.len() < width as usize * height as usize * 4
        {
            return Err(Error::InvalidArgument);
        }
        // SAFETY: positive bounded dimensions, sufficient bytes and live window.
        Self::owned(
            unsafe { ffi::mv_image_from_rgba(width, height, pixels.as_ptr(), pixels.len()) },
            window,
        )
    }
    fn owned(native: *mut ffi::MvImage, window: Rc<Window>) -> Result<Self, Error> {
        Ok(Self {
            inner: Rc::new(Inner {
                native: NonNull::new(native)
                    .ok_or(Error::Platform("image load or creation failed"))?,
                window,
            }),
        })
    }
    pub(crate) fn native(&self) -> *mut ffi::MvImage {
        self.inner.native.as_ptr()
    }
    /// Select the complete image with a finite fractional pixel pivot.
    /// Invalid pivots return InvalidArgument; success shares the image owner.
    #[cfg(feature = "assets")]
    pub fn sprite(&self, pivot: (f64, f64)) -> Result<crate::atlas::SpriteImage, Error> {
        crate::collision::Shape::sprite(self.size(), pivot)?;
        Ok(crate::atlas::SpriteImage::whole(self.clone(), pivot))
    }
    pub fn size(&self) -> (i32, i32) {
        // SAFETY: the shared owner retains both native image and its window.
        unsafe {
            (
                ffi::mv_image_width(self.inner.native.as_ptr()),
                ffi::mv_image_height(self.inner.native.as_ptr()),
            )
        }
    }
}
fn native_region(area: Rectangle) -> ffi::MvImageRegion {
    ffi::MvImageRegion {
        x: area.x,
        y: area.y,
        width: area.width,
        height: area.height,
    }
}
/// Mutable images keep their pixels in CPU memory. Every clone and every
/// process that draws the image shows an edit at its next draw. An edit during
/// an active frame returns `Error::Busy`. A read or an edit of an image that is
/// not mutable returns `Error::InvalidArgument`. Coordinates start at the top
/// left. Pixel bytes are packed RGBA rows with straight alpha.
impl Image {
    /// Create a mutable image with one color. Each side is 1 to 8192 pixels. A
    /// device that supports only smaller textures returns an error.
    pub fn create(
        window: Rc<Window>,
        width: i32,
        height: i32,
        color: Color,
    ) -> Result<Self, Error> {
        // SAFETY: live owner-thread window and an initialized output.
        Self::created(window, |out| unsafe {
            ffi::mv_image_create(width, height, color, out)
        })
    }
    /// Decode PNG bytes into an independent mutable image.
    pub fn mutable_from_png(window: Rc<Window>, bytes: &[u8]) -> Result<Self, Error> {
        // SAFETY: live owner-thread window and a borrowed complete byte slice.
        Self::created(window, |out| unsafe {
            ffi::mv_image_mutable_from_png(bytes.as_ptr(), bytes.len(), out)
        })
    }
    /// Copy the pixels to a new mutable image. `clone` shares them instead.
    /// A source that is not mutable needs a slow read from the GPU.
    pub fn deep_copy(&self) -> Result<Self, Error> {
        // SAFETY: live shared image and an initialized output.
        Self::created(self.inner.window.clone(), |out| unsafe {
            ffi::mv_image_clone(self.native(), out)
        })
    }
    /// Copy one region to a new mutable image.
    pub fn crop(&self, region: Rectangle) -> Result<Self, Error> {
        // SAFETY: live shared image, copied geometry and an initialized output.
        Self::created(self.inner.window.clone(), |out| unsafe {
            ffi::mv_image_crop(self.native(), native_region(region), out)
        })
    }
    fn created(
        window: Rc<Window>,
        create: impl FnOnce(*mut *mut ffi::MvImage) -> std::ffi::c_int,
    ) -> Result<Self, Error> {
        let mut native = std::ptr::null_mut();
        result(create(&mut native))?;
        Self::owned(native, window)
    }
    pub fn is_mutable(&self) -> bool {
        // SAFETY: live shared image.
        unsafe { ffi::mv_image_is_mutable(self.native()) != 0 }
    }
    pub fn get_pixel(&self, x: i32, y: i32) -> Result<Color, Error> {
        let mut color = Color::rgba(0, 0, 0, 0);
        // SAFETY: live shared image and an initialized output.
        result(unsafe { ffi::mv_image_get_pixel(self.native(), x, y, &mut color) })?;
        Ok(color)
    }
    pub fn set_pixel(&self, x: i32, y: i32, color: Color) -> Result<(), Error> {
        // SAFETY: live shared image on its owner thread.
        result(unsafe { ffi::mv_image_set_pixel(self.native(), x, y, color) })
    }
    /// Replace all pixels, including alpha.
    pub fn clear(&self, color: Color) -> Result<(), Error> {
        // SAFETY: live shared image on its owner thread.
        result(unsafe { ffi::mv_image_clear(self.native(), color) })
    }
    /// Replace the pixels of one region, including alpha.
    pub fn fill(&self, color: Color, region: Rectangle) -> Result<(), Error> {
        // SAFETY: live shared image on its owner thread and copied geometry.
        result(unsafe { ffi::mv_image_fill(self.native(), native_region(region), color) })
    }
    /// Copy pixel bytes. `None` selects the whole image.
    pub fn get_pixels(&self, region: Option<Rectangle>) -> Result<Vec<u8>, Error> {
        // Check the image and the region before allocating memory for the pixels.
        // The 8192-pixel limit of a mutable image keeps the size in range.
        if !self.is_mutable() {
            return Err(Error::InvalidArgument);
        }
        let region = self.region(region);
        // SAFETY: live shared image and copied geometry.
        valid(unsafe {
            ffi::mv_image_region_valid(self.native(), region, Transform::default().native())
        })?;
        let length = region.width as usize * region.height as usize * 4;
        let mut pixels = Vec::new();
        pixels
            .try_reserve_exact(length)
            .map_err(|_| Error::OutOfMemory)?;
        pixels.resize(length, 0);
        // SAFETY: live shared image and exactly `length` writable bytes.
        result(unsafe {
            ffi::mv_image_get_pixels(self.native(), region, pixels.as_mut_ptr(), length)
        })?;
        Ok(pixels)
    }
    /// Replace pixels from exactly `width * height * 4` bytes. `None` selects
    /// the whole image.
    pub fn set_pixels(&self, pixels: &[u8], region: Option<Rectangle>) -> Result<(), Error> {
        // SAFETY: live shared image and a borrowed complete byte slice.
        result(unsafe {
            ffi::mv_image_set_pixels(
                self.native(),
                self.region(region),
                pixels.as_ptr(),
                pixels.len(),
            )
        })
    }
    /// Draw `source` into this mutable image. Pixels outside this image are
    /// skipped. Both images can be the same image.
    pub fn blit(&self, source: &Image, options: Blit) -> Result<(), Error> {
        // C reads a zero region as the whole image, so reject it here.
        if options
            .source
            .is_some_and(|area| area.width < 1 || area.height < 1)
        {
            return Err(Error::InvalidArgument);
        }
        let options = ffi::MvImageBlit {
            x: options.position.0,
            y: options.position.1,
            source: source.region(options.source),
            mode: match options.mode {
                BlitMode::Alpha => ffi::MV_IMAGE_BLIT_ALPHA,
                BlitMode::Replace => ffi::MV_IMAGE_BLIT_REPLACE,
            },
        };
        // SAFETY: live shared images on their owner thread and copied options.
        result(unsafe { ffi::mv_image_blit(self.native(), source.native(), &options) })
    }
    /// Return the image as encoded bytes, without file system access. A large
    /// image can take longer than one frame.
    pub fn encode(&self, format: ImageFormat) -> Result<Vec<u8>, Error> {
        struct NativeBytes(*mut u8);
        impl Drop for NativeBytes {
            fn drop(&mut self) {
                // SAFETY: bytes from mv_image_encode or null, freed once.
                unsafe { ffi::mv_image_bytes_free(self.0) }
            }
        }
        let format = match format {
            ImageFormat::Png => ffi::MV_IMAGE_FORMAT_PNG,
        };
        let mut bytes = NativeBytes(std::ptr::null_mut());
        let mut length = 0;
        // SAFETY: live shared image and initialized outputs.
        result(unsafe { ffi::mv_image_encode(self.native(), format, &mut bytes.0, &mut length) })?;
        let mut owned = Vec::new();
        owned
            .try_reserve_exact(length)
            .map_err(|_| Error::OutOfMemory)?;
        // SAFETY: success returns `length` readable bytes that the guard owns.
        owned.extend_from_slice(unsafe { std::slice::from_raw_parts(bytes.0, length) });
        Ok(owned)
    }
    /// Write a PNG file and replace an old file in one step. The name must end
    /// in `.png`. A relative path uses the current directory, never the asset or
    /// storage directories. A missing folder returns `Error::NotFound`. An
    /// encoder or file system failure returns `Error::Platform` with the reason.
    pub fn save(&self, path: impl AsRef<Path>) -> Result<(), Error> {
        let path = crate::native_path::native_path(path.as_ref())?;
        let mut reason = std::ptr::null();
        // SAFETY: live shared image, a live C string and an initialized output.
        let status = unsafe { ffi::mv_image_save(self.native(), path.as_ptr(), &mut reason) };
        if status == malvado_sys::MV_IO_ERROR && !reason.is_null() {
            // SAFETY: a failure stores a pointer to static native text.
            let reason: &'static CStr = unsafe { CStr::from_ptr(reason) };
            return Err(Error::Platform(
                reason.to_str().unwrap_or("could not save the image"),
            ));
        }
        result(status)
    }
    fn region(&self, region: Option<Rectangle>) -> ffi::MvImageRegion {
        let (width, height) = self.size();
        native_region(region.unwrap_or(Rectangle {
            x: 0,
            y: 0,
            width,
            height,
        }))
    }
}
impl Drop for Inner {
    fn drop(&mut self) {
        // SAFETY: release exactly the reference acquired by create/load, before
        // this inner value drops its window owner. Frame clones delay this drop.
        unsafe {
            ffi::mv_image_destroy(self.native.as_ptr());
        }
    }
}
impl Frame<'_> {
    /// Queue a full image. Keep its owned data until this frame has finished.
    pub fn image(&self, image: &Image, position: (i32, i32)) -> Result<(), Error> {
        self.retain_image(image)?;
        // SAFETY: frame retention keeps texture and window live until EndDrawing.
        unsafe {
            ffi::mv_image_draw(image.inner.native.as_ptr(), position.0, position.1);
        }
        Ok(())
    }
    pub fn image_region(
        &self,
        image: &Image,
        area: Rectangle,
        transform: Transform,
    ) -> Result<(), Error> {
        if !std::ptr::eq(self.window, image.inner.window.as_ref()) {
            return Err(Error::ForeignContext);
        }
        let region = native_region(area);
        let transform = transform.native();
        // SAFETY: immutable image and copied geometry; reject before retention.
        valid(unsafe {
            ffi::mv_image_region_valid(image.inner.native.as_ptr(), region, transform)
        })?;
        self.retain_image(image)?;
        // SAFETY: retained image, validated immutable geometry and live frame.
        valid(unsafe { ffi::mv_image_draw_region(image.inner.native.as_ptr(), region, transform) })
    }
    fn retain_image(&self, image: &Image) -> Result<(), Error> {
        if !std::ptr::eq(self.window, image.inner.window.as_ref()) {
            return Err(Error::ForeignContext);
        }
        self.images.borrow_mut().push(image.clone());
        Ok(())
    }
}
#[cfg(feature = "assets")]
impl From<crate::atlas::Region> for Rectangle {
    fn from(region: crate::atlas::Region) -> Self {
        Self {
            x: region.x,
            y: region.y,
            width: region.width,
            height: region.height,
        }
    }
}
/// Images and native cleanup stay on the window owner thread.
/// ```compile_fail
/// use malvado::image::Image;
/// fn invalid(image: Image) { std::thread::spawn(move || drop(image)); }
/// ```
mod ownership_contract {}

impl crate::Handle {
    /// Append an image region. Native storage retains its texture; the boxed
    /// Rust image also keeps the window alive until clear or process cleanup.
    pub fn draw_image_region(
        &self,
        image: &Image,
        region: Rectangle,
        transform: Transform,
    ) -> Result<(), Error> {
        let ctx = self.inner.runtime.live()?;
        let owner = Box::into_raw(Box::new(image.clone()));
        // SAFETY: live owner-thread objects; C validates region/transform and
        // takes the boxed owner only on success.
        let status = unsafe {
            ffi::mv_process_draw_image_region_owned(
                ctx,
                self.inner.reference,
                image.native(),
                native_region(region),
                transform.native(),
                owner.cast(),
                Some(release_command_image),
            )
        };
        if let Err(error) = result(status) {
            // SAFETY: native failure leaves the boxed image with this caller.
            unsafe {
                drop(Box::from_raw(owner));
            }
            return Err(error);
        }
        Ok(())
    }
}
unsafe extern "C" fn release_command_image(owner: *mut std::ffi::c_void) {
    // SAFETY: native cleanup releases the Box exactly once. Containment keeps
    // any destructor panic from unwinding through the C command cleanup.
    let _ = crate::task::contain(|| unsafe {
        drop(Box::from_raw(owner.cast::<Image>()));
    });
}

impl crate::Game {
    /// Load a PNG relative to this game's current asset directory.
    pub fn load_image(&self, window: Rc<Window>, path: impl AsRef<Path>) -> Result<Image, Error> {
        Image::load(window, self.resolve_asset_path(path)?)
    }

    /// Load a PNG from this game's asset directory into a mutable image. Each
    /// call returns independent pixels. Files are limited to 64 MiB.
    pub fn load_mutable_image(
        &self,
        window: Rc<Window>,
        path: impl AsRef<Path>,
    ) -> Result<Image, Error> {
        Image::mutable_from_png(window, &self.asset_read(path)?)
    }

    /// Load indexed PNG bytes relative to this game's current asset directory.
    #[cfg(feature = "assets")]
    pub fn load_indexed_image(
        &self,
        window: Rc<Window>,
        path: impl AsRef<Path>,
        source: &crate::Palette,
    ) -> Result<Image, Error> {
        let bytes = self.asset_read(path)?;
        Image::from_indexed_png(window, &bytes, source)
    }
}

impl crate::ProcessContext {
    /// Load a PNG from the game's asset directory into the managed window.
    pub fn load_image(&self, path: impl AsRef<Path>) -> Result<Image, Error> {
        let path = self
            .current
            .inner
            .runtime
            .resolve_asset_path(path.as_ref())?;
        Image::load(self.window()?, path)
    }

    /// Load a PNG as [`crate::Game::load_mutable_image`] does, in the managed window.
    pub fn load_mutable_image(&self, path: impl AsRef<Path>) -> Result<Image, Error> {
        let bytes = self.current.inner.runtime.asset_read(path.as_ref())?;
        Image::mutable_from_png(self.window()?, &bytes)
    }
}
