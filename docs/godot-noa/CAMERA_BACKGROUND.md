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

Use `Inherit` to change nothing, `Sky` where Unity says Skybox, `Color` for Solid Color (with the alpha when the target is transparent).

- 3D: the camera renders with a **copy of the `Environment` in use** (its own, else the world's) with only the background replaced. Fog,
  glow, tone mapping and the *lighting* stay as they were: ambient light and reflections that followed the old background keep its
  look. The copy follows changes of the source and of the world's environment. Nothing is built for `INHERIT`.
- 2D: while the camera is the current camera of its viewport it sets the viewport's clear colour (`RenderingServer.viewport_set_clear_color_override`)
  or stops clearing. A camera that stops being current, is freed or leaves the tree gives the viewport back exactly as it was
  (a `SubViewport`'s own clear mode included).
- Overlay cameras of a `CameraStack` ignore it: they are always transparent and are composited on the base view ([CAMERA_STACK.md](CAMERA_STACK.md)).

### Alpha

- 2D: the colour's alpha reaches the viewport, so a transparent `SubViewport` gets a half-transparent background.
- 3D: `Color` (and `Sky` where it falls back to the colour) writes the alpha of the colour to a viewport with `transparent_bg`: alpha 1 an opaque
  background, 0.5 a half transparent one, 0 a transparent one, as Unity does into a render texture with alpha. It is opt-in per
  `Environment` (`background_use_alpha`, set by the camera's copy; also usable on a plain `BG_COLOR` environment). **`Inherit` and every
  environment without the flag keep the old rule**: a transparent viewport stays transparent behind the scene whatever the colour.
  On an opaque viewport the alpha is ignored.
- What carries the alpha: Forward+, Mobile and Compatibility, with glow, tonemapping, adjustments and MSAA (checked by the test).
  **Not carried**: TAA and FSR 1 upscaling write alpha 1 (any transparent viewport background is opaque with them, with or without this
  option; FSR 2/3 and DLSS not checked). Mobile has a 2 bit alpha channel in its colour buffer: 0 and 1 are exact, values in between are
  rounded to thirds.

### Unity's Depth only and Don't Clear

Unity's *Depth only* means "keep the colour of the cameras drawn before, clear depth, draw on top". In GodotN a view has one current
camera, so there are two cases:

- **Stacked cameras**: a `CameraStack` overlay is exactly that (transparent, depth always cleared, composited on the base view), and it has no
  background setting, like a URP overlay camera. This is the mapping for *Depth only* on a second camera.
- `KEEP` on a base camera means "do not clear": the colour of the camera's **own** last frame stays (Unity's *Don't Clear*), depth is cleared
  as always. It is not a way to draw over another camera.

## Import from Unity

| Unity | GodotN |
| --- | --- |
| `m_ClearFlags` 1 (Skybox) | 3D: `SKY` + `background_color`. 2D scene: `COLOR`. |
| `m_ClearFlags` 2 (Solid Color) | `COLOR` + `m_BackGroundColor`. |
| `m_ClearFlags` 3 (Depth only), 4 (Nothing) on a base camera | Kept as `INHERIT` and in meta `unity_camera.clear_flags`, with an import warning: one camera is current per view, so there is nothing to draw over. A camera that draws on top of another is a `CameraStack` overlay (see above). |
| URP overlay camera | No background set (overlays never clear colour). |
| `m_BackGroundColor` alpha | Kept as meta `unity_camera.background_alpha`. Applied only to a camera that renders into a texture (there it is the texture's alpha, as in Unity); a window ignores it in Unity as well. |

The 2D scene converter used to add a full-view `CameraBackground` canvas layer behind everything; the camera's own background replaces it.

## Scripts (C# compatibility layer)

`Camera.clearFlags` and `Camera.backgroundColor` drive the properties above of the camera node behind the component (Skybox → `SKY` or, in 2D,
`COLOR`; SolidColor → `COLOR`). `Depth` and `Nothing` are stored and readable but leave the node as it is. `backgroundColor` used to
change the project's clear colour for every view; it now belongs to the camera (a script component that has no camera node still
changes the project's clear colour).

## Test

`tools/godot-noa/tests/camera_background` renders every option in 2D and 3D (opaque and transparent viewport, alpha 1 / 0.5 / 0 in 3D incl. glow, tonemapping and MSAA, change of colour at run time,
two cameras taking turns, camera removal, world environment replaced) and reads the pixels back. Forward+, Mobile and Compatibility pass in the cloud
(software Vulkan / OpenGL).
