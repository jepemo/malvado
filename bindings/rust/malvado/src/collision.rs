// Malvado 2; SPDX-License-Identifier: Apache-2.0
//! Native collision math and owned rectangular worlds. These explicit shape/value
//! operations share native primitive-graph collider selection and transforms.
use crate::engine::{acquire, collect_native, result};
use crate::{Error, Game, Handle};
use malvado_sys as sys;
use std::marker::PhantomData;
use std::ptr::NonNull;
use std::rc::Rc;

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Rect {
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}
impl Rect {
    fn native(self) -> sys::MvRect {
        sys::MvRect {
            x: self.x,
            y: self.y,
            width: self.width,
            height: self.height,
        }
    }
    pub fn overlaps(self, other: Self) -> Result<bool, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: copied values only; native math validates geometry.
        predicate(unsafe { sys::mv_rect_overlaps(self.native(), other.native()) })
    }
    pub fn contains(self, x: f64, y: f64) -> Result<bool, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: copied values only; no native ownership or context.
        predicate(unsafe { sys::mv_rect_contains(self.native(), x, y) })
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Transform {
    pub x: f64,
    pub y: f64,
    pub angle: f64,
    pub scale: f64,
}
impl Default for Transform {
    fn default() -> Self {
        Self {
            x: 0.0,
            y: 0.0,
            angle: 0.0,
            scale: 1.0,
        }
    }
}
impl Transform {
    pub(crate) fn native(self) -> sys::MvCollisionTransform {
        sys::MvCollisionTransform {
            x: self.x,
            y: self.y,
            angle: self.angle,
            scale: self.scale,
        }
    }
}

#[derive(Clone, Copy, Debug)]
pub struct Shape {
    pub(crate) native: sys::MvCollisionShape,
}
impl Shape {
    pub fn contains(self, point: impl Into<Point>, at: Transform) -> Result<bool, Error> {
        // SAFETY: copied inputs; native code validates the geometry.
        predicate(unsafe {
            sys::mv_collision_contains(self.native, at.native(), point.into().native())
        })
    }

    pub fn raycast(
        self,
        from: impl Into<Point>,
        to: impl Into<Point>,
        at: Transform,
    ) -> Result<Option<RayHit>, Error> {
        let mut hit = sys::MvCollisionRayHit::default();
        // SAFETY: copied inputs and exclusive output.
        let found = predicate(unsafe {
            sys::mv_collision_raycast(
                self.native,
                at.native(),
                from.into().native(),
                to.into().native(),
                &mut hit,
            )
        })?;
        Ok(found.then(|| hit.into()))
    }
    /// Local cropped sprite geometry. Pivots may be outside the image.
    /// Importers supply pivots already adjusted for trim. No image is retained.
    pub fn sprite(size: (i32, i32), pivot: (f64, f64)) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let mut native = sys::MvCollisionShape::default();
        // SAFETY: exclusive output and copied geometry, no retention.
        let valid =
            unsafe { sys::mv_graphic_sprite(size.0, size.1, pivot.0, pivot.1, &mut native) };
        if valid != 1 {
            return Err(Error::InvalidArgument);
        }
        Self::validated(native)
    }

    pub fn circle(radius: f64) -> Result<Self, Error> {
        Self::validated(sys::MvCollisionShape {
            kind: sys::MV_COLLISION_CIRCLE,
            radius,
            ..Default::default()
        })
    }
    pub fn rectangle(width: f64, height: f64) -> Result<Self, Error> {
        Self::validated(sys::MvCollisionShape {
            kind: sys::MV_COLLISION_RECT,
            width,
            height,
            ..Default::default()
        })
    }
    pub fn with_offset(self, x: f64, y: f64) -> Result<Self, Error> {
        Self::validated(sys::MvCollisionShape {
            offset_x: x,
            offset_y: y,
            ..self.native
        })
    }
    pub(crate) fn validated(native: sys::MvCollisionShape) -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        let shape = Self { native };
        shape.overlaps(Transform::default(), shape, Transform::default())?;
        Ok(shape)
    }
    pub fn overlaps(
        self,
        transform: Transform,
        other: Self,
        other_transform: Transform,
    ) -> Result<bool, Error> {
        // SAFETY: a Shape can only be built after ABI validation; native math
        // validates transforms and uses the copied values without retention.
        predicate(unsafe {
            sys::mv_collision_overlap(
                self.native,
                transform.native(),
                other.native,
                other_transform.native(),
            )
        })
    }
}
fn predicate(status: i32) -> Result<bool, Error> {
    match status {
        0 => Ok(false),
        1 => Ok(true),
        _ => Err(Error::InvalidArgument),
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Point {
    pub x: f64,
    pub y: f64,
}
impl From<(f64, f64)> for Point {
    fn from((x, y): (f64, f64)) -> Self {
        Self { x, y }
    }
}
impl Point {
    fn native(self) -> sys::MvCollisionPoint {
        sys::MvCollisionPoint {
            x: self.x,
            y: self.y,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RayHit {
    pub point: Point,
    pub normal_x: f64,
    pub normal_y: f64,
    pub distance: f64,
    pub fraction: f64,
}
impl From<sys::MvCollisionRayHit> for RayHit {
    fn from(hit: sys::MvCollisionRayHit) -> Self {
        Self {
            point: (hit.point_x, hit.point_y).into(),
            normal_x: hit.normal_x,
            normal_y: hit.normal_y,
            distance: hit.distance,
            fraction: hit.fraction,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct WorldRayHit {
    pub id: usize,
    pub hit: RayHit,
}

pub struct ProcessRayHit {
    pub process: Handle,
    pub hit: RayHit,
}

#[derive(Clone, Copy, Default)]
pub struct ProcessFilter<'a> {
    pub type_id: u64,
    pub exclude: Option<&'a Handle>,
}
impl ProcessFilter<'_> {
    fn native(self) -> sys::MvCollisionFilter {
        sys::MvCollisionFilter {
            type_id: self.type_id,
            exclude: self.exclude.map(|p| p.inner.reference).unwrap_or_default(),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct WorldRect {
    pub id: usize,
    pub rect: Rect,
}

#[derive(Clone, Copy, Debug, Default)]
pub struct RectUpdate {
    pub x: Option<f64>,
    pub y: Option<f64>,
    pub width: Option<f64>,
    pub height: Option<f64>,
}

impl From<sys::MvRect> for Rect {
    fn from(rect: sys::MvRect) -> Self {
        Self {
            x: rect.x,
            y: rect.y,
            width: rect.width,
            height: rect.height,
        }
    }
}

impl Game {
    pub fn process_query(
        &self,
        shape: Shape,
        at: Transform,
        filter: ProcessFilter<'_>,
    ) -> Result<Vec<Handle>, Error> {
        let ctx = self.runtime.live()?;
        // SAFETY: live context and bounded outputs supplied by collect_native.
        let refs = collect_native(|out, capacity, total| unsafe {
            sys::mv_process_query(
                ctx,
                shape.native,
                at.native(),
                filter.native(),
                out,
                capacity,
                total,
            )
        })?;
        let mut handles = Vec::new();
        handles
            .try_reserve_exact(refs.len())
            .map_err(|_| Error::OutOfMemory)?;
        for r in refs {
            handles.push(acquire(&self.runtime, r.id)?);
        }
        Ok(handles)
    }

    pub fn process_raycast(
        &self,
        from: impl Into<Point>,
        to: impl Into<Point>,
        filter: ProcessFilter<'_>,
    ) -> Result<Option<ProcessRayHit>, Error> {
        let ctx = self.runtime.live()?;
        let mut process = sys::MvProcessRef::default();
        let mut hit = sys::MvCollisionRayHit::default();
        // SAFETY: live context and exclusive outputs; the filter is copied.
        let code = unsafe {
            sys::mv_process_raycast(
                ctx,
                from.into().native(),
                to.into().native(),
                filter.native(),
                &mut process,
                &mut hit,
            )
        };
        if code == sys::MV_NOT_FOUND {
            return Ok(None);
        }
        result(code)?;
        Ok(Some(ProcessRayHit {
            process: acquire(&self.runtime, process.id)?,
            hit: hit.into(),
        }))
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Sweep {
    pub hit: Option<usize>,
    pub fraction: f64,
    pub normal_x: f64,
    pub normal_y: f64,
}
impl From<sys::MvCollisionSweep> for Sweep {
    fn from(value: sys::MvCollisionSweep) -> Self {
        Self {
            hit: if value.hit == 0 { None } else { Some(value.id) },
            fraction: value.fraction,
            normal_x: value.normal_x,
            normal_y: value.normal_y,
        }
    }
}

/// Caller-owned native world. No process/graphics state is duplicated here.
/// Methods and Drop remain on the owner thread. World geometry owns its data
/// and can outlive an engine; it does not retain any engine or platform service.
pub struct World {
    native: NonNull<sys::MvCollisionWorld>,
    owner_thread: PhantomData<Rc<()>>,
}
impl World {
    pub fn raycast(
        &self,
        from: impl Into<Point>,
        to: impl Into<Point>,
    ) -> Result<Option<WorldRayHit>, Error> {
        let mut hit = sys::MvCollisionRayHit::default();
        // SAFETY: borrowed live world and exclusive hit output.
        let found = predicate(unsafe {
            sys::mv_collision_world_raycast(
                self.native.as_ptr(),
                from.into().native(),
                to.into().native(),
                &mut hit,
            )
        })?;
        Ok(found.then(|| WorldRayHit {
            id: hit.id,
            hit: hit.into(),
        }))
    }

    pub fn overlap_all(&self, shape: Shape, at: Transform) -> Result<Vec<usize>, Error> {
        collect_native(|out, capacity, total| {
            // SAFETY: borrowed live world and bounded outputs.
            let code = unsafe {
                sys::mv_collision_world_overlap_all(
                    self.native.as_ptr(),
                    shape.native,
                    at.native(),
                    out,
                    capacity,
                    total,
                )
            };
            if code == 1 {
                sys::MV_OK
            } else {
                sys::MV_INVALID_ARGUMENT
            }
        })
    }

    pub fn rects(&self) -> Result<Vec<WorldRect>, Error> {
        let records = collect_native(|out, capacity, total| {
            // SAFETY: borrowed live world and bounded outputs.
            let code = unsafe {
                sys::mv_collision_world_rects(self.native.as_ptr(), out, capacity, total)
            };
            if code == 1 {
                sys::MV_OK
            } else {
                sys::MV_INVALID_ARGUMENT
            }
        })?;
        let mut rects = Vec::new();
        rects
            .try_reserve_exact(records.len())
            .map_err(|_| Error::OutOfMemory)?;
        rects.extend(records.into_iter().map(|r| WorldRect {
            id: r.id,
            rect: r.rect.into(),
        }));
        Ok(rects)
    }

    pub fn get_rect(&self, id: usize) -> Result<Option<Rect>, Error> {
        let mut rect = sys::MvRect::default();
        // SAFETY: borrowed live world and exclusive rectangle output.
        let found = predicate(unsafe {
            sys::mv_collision_world_get_rect(self.native.as_ptr(), id, &mut rect)
        })?;
        Ok(found.then(|| rect.into()))
    }

    pub fn update_rect(&mut self, id: usize, patch: RectUpdate) -> Result<(), Error> {
        let rect = self.get_rect(id)?.ok_or(Error::NotFound)?;
        let updated = Rect {
            x: patch.x.unwrap_or(rect.x),
            y: patch.y.unwrap_or(rect.y),
            width: patch.width.unwrap_or(rect.width),
            height: patch.height.unwrap_or(rect.height),
        };
        // SAFETY: exclusive world access; native code copies and validates the rectangle.
        let found = predicate(unsafe {
            sys::mv_collision_world_update_rect(self.native.as_ptr(), id, updated.native())
        })?;
        if found { Ok(()) } else { Err(Error::NotFound) }
    }

    pub fn remove_rect(&mut self, id: usize) -> Result<bool, Error> {
        // SAFETY: exclusive world access, with an ID passed by value.
        predicate(unsafe { sys::mv_collision_world_remove_rect(self.native.as_ptr(), id) })
    }
    pub fn new() -> Result<Self, Error> {
        sys::check_abi().map_err(Error::Abi)?;
        // SAFETY: native create takes no input and returns caller ownership.
        let native =
            NonNull::new(unsafe { sys::mv_collision_world_create() }).ok_or(Error::OutOfMemory)?;
        Ok(Self {
            native,
            owner_thread: PhantomData,
        })
    }
    pub fn add_rect(&mut self, rect: Rect) -> Result<usize, Error> {
        let mut id = 0;
        // SAFETY: exclusive owned world; native copies and validates the rect.
        if unsafe { sys::mv_collision_world_add_rect(self.native.as_ptr(), rect.native(), &mut id) }
            == 1
        {
            Ok(id)
        } else {
            Err(Error::WorldInsert)
        } // C combines invalid input, OOM and limit.
    }
    pub fn query(&self, shape: Shape, transform: Transform) -> Result<Option<usize>, Error> {
        let mut id = 0;
        // SAFETY: borrowed live world and copied validated shape.
        let hit = predicate(unsafe {
            sys::mv_collision_world_query(
                self.native.as_ptr(),
                shape.native,
                transform.native(),
                &mut id,
            )
        })?;
        Ok(if hit { Some(id) } else { None })
    }
    /// Query the collider currently selected by the process, including fixed
    /// registrations. Missing/disabled selection returns None.
    pub fn query_selected(&self, process: &Handle) -> Result<Option<usize>, Error> {
        let mut id = 0;
        // SAFETY: borrowed world, live owner-thread runtime, fixed process
        // identity and valid output. Selection and geometry stay native.
        result(unsafe {
            sys::mv_process_world_query_selected(
                process.inner.runtime.live()?,
                process.inner.reference,
                self.native.as_ptr(),
                &mut id,
            )
        })?;
        Ok(if id == 0 { None } else { Some(id) })
    }
    /// Move using selected geometry.
    /// ```
    /// use malvado::{Game, collision::{World, Rect}, graphic::{Graphic, Geometry, Color}};
    /// let game = Game::new()?;
    /// let actor = game.spawn(|p| async move {loop {p.frame().await;}})?;
    /// actor.set_graphic(Graphic {geometry:Geometry::circle(1.0)?,color:Color {r:255,g:255,b:255,a:255}})?;
    /// actor.set_position(0.0, 5.0)?;
    /// let mut world = World::new()?;
    /// world.add_rect(Rect {x:10.0,y:0.0,width:10.0,height:10.0})?;
    /// assert_eq!(world.move_selected(&actor, 100.0, 0.0)?.hit, Some(1));
    /// assert_eq!(actor.position()?, (9.0, 5.0));
    /// assert_eq!(world.query_selected(&actor)?, None);
    /// # Ok::<(), malvado::Error>(())
    /// ```
    /// A fixed registration and process position
    /// translate together by the permitted displacement. Failure preserves both.
    /// No collider means free movement. Does not activate a process or retain data.
    pub fn move_selected(&self, process: &Handle, dx: f64, dy: f64) -> Result<Sweep, Error> {
        let mut out = sys::MvCollisionSweep::default();
        // SAFETY: borrowed world, checked context-bound identity and initialized
        // output; native commits process/collider destinations atomically.
        result(unsafe {
            sys::mv_process_world_move_selected(
                process.inner.runtime.live()?,
                process.inner.reference,
                self.native.as_ptr(),
                dx,
                dy,
                &mut out,
            )
        })?;
        Ok(out.into())
    }
    /// Query with the process's native position, angle and scale.
    /// None disables geometry. Registered process colliders remain separate.
    pub fn query_process(
        &self,
        process: &Handle,
        shape: Option<Shape>,
    ) -> Result<Option<usize>, Error> {
        let shape = shape.map(|s| s.native);
        let mut id = 0;
        // SAFETY: borrowed live world, owner-thread context, copied optional
        // geometry and valid output. Native checks process liveness.
        result(unsafe {
            sys::mv_process_world_query(
                process.inner.runtime.live()?,
                process.inner.reference,
                self.native.as_ptr(),
                shape.as_ref().map_or(std::ptr::null(), |s| s),
                &mut id,
            )
        })?;
        Ok(if id == 0 { None } else { Some(id) })
    }
    /// Move a live process atomically using its native visual properties.
    /// None applies free movement. Failure preserves position; collider
    /// registration stays explicit. Does not tick or activate the process.
    pub fn move_process(
        &self,
        process: &Handle,
        shape: Option<Shape>,
        dx: f64,
        dy: f64,
    ) -> Result<Sweep, Error> {
        let shape = shape.map(|s| s.native);
        let mut out = sys::MvCollisionSweep::default();
        // SAFETY: borrowed world, context-bound identity, copied optional shape
        // and initialized output. Native commits position only on success.
        result(unsafe {
            sys::mv_process_world_move(
                process.inner.runtime.live()?,
                process.inner.reference,
                self.native.as_ptr(),
                shape.as_ref().map_or(std::ptr::null(), |s| s),
                dx,
                dy,
                &mut out,
            )
        })?;
        Ok(out.into())
    }
    pub fn sweep(
        &self,
        shape: Shape,
        transform: Transform,
        dx: f64,
        dy: f64,
    ) -> Result<Sweep, Error> {
        let mut out = sys::MvCollisionSweep::default();
        // SAFETY: borrowed world, copied values and initialized output.
        if unsafe {
            sys::mv_collision_world_sweep(
                self.native.as_ptr(),
                shape.native,
                transform.native(),
                dx,
                dy,
                &mut out,
            )
        } != 1
        {
            return Err(Error::InvalidArgument);
        }
        Ok(out.into())
    }
    pub fn move_by(
        &self,
        shape: Shape,
        transform: &mut Transform,
        dx: f64,
        dy: f64,
    ) -> Result<Sweep, Error> {
        let mut native = transform.native();
        let mut out = sys::MvCollisionSweep::default();
        // SAFETY: native writes only these temporary outputs; commit on success.
        if unsafe {
            sys::mv_collision_world_move(
                self.native.as_ptr(),
                shape.native,
                &mut native,
                dx,
                dy,
                &mut out,
            )
        } != 1
        {
            return Err(Error::InvalidArgument);
        }
        *transform = Transform {
            x: native.x,
            y: native.y,
            angle: native.angle,
            scale: native.scale,
        };
        Ok(out.into())
    }
}
impl Drop for World {
    fn drop(&mut self) {
        // SAFETY: unique native world ownership is released exactly once.
        unsafe {
            sys::mv_collision_world_destroy(self.native.as_ptr());
        }
    }
}

#[cfg(feature = "graphics")]
impl crate::window::Frame<'_> {
    /// Draw this world's stored obstacle rectangles as the `world` debug layer.
    /// Enable the layer first with `Game::set_debug`; a disabled layer draws
    /// nothing and returns `false`. `None` draws in current window coordinates
    /// under the active clip/scroll scopes; a `Handle` projects and clips each
    /// obstacle through that process's camera and region like its own graph.
    /// The call is synchronous and frame-bound: the world and projection are
    /// borrowed for this call only and no pointer is retained. At most 4096
    /// obstacles are examined per call, in the world's internal order.
    pub fn debug_world(
        &self,
        engine: &crate::Game,
        world: &World,
        projection: Option<&Handle>,
    ) -> Result<bool, Error> {
        let reference = projection.map(|handle| handle.inner.reference);
        // SAFETY: frame-bound call; the live engine and borrowed world stay on
        // their owner thread and the native pass copies values only.
        let drawn = unsafe {
            sys::graphics::mv_window_draw_world(
                engine.native_context()?,
                world.native.as_ptr(),
                reference
                    .as_ref()
                    .map_or(std::ptr::null(), |r| r as *const _),
            )
        };
        Ok(drawn != 0)
    }
}

impl Handle {
    /// Bind a copied local override to current native visual properties.
    /// ```
    /// use malvado::{Game, graphic::{Graphic, Geometry, Color}};
    /// let game = Game::new()?;
    /// let a = game.spawn(|p| async move {loop {p.frame().await;}})?;
    /// let b = game.spawn(|p| async move {loop {p.frame().await;}})?;
    /// let graphic = Graphic { geometry: Geometry::circle(2.0)?, color: Color {r:255,g:255,b:255,a:255} };
    /// a.set_graphic(graphic)?;
    /// b.set_graphic(graphic)?;
    /// b.set_position(3.0, 0.0)?;
    /// assert!(a.collides_with(&b)?);
    /// a.clear_collider()?;
    /// assert!(!a.collides_with(&b)?);
    /// a.bind_collider(None)?;
    /// assert!(a.collides_with(&b)?);
    /// # Ok::<(), malvado::Error>(())
    /// ```
    /// None restores primitive graph selection. Clear disables selection;
    /// set_collider keeps an independent fixed transform instead.
    pub fn bind_collider(&self, shape: Option<Shape>) -> Result<(), Error> {
        let shape = shape.map(|s| s.native);
        // SAFETY: live owner-thread context and copied optional input. Native
        // validates selected geometry/transform before committing selection.
        result(unsafe {
            sys::mv_process_collider_bind(
                self.inner.runtime.live()?,
                self.inner.reference,
                shape.as_ref().map_or(std::ptr::null(), |shape| shape),
            )
        })
    }

    /// Register an independent fixed transform; visual property changes do not move it.
    pub fn set_collider(&self, shape: Shape, transform: Transform) -> Result<(), Error> {
        // SAFETY: context-bound live identity; native copies validated values.
        result(unsafe {
            sys::mv_process_collider_set(
                self.inner.runtime.live()?,
                self.inner.reference,
                shape.native,
                transform.native(),
            )
        })
    }
    /// Disable all collider selection until bind_collider or set_collider.
    pub fn clear_collider(&self) -> Result<(), Error> {
        // SAFETY: context bound identity, checked by native code.
        result(unsafe {
            sys::mv_process_collider_clear(self.inner.runtime.live()?, self.inner.reference)
        })
    }
    pub fn collides_with(&self, other: &Handle) -> Result<bool, Error> {
        if !Rc::ptr_eq(&self.inner.runtime, &other.inner.runtime) {
            return Err(Error::ForeignContext);
        }
        let mut overlap = 0;
        // SAFETY: both identities share a live context and output is initialized.
        result(unsafe {
            sys::mv_process_collider_test(
                self.inner.runtime.live()?,
                self.inner.reference,
                other.inner.reference,
                &mut overlap,
            )
        })?;
        Ok(overlap != 0)
    }
    pub fn first_collision(&self, type_id: u64) -> Result<Option<Handle>, Error> {
        let mut reference = sys::MvProcessRef::default();
        // SAFETY: fixed context and initialized copied identity output.
        result(unsafe {
            sys::mv_process_collider_first(
                self.inner.runtime.live()?,
                self.inner.reference,
                type_id,
                &mut reference,
            )
        })?;
        if reference.id == 0 {
            Ok(None)
        } else {
            acquire(&self.inner.runtime, reference.id).map(Some)
        }
    }
    pub fn collisions(&self, type_id: u64) -> Result<Vec<Handle>, Error> {
        let ctx = self.inner.runtime.live()?;
        // SAFETY: no callbacks or native mutations between reads; initialized
        // copied references remain local to the source's context.
        let references = collect_native(|out, capacity, total| unsafe {
            sys::mv_process_collider_find(ctx, self.inner.reference, type_id, out, capacity, total)
        })?;
        references
            .into_iter()
            .map(|r| acquire(&self.inner.runtime, r.id))
            .collect()
    }
}

/// World mutation and destruction remain on the owner thread.
/// ```compile_fail
/// let world = malvado::collision::World::new().unwrap();
/// std::thread::spawn(move || drop(world));
/// ```
mod ownership_contract {}

impl crate::ProcessContext {
    pub fn collides_with(&self, other: &Handle) -> Result<bool, Error> {
        self.current.collides_with(other)
    }

    pub fn first_collision(&self, type_id: u64) -> Result<Option<Handle>, Error> {
        self.current.first_collision(type_id)
    }

    pub fn collisions(&self, type_id: u64) -> Result<Vec<Handle>, Error> {
        self.current.collisions(type_id)
    }
}
