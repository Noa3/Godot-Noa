# Virtual cameras (module `virtual_camera`)

Can be left out with `module_virtual_camera_enabled=no` (needs 3D).

- **VirtualCamera3D**: a camera position with a lens that does not render itself. `priority`, `active`, `follow` (+ `follow_offset`, `follow_damping`), `look_at_target` (+ `look_at_offset`, `dead_zone` in degrees, `aim_damping`), `fov`, `blend_time`/`blend_style`, `shake(strength, duration)` and continuous noise (`noise_amplitude`). Without follow/look-at the node's transform applies.
- **CameraBrain3D**: on the `Camera3D` (or set `camera`). Takes the active virtual camera with the highest priority (on a tie the one activated last) and writes its transform and FOV into the real camera. When the choice changes it blends with `default_blend_time`/`default_blend_style` (or the target camera's values); the first frame is a cut. Signal `camera_changed`.
- Order per frame: followed nodes (priority 0), virtual cameras (900), brain (1000). Nothing runs in the editor.
- `camera_blend.h` holds the shared maths (blend curves, frame-rate independent damping, noise), also used by the 2D variant.

Not yet: editor gizmos and preview, multiple brains with channels, camera zones/triggers, orbit and rail bodies. Test: `--test --test-case="*VirtualCamera*"`; how it feels (damping, blend curves, shake) has to be tried on a real display.

## Pixel perfect (2D)

`PixelPerfectCamera2D`: a child of the `Camera2D` (or set `camera`). Sets the zoom to the largest whole number at which `reference_resolution` (default 320×180) still fits the window (never below 1) and rounds the camera position to whole screen pixels (`integer_zoom`, `snap_position`, `enabled`). It runs after scripts and camera brains (priority 1100) and remembers the unrounded position, so there is no drifting and no conflict with following, shaking or your own scripts. Works with a normal `Camera2D`, without virtual cameras. The module also builds with `disable_3d` (this class only) and can be limited to 3D with `disable_2d`. Test: `--test --test-case="*PixelPerfect*"`; how the pixels look (no flicker when scrolling) has to be checked on a real display.

## Virtual 2D cameras

`VirtualCamera2D` (`Node2D`) and `CameraBrain2D` are the 2D counterparts of the 3D classes, with the same maths (`camera_blend.h`) and the same rules: the brain sits on the `Camera2D` (or set `camera`), takes the active virtual camera with the highest priority and writes position and zoom into the real camera. When the choice changes it blends (position along the curve, zoom on a log scale so that 1 to 4 feels as even as 4 to 16); the first frame is a cut. Signal `camera_changed`.

The virtual camera can:

- **Follow** (`follow`, `follow_offset`, `follow_damping` as a time constant, frame-rate independent).
- **Dead zone** (`dead_zone`, half width/height in pixels): the target may move freely inside it; the camera only follows when it leaves the edge.
- **Look ahead** (`look_ahead_time`, `look_ahead_smoothing`): aims at velocity times time ahead of the target.
- **Confine** (`confine_enabled`, `confine_rect`): the visible area (window size divided by `zoom`) never leaves the rectangle; if the area is larger than the rectangle the camera sits at its centre.
- **Zoom** (`zoom`, one number), its own blend time and curve, **shake** (`shake(strength, duration)`, strength in pixels) and continuous noise (`noise_amplitude`).

Order per frame: followed nodes (0), virtual cameras (900), brain (1000), `PixelPerfectCamera2D` (1100). With Pixel Perfect below it, the brain position is rounded to whole screen pixels afterwards without drifting. Notes:

- Turn off the `Camera2D`'s own position smoothing; the brain smooths by itself.
- Pixel Perfect sets the zoom to a whole number and so overrides the virtual camera's `zoom`. For confining, enter the same whole-number zoom in `zoom` or turn off `integer_zoom`.
- No gizmo and no preview in the editor, and no camera switching by trigger zones (see "Not yet" above).

Test: `tools/godot-noa/tests/camera_2d` (`godot --headless --fixed-fps 60 --path ...`, prints `RESULT PASS`). It checks follow, dead zone, damping (63 % after one time constant), look-ahead, confining, blending (position, zoom), cut, shake and the combination with Pixel Perfect. How it feels has to be tried on a real display.
