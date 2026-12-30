# Camera background

What a camera shows where it sees nothing. Unity has this on the camera (Built-in: *Clear Flags*, URP: *Background Type*);
GodotN has the same choice on `Camera3D` and `Camera2D` as `background_mode` and `background_color`.

## Unity's options

| Unity (Built-in *Clear Flags* / URP *Background Type*) | What it does |
| --- | --- |
| **Skybox** | Draws the skybox of the camera or the Lighting window; without one, the *Background* colour. Default. |
| **Solid Color** | Draws the *Background* colour. |
| **Depth only** (Built-in) | Keeps the colour of earlier cameras, clears depth: this camera draws on top. |
| **Don't Clear** (Built-in) | Clears neither colour nor depth: trails; undefined on some mobile GPUs. |
| **Uninitialized** (URP, base camera) | Colour buffer not initialised (load action *Don't care*); only for cameras that draw every pixel. Differs between Editor and Player. |
| URP **overlay camera** | Has no background setting: never clears colour; *Clear Depth* only decides whether it draws over (on) or is depth tested against the earlier cameras (off). |

Unity's docs do not describe the alpha of the background colour. In practice it matters when the target can carry alpha: a render
texture with an alpha format, or a transparent window. A normal window ignores it (the default camera colour has alpha 0).

## GodotN

| `background_mode` | 3D (`Camera3D`) | 2D (`Camera2D`) |
| --- | --- | --- |
| `INHERIT` (default) | The background of the `Environment` in use. **Exactly what happened before this option existed.** | The project's default clear colour, transparent for `transparent_bg`, the `SubViewport` clear mode. Same as before. |
| `SKY` | The sky of the `Environment` in use; `background_color` where it has none (Unity's Skybox without a skybox). | Same as `COLOR` (no sky in 2D). |
| `COLOR` | `background_color` as a solid colour. | `background_color` incl. alpha. |
| `KEEP` | The last frame's colour stays (`Environment.BG_KEEP`); depth is cleared as always. | The view is not cleared. |

- 3D: the camera renders with a **copy of the `Environment` in use** (its own, else the world's) with only the background replaced. Fog,
  glow, tone mapping and the *lighting* stay as they were: ambient light and reflections that followed the old background keep its
  look. The copy follows changes of the source and of the world's environment. Nothing is built for `INHERIT`.
- 2D: while the camera is the current camera of its viewport it sets the viewport's clear colour (`RenderingServer.viewport_set_clear_color_override`)
  or stops clearing. A camera that stops being current, is freed or leaves the tree gives the viewport back exactly as it was
  (a `SubViewport`'s own clear mode included).
- Overlay cameras of a `CameraStack` ignore it: they are always transparent and are composited on the base view ([CAMERA_STACK.md](CAMERA_STACK.md)).

### Alpha

- 2D: the colour's alpha reaches the viewport, so a transparent `SubViewport` gets a half-transparent background.
- 3D: a viewport with `transparent_bg` stays transparent behind the scene, whatever the colour (the 3D renderers always did this and
  the setting keeps it, so existing projects look the same). The colour decides what an **opaque** viewport shows; whether there is a
  background at all is the viewport's `transparent_bg`. Partial alpha of a 3D background is not carried.

## Import from Unity

| Unity | GodotN |
| --- | --- |
| `m_ClearFlags` 1 (Skybox) | 3D: `SKY` + `background_color`. 2D scene: `COLOR`. |
| `m_ClearFlags` 2 (Solid Color) | `COLOR` + `m_BackGroundColor`. |
| `m_ClearFlags` 3 (Depth only), 4 (Nothing) on a base camera | Kept as `INHERIT` and in meta `unity_camera.clear_flags`, with an import warning: one camera is current per view, so there is nothing to draw over. Use a `CameraStack` overlay for it. |
| URP overlay camera | No background set (overlays never clear colour). |
| `m_BackGroundColor` alpha | Kept as meta `unity_camera.background_alpha`. Applied only to a camera that renders into a texture; a window ignores it in Unity as well. |

The 2D scene converter used to add a full-view `CameraBackground` canvas layer behind everything; the camera's own background replaces it.

## Scripts (C# compatibility layer)

`Camera.clearFlags` and `Camera.backgroundColor` drive the properties above of the camera node behind the component (Skybox → `SKY` or, in 2D,
`COLOR`; SolidColor → `COLOR`). `Depth` and `Nothing` are stored and readable but leave the node as it is. `backgroundColor` used to
change the project's clear colour for every view; it now belongs to the camera (a script component that has no camera node still
changes the project's clear colour).

## Test

`tools/godot-noa/tests/camera_background` renders every option in 2D and 3D (opaque and transparent viewport, change of colour at run time,
two cameras taking turns, camera removal, world environment replaced) and reads the pixels back. Forward+, Mobile and Compatibility pass in the cloud
(software Vulkan / OpenGL).
