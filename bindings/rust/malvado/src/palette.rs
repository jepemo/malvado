// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Owned, mutable color palettes. A palette is local to its creating thread.
use crate::{Error, graphic::Color};
use malvado_sys as sys;
use std::{marker::PhantomData, rc::Rc};

/// A native palette with independent owned storage. It cannot be sent or shared
/// between threads. Use [`Palette::try_clone`] to make an independent copy.
pub struct Palette {
    native: *mut sys::MvPalette,
    _thread: PhantomData<Rc<()>>,
}

fn checked(result: i32) -> Result<(), Error> {
    sys::check_abi().map_err(Error::Abi)?;
    match result {
        sys::MV_OK => Ok(()),
        sys::MV_INVALID_ARGUMENT => Err(Error::InvalidArgument),
        sys::MV_OUT_OF_MEMORY => Err(Error::OutOfMemory),
        sys::MV_NOT_FOUND => Err(Error::NotFound),
        sys::MV_OVERFLOW => Err(Error::Overflow),
        other => Err(Error::UnexpectedNative(other)),
    }
}

impl Palette {
    #[cfg(all(feature = "graphics", feature = "assets"))]
    pub(crate) fn from_borrowed(native: *mut sys::MvPalette) -> Result<Self, Error> {
        if native.is_null() {
            return Err(Error::InvalidArgument);
        }
        // SAFETY: caller received a live borrowed palette and retain creates
        // this wrapper's independent owning reference.
        checked(unsafe { sys::mv_palette_retain(native) })?;
        Ok(Self {
            native,
            _thread: PhantomData,
        })
    }

    #[cfg(feature = "graphics")]
    pub(crate) fn native(&self) -> *mut sys::MvPalette {
        self.native
    }

    /// Copy 1..=256 colors into a new palette.
    pub fn new(colors: &[Color]) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let mut native = std::ptr::null_mut();
        // SAFETY: the slice stays live for this call and native copies its values.
        checked(unsafe { sys::mv_palette_create(colors.as_ptr(), colors.len(), &mut native) })?;
        Ok(Self {
            native,
            _thread: PhantomData,
        })
    }

    pub fn size(&self) -> Result<usize, Error> {
        let mut size = 0;
        // SAFETY: self owns a live native palette and output is initialized.
        checked(unsafe { sys::mv_palette_size(self.native, &mut size) })?;
        Ok(size)
    }

    /// Read one color by its zero-based index.
    pub fn get(&self, index: usize) -> Result<Color, Error> {
        let mut color = Color::default();
        // SAFETY: self owns a live native palette and output is initialized.
        checked(unsafe { sys::mv_palette_get(self.native, index, &mut color) })?;
        Ok(color)
    }

    pub fn set(&mut self, index: usize, color: Color) -> Result<(), Error> {
        // SAFETY: self owns a live mutable palette on this thread.
        checked(unsafe { sys::mv_palette_set(self.native, index, color) })
    }

    /// Return an owned snapshot. Later palette edits do not change this vector.
    pub fn colors(&self) -> Result<Vec<Color>, Error> {
        let mut colors = vec![Color::default(); self.size()?];
        // SAFETY: vector has exactly the required writable capacity.
        checked(unsafe { sys::mv_palette_copy(self.native, colors.as_mut_ptr(), colors.len()) })?;
        Ok(colors)
    }

    /// Create independent native storage; this type intentionally has no Clone.
    pub fn try_clone(&self) -> Result<Self, Error> {
        let mut native = std::ptr::null_mut();
        // SAFETY: self is live and native creates an independent owning handle.
        checked(unsafe { sys::mv_palette_clone(self.native, &mut native) })?;
        Ok(Self {
            native,
            _thread: PhantomData,
        })
    }

    /// Find the color with the nearest RGB channels. Alpha is ignored. Equal
    /// distances resolve to the lowest palette index.
    pub fn find(&self, color: Color) -> Result<usize, Error> {
        let mut index = 0;
        // SAFETY: self is live and output is initialized.
        match unsafe { sys::mv_palette_find(self.native, color, &mut index) } {
            sys::MV_OK => Ok(index),
            result => {
                checked(result)?;
                unreachable!()
            }
        }
    }

    /// Rotate an inclusive, zero-based range by signed positions.
    pub fn rotate(&mut self, first: usize, last: usize, steps: i64) -> Result<(), Error> {
        // SAFETY: self owns a live mutable palette on this thread.
        checked(unsafe { sys::mv_palette_rotate(self.native, first, last, steps) })
    }
}

impl Drop for Palette {
    fn drop(&mut self) {
        if !self.native.is_null() {
            // SAFETY: this wrapper owns exactly one native reference.
            let _ = unsafe { sys::mv_palette_release(self.native) };
            self.native = std::ptr::null_mut();
        }
    }
}
