-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
--
-- Graphics and collision types for the Lua Language Server (LuaLS).

---@meta

---Explicit camera returned by `camera_create`.
---@class MvCamera
---@field set fun(self: MvCamera, x: number, y: number)
---@field move fun(self: MvCamera, dx: number, dy: number)
---@field follow fun(self: MvCamera, target: MvProcess)
---@field position fun(self: MvCamera):number, number
---@field set_zoom fun(self: MvCamera, zoom: number)
---@field zoom fun(self: MvCamera):number
---@field to_world fun(self: MvCamera, x: number, y: number):number, number
---@field to_screen fun(self: MvCamera, x: number, y: number):number, number
---@field destroy fun(self: MvCamera)

---Options for `camera_create`. Coordinates must be finite with magnitude at most FLT_MAX / 64.
---@class MvCameraCreateOptions
---@field x? number World x of the camera. Defaults to 0.
---@field y? number World y of the camera. Defaults to 0.
---@field viewport? MvRegion Screen-space viewport. Defaults to the full window.
---@field zoom? number Uniform scale in 1/1024..1024. Defaults to 1.

---Collision shape returned by `collision.rect` and `collision.circle`.
---@class MvCollisionShape

---Transform for a collision shape. Omitted fields use the identity transform.
---@class MvCollisionTransform
---@field x number? Horizontal offset. Default 0.
---@field y number? Vertical offset. Default 0.
---@field angle number? Clockwise rotation in degrees. Default 0.
---@field scale number? Scale factor. Default 1.

---Options for `collision.circle`.
---@class MvCollisionCircleOptions
---@field radius number Positive circle radius.
---@field offset_x? number Horizontal collider offset. Default 0.
---@field offset_y? number Vertical collider offset. Default 0.

---Options for `collision.rect`.
---@class MvCollisionRectOptions
---@field width number Positive rectangle width.
---@field height number Positive rectangle height.
---@field offset_x? number Horizontal collider offset. Default 0.
---@field offset_y? number Vertical collider offset. Default 0.

---Optional transforms for the two shapes passed to `collision.overlap`.
---@class MvCollisionOverlapOptions
---@field a? MvCollisionTransform First shape's transform.
---@field b? MvCollisionTransform Second shape's transform.

---Start transform and displacement for `world_sweep`.
---@class MvWorldSweepOptions: MvCollisionTransform
---@field dx number Horizontal displacement.
---@field dy number Vertical displacement.

---@class MvCollisionPoint
---@field x number
---@field y number

---@class MvRayHit: MvCollisionPoint
---@field normal_x number
---@field normal_y number
---@field distance number
---@field fraction number

---@class MvWorldRayHit: MvRayHit
---@field id integer

---@class MvProcessRayHit: MvRayHit
---@field process MvProcess

---@class MvProcessRayFilter
---@field type? MvProcessConstructor
---@field exclude? MvProcess

---@class MvProcessQueryOptions: MvCollisionTransform
---@field type? MvProcessConstructor
---@field exclude? MvProcess

---@class MvWorldRectUpdate
---@field x? number
---@field y? number
---@field width? number
---@field height? number

---@class MvWorldRectEntry: MvWorldRect
---@field id integer

---Editable collision world returned by `world_create`.
---@class MvCollisionWorld
---@field add_rect fun(self: MvCollisionWorld, rect: MvWorldRect):integer
---@field overlap fun(self: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer|nil
---@field sweep fun(self: MvCollisionWorld, shape: MvCollisionShape, options: MvWorldSweepOptions):MvSweepResult
---@field collision fun(self: MvCollisionWorld, process: MvProcess, options?: MvWorldCollisionOptions):integer|nil
---@field move fun(self: MvCollisionWorld, process: MvProcess, dx: number, dy: number):MvMoveResult
---@field raycast fun(self: MvCollisionWorld, from: MvCollisionPoint, to: MvCollisionPoint):MvWorldRayHit?
---@field overlap_all fun(self: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer[]
---@field get_rect fun(self: MvCollisionWorld, id: integer):MvWorldRect?
---@field update_rect fun(self: MvCollisionWorld, id: integer, options: MvWorldRectUpdate)
---@field remove_rect fun(self: MvCollisionWorld, id: integer):boolean
---@field rects fun(self: MvCollisionWorld):MvWorldRectEntry[]

---@class MvWorldNamespace
---@field create fun():MvCollisionWorld
---@field add_rect fun(world: MvCollisionWorld, rect: MvWorldRect):integer
---@field overlap fun(world: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer?
---@field sweep fun(world: MvCollisionWorld, shape: MvCollisionShape, options: MvWorldSweepOptions):MvSweepResult
---@field raycast fun(world: MvCollisionWorld, from: MvCollisionPoint, to: MvCollisionPoint):MvWorldRayHit?
---@field overlap_all fun(world: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer[]
---@field get_rect fun(world: MvCollisionWorld, id: integer):MvWorldRect?
---@field update_rect fun(world: MvCollisionWorld, id: integer, options: MvWorldRectUpdate)
---@field remove_rect fun(world: MvCollisionWorld, id: integer):boolean
---@field rects fun(world: MvCollisionWorld):MvWorldRectEntry[]

---Axis-aligned rectangle table for rectangle queries and `world_add_rect`.
---@class MvWorldRect
---@field x number Left edge. Required.
---@field y number Top edge. Required.
---@field width number Rectangle width. Required.
---@field height number Rectangle height. Required.

---Options for `world_collision`.
---@class MvWorldCollisionOptions
---@field x number? Horizontal position override.
---@field y number? Vertical position override.

---Process graphic returned by `rect` and `circle`.
---@class MvGraphic

---Immutable, shareable screen-space clip returned by `region`.
---@class MvRegion

---Options for a screen-space region.
---@class MvRegionOptions
---@field x integer Left edge in logical screen pixels (INT_MIN through INT_MAX).
---@field y integer Top edge in logical screen pixels (INT_MIN through INT_MAX).
---@field width integer Width in logical screen pixels (1 through INT_MAX).
---@field height integer Height in logical screen pixels (1 through INT_MAX).

---Immutable drawing offset returned by `scroll`.
---@class MvScroll

---Animation descriptor returned by `animation` (atlas or frame list).
---@class MvAnimation
---@field sample fun(self: MvAnimation, elapsed_ms: number):MvGraphic

---Options for a reusable rectangle graphic.
---@class MvRectOptions
---@field width number Positive width in local pixels. Fractions are allowed.
---@field height number Positive height in local pixels. Fractions are allowed.
---@field color? MvColor Fill color. Defaults to opaque white.
---@field pivot? "center"|"top-left" Origin on the rectangle. Defaults to "center".

---Options for a reusable circle graphic with a center pivot.
---@class MvCircleOptions
---@field radius number Positive radius in local pixels. Fractions are allowed.
---@field color? MvColor Fill color. Defaults to opaque white.

---Options for an immediate rectangle.
---@class MvDrawRectOptions
---@field x integer Left edge in world pixels.
---@field y integer Top edge in world pixels.
---@field width integer Positive width. The edge at x + width is exclusive.
---@field height integer Positive height. The edge at y + height is exclusive.
---@field radius? number Corner radius, limited to half the smaller side. Defaults to 0.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate circle.
---@class MvDrawCircleOptions
---@field x integer Center x in world pixels.
---@field y integer Center y in world pixels.
---@field radius integer Positive radius in world pixels.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate line.
---@class MvDrawLineOptions
---@field x1 integer Start x in world pixels.
---@field y1 integer Start y in world pixels.
---@field x2 integer End x in world pixels.
---@field y2 integer End y in world pixels.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field thickness? number Positive thickness in world pixels. Defaults to 1.

---One integer world position in a list of points.
---@class MvDrawPoint
---@field x integer
---@field y integer

---Options for an immediate point.
---@class MvDrawPointOptions
---@field x integer Left edge of the pixel.
---@field y integer Top edge of the pixel.
---@field color? MvColor Command color. Defaults to the current drawing color.

---Options for an immediate triangle. The corners can be in any order.
---@class MvDrawTriangleOptions
---@field x1 integer First corner x in world pixels.
---@field y1 integer First corner y in world pixels.
---@field x2 integer Second corner x in world pixels.
---@field y2 integer Second corner y in world pixels.
---@field x3 integer Third corner x in world pixels.
---@field y3 integer Third corner y in world pixels.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate ellipse.
---@class MvDrawEllipseOptions
---@field x integer Center x in world pixels.
---@field y integer Center y in world pixels.
---@field radius_x integer Positive horizontal radius before rotation.
---@field radius_y integer Positive vertical radius before rotation.
---@field angle? number Clockwise rotation in degrees. Defaults to 0.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate polygon. Its edges must not touch or cross.
---@class MvDrawPolygonOptions
---@field points MvDrawPoint[] From 3 to 256 corners in either direction.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate polyline.
---@class MvDrawPolylineOptions
---@field points MvDrawPoint[] From 2 to 256 points.
---@field closed? boolean Join the last point to the first. Defaults to false.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field thickness? number Positive thickness in world pixels. Defaults to 1.

---Options for an immediate arc.
---@class MvDrawArcOptions
---@field x integer Center x in world pixels.
---@field y integer Center y in world pixels.
---@field radius integer Positive radius in world pixels.
---@field start_angle number Start in degrees. 0 points right.
---@field sweep_angle number Degrees in -360..360. Positive is clockwise.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field thickness? number Positive thickness in world pixels. Defaults to 1.

---Options for an immediate sector.
---@class MvDrawSectorOptions
---@field x integer Center x in world pixels.
---@field y integer Center y in world pixels.
---@field radius integer Positive radius in world pixels.
---@field start_angle number Start in degrees. 0 points right.
---@field sweep_angle number Degrees in -360..360. Positive is clockwise.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field filled? boolean Use false for an outline. Defaults to true.
---@field thickness? number Positive outline width in world pixels, centered on the edge. Defaults to 1.

---Options for an immediate Bezier curve.
---@class MvDrawBezierOptions
---@field points MvDrawPoint[] Three (quadratic) or four (cubic) points, with both ends.
---@field color? MvColor Command color. Defaults to the current drawing color.
---@field thickness? number Positive thickness in world pixels. Defaults to 1.

---@class MvDrawNamespace
---@field point fun(options: MvDrawPointOptions)
---@field line fun(options: MvDrawLineOptions)
---@field rect fun(options: MvDrawRectOptions)
---@field circle fun(options: MvDrawCircleOptions)
---@field triangle fun(options: MvDrawTriangleOptions)
---@field ellipse fun(options: MvDrawEllipseOptions)
---@field polygon fun(options: MvDrawPolygonOptions)
---@field polyline fun(options: MvDrawPolylineOptions)
---@field arc fun(options: MvDrawArcOptions)
---@field sector fun(options: MvDrawSectorOptions)
---@field bezier fun(options: MvDrawBezierOptions)
---@field text fun(options: MvDrawTextOptions)
---@field image fun(options: MvDrawImageOptions)
---@field sprite fun(options: MvDrawSpriteOptions) Requires asset support.
---@field set_color fun(color: MvColor)

---Options for a named atlas animation or atlas frame query.
---@class (exact) MvNamedAnimationOptions
---@field loop? boolean Loop the animation. Default true.

---Options for `animation` with a frame list.
---@class MvAnimationOptions
---@field fps number? Playback speed in frames per second (1/3600..1000). Default 8.
---@field loop boolean? Loop the animation. Default true.
