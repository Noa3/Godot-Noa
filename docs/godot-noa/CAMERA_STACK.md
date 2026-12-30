# Camera stack (overlay cameras)

Unity's URP camera stacking: a base camera draws the main view, and a list of overlay cameras is drawn on top of it, each with its own job. A typical use is a cockpit or weapon with its own field of view, a character portrait, or a UI layer with its own zoom.

Module `camera_stack` (`scons module_camera_stack_enabled=no` leaves it out). Tests: `tools/godot-noa/tests/camera_stack` (rendering), `tools/godot-noa/tests/unity_camera_stack_cs` (the C# `cameraStack` list against the engine node, needs a Mono build).

## Use

1. Put a `CameraStack` node under the base `Camera2D` or `Camera3D` (or set `base_camera`).
2. Add `CameraOverlay` entries to `overlays`. `camera` points at a `Camera2D` or `Camera3D` anywhere in the scene. That camera stays where it is and should not be the current camera (the stack takes it out of the base view if it is).
3. Cull masks. A 3D overlay uses its camera's `cull_mask`. A 2D overlay uses `CameraOverlay.canvas_cull_mask`, and the base view uses `CameraStack.base_canvas_cull_mask`: remove the layers that only an overlay should draw. Both match `CanvasItem.visibility_layer`.
4. `CameraOverlay.canvas_layers` hands `CanvasLayer` nodes to an overlay (a canvas that belongs to that camera). They return to the base view when the overlay is off.

From a script: `stack.add_overlay(path)`, `remove_overlay(i)`, `clear_overlays()`, `get_overlay_viewport(i)`.

## How it works

Each active overlay is an internal `SubViewport` with a transparent background. It shares the 2D and 3D world of the base view (same objects, lights, environment), has a camera that copies the overlay camera every frame, and is drawn over the base view by a `TextureRect` on a `CanvasLayer`. No change in the renderers: Forward+, Mobile, Compatibility and the web export behave the same. Its size follows the base viewport, including stretch modes, and it uses the base view's MSAA, screen space AA, debanding and bilinear/nearest 3D scaling. Temporal anti-aliasing and the upscalers (FSR, FSR 2/3, DLSS, MetalFX) write an opaque picture, so a 3D overlay never uses them: it renders at full resolution, without TAA (test: `tests/camera_stack quality`).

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

Per active overlay, computed (not measured yet): one render target of the base view's size.

| | 1080p | 4K |
|---|---|---|
| 2D overlay, RGBA8 | 8 MB | 33 MB |
| 3D overlay, no MSAA (RGBA16F colour, depth, RGBA8 output) | about 33 MB | about 133 MB |
| 3D overlay, 4x MSAA | about 125 MB | about 500 MB |

A 3D overlay renders sky handling, tone mapping and shadows again; set `CameraOverlay.render_shadows` to false to skip the positional shadow atlas. Use overlays for a few, small jobs. Scaling (`scaling_3d_scale`) of the base viewport applies to the overlay too.

## Known limits

- Input: an overlay viewport gets no input. Cast rays with the overlay camera (`get_overlay_camera(i)`, `project_ray_origin`) yourself.
- A `CanvasItem` outside a cull mask also hides its children (Godot rule, Unity does not): give plain container parents every layer their children use (test: `tools/godot-noa/tests/camera_stack`).
- HDR output: overlays are composited as 8 bit colour, so values above 1.0 of an overlay are not kept.

## Unity import

The importer reads the URP camera data (`m_CameraType`, `m_Cameras`, `m_ClearDepth`, `m_RenderShadows`) and builds one `CameraStack` per base camera. A Screen Space - Camera canvas goes to the overlay of its camera. In the C# layer `UniversalAdditionalCameraData.cameraStack` is a live list: adding a camera in a script (also at run time) creates or updates the node, removing it takes the overlay away.
