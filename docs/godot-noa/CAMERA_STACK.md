# Camera stack (overlay cameras)

Unity's URP camera stacking: a base camera draws the main view, and a list of overlay cameras is drawn on top of it, each with its own job. A typical use is a cockpit or weapon with its own field of view, a character portrait, or a UI layer with its own zoom.

Module `camera_stack` (`scons module_camera_stack_enabled=no` leaves it out). Tests: `tools/godot-noa/tests/camera_stack` (rendering), `tools/godot-noa/tests/unity_camera_stack_cs` (the C# `cameraStack` list against the engine node, needs a Mono build).

## Use

1. Put a `CameraStack` node under the base `Camera2D` or `Camera3D` (or set `base_camera`).
2. Add `CameraOverlay` entries to `overlays`. `camera` points at a `Camera2D` or `Camera3D` anywhere in the scene. That camera stays where it is and should not be the current camera (the stack takes it out of the base view if it is).
3. Cull masks. A 3D overlay uses its camera's `cull_mask`. A 2D overlay uses `CameraOverlay.canvas_cull_mask`, and the base view uses `CameraStack.base_canvas_cull_mask`: remove the layers that only an overlay should draw. Both match `CanvasItem.visibility_layer`.
4. 2D items on a 3D overlay. A `Camera3D` overlay normally draws 3D objects and the canvases handed to it. With `CameraOverlay.draw_canvas_items` it also draws the 2D items of the base world (sprites, polygons, controls outside a canvas layer) whose `visibility_layer` is in `canvas_cull_mask`, as an orthogonal camera at its position and size sees them: the camera's (x, y) is the middle of the view, `size` spans the view height, and one unit is `canvas_pixels_per_unit` pixels (100, the Unity import's scale; 2D y is -y). Rotation and perspective are ignored. `CameraStack.apply_culling_masks(base_mask, overlay_masks)` sets this up from Unity-style masks: a 3D overlay takes the layers its mask has and the base mask has not, and the base view leaves exactly those out.
5. `CameraOverlay.canvas_layers` hands `CanvasLayer` nodes to an overlay (a canvas that belongs to that camera). They return to the base view when the overlay is off.

From a script: `stack.add_overlay(path)`, `remove_overlay(i)`, `clear_overlays()`, `get_overlay_viewport(i)`.

## How it works

Each active overlay is an internal `SubViewport` with a transparent background. It shares the 2D and 3D world of the base view (same objects, lights, environment), has a camera that copies the overlay camera every frame, and is drawn over the base view by a `TextureRect` on a `CanvasLayer`. No change in the renderers: Forward+, Mobile, Compatibility and the web export behave the same. Its size follows the base viewport, including stretch modes, and it uses the base view's MSAA, screen space AA, debanding and bilinear/nearest 3D scaling. Temporal anti-aliasing and the upscalers (FSR, FSR 2/3, DLSS, MetalFX) write an opaque picture, so a 3D overlay never uses them: it renders at full resolution, without TAA (test: `tests/camera_stack quality`).

An overlay is only drawn while the base camera is the current camera of its viewport (Unity draws an overlay only together with its base). Otherwise it is suspended: nothing is rendered, and canvases handed to it stay in it, hidden, instead of falling back to the base view. A camera that is hidden (for example below a hidden parent) behaves the same when canvases are handed to it.

Costs nothing without overlays: no node, no signal connection. A disabled overlay, a hidden or missing camera, or an overlay whose list entry is removed frees its viewport.

## What differs from Unity

| | Unity URP | GodotN |
|---|---|---|
| Effects on the base camera | apply to the base output only | same: base effects never touch overlays |
| Effects on an overlay | apply to everything drawn before it | the overlay camera's own `environment` / `attributes` / `compositor` apply to the overlay only. For an effect on everything below, give the overlay a `ShaderMaterial` (`CameraOverlay.material`) that reads `hint_screen_texture` |
| Clear Depth off | overlay is depth-tested against the view below | not supported: the overlay is always drawn on top (an imported overlay with Clear Depth off is reported) |
| 2D renderer | overlays do nothing | overlays work in 2D |
| Mixing 2D and 3D in one stack | not allowed | allowed |
| Screen Space - Overlay canvas | always above all cameras | stays above while its canvas layer is higher than the stack's layer (`auto_layer`: 1 for a 2D base camera, -1 for a 3D one) |

A 3D overlay without an environment of its own keeps the lighting, fog and tone mapping of the base view but draws no sky or background and none of the screen effects (glow, adjustments, SSAO, SSIL, SSR, SDFGI, volumetric fog). The inherited environment is rebuilt about every half second, so edits on the base environment show up. The editor does not run stacks.

## Cost

Measured on an RTX 5090 at 1080p with TAA off (GPU time of the whole frame, video memory of the process), one overlay with an empty or small scene:

| | GPU time | Video memory |
|---|---|---|
| No overlay | 0.93 ms | 695 MiB |
| 2D overlay | 0.95 ms | +12.5 MiB |
| 3D overlay | 1.30 to 1.33 ms | +64 MiB |
| 3D overlay, MSAA 4x (base also 4x) | 1.43 ms (1.02 ms without overlay) | +165 MiB |
| 3D overlay at 4K | | +231 MiB (MSAA 4x: +637 MiB) |

An integrated GPU spends about 26 % more frame time on a 3D overlay. A disabled overlay costs nothing.

- A **2D overlay is nearly free**. Use it for HUD-like jobs (UI, portraits, 2D effects on their own layer).
- A **3D overlay is not**: even with nothing to draw it adds about 0.3 ms, because each viewport repeats fixed work (sky setup, scene setup, depth pre-pass, lighting data, tone mapping, composition). Keep their number small and turn them off while unused (`enabled`).
- `CameraOverlay.base_lighting = false` gives the overlay no ambient light or reflections from the base view's sky and skips the sky setup (about 0.07 ms). Use it when the overlay shows self-lit or unlit objects.
- `CameraOverlay.render_shadows = false` skips the positional shadow atlas of the overlay. Directional shadows cannot be turned off per viewport without a renderer change.
- `CameraOverlay.msaa_3d` lets a 3D overlay use less (or no) multisampling than the base view. The multisampled buffers dominate its memory (MSAA 4x about 2.5 times more than none), so an overlay for a small job rarely needs it. Screen-space anti-aliasing (FXAA, SMAA) is inherited and much cheaper.
- Scaling (`scaling_3d_scale`) of the base viewport applies to the overlay too. TAA and upscalers (FSR, DLSS, MetalFX) are turned off for the overlay because they make its output opaque; it uses bilinear scaling at the base scale instead.

## Known limits

- Input: an overlay viewport gets no input. Cast rays with the overlay camera (`get_overlay_camera(i)`, `project_ray_origin`) yourself.
- A `CanvasItem` outside a cull mask also hides its children (Godot rule, Unity does not): give plain container parents every layer their children use (test: `tools/godot-noa/tests/camera_stack`).
- HDR output: overlays are composited as 8 bit colour, so values above 1.0 of an overlay are not kept.

## Diagnosing a view that stays empty

`CameraStack.get_debug_info()` returns a dictionary: the base camera, whether it is current, `base_canvas_cull_mask` and the mask the base viewport really uses, and per overlay its state (`active`, `suspended` and why), the source camera (class, position, projection, size, cull mask, visibility), the mirror camera in the overlay viewport, viewport size, `viewport_canvas_cull_mask`, `viewport_canvas_transform`, the canvas layers handed to it, and the visible 2D items on its layers with their rectangles in overlay pixels (`world_items_union_rect`, `canvas_items_union_rect`) next to the `view_rect`. If an item's rectangle is outside the view rectangle, the camera does not look at it. In a Unity import `GODOTN_UNITY_TRACE=camerastack` prints this after a stack is built and every 600 frames.

## Unity import

The importer reads the URP camera data (`m_CameraType`, `m_Cameras`, `m_ClearDepth`, `m_RenderShadows`) and builds one `CameraStack` per base camera. A Screen Space - Camera canvas goes to the overlay of its camera. In the C# layer `UniversalAdditionalCameraData.cameraStack` is a live list: adding a camera in a script (also at run time) creates or updates the node, removing it takes the overlay away.
