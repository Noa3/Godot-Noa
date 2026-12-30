# Model2D: 3D models in 2D scenes

Module `model_2d` (can be left out with `module_model_2d_enabled=no`), node `Model2D` (a `Node2D`).

A 3D model (`model`, a `PackedScene` with a `Node3D` root) is drawn with its own camera into a hidden `SubViewport` with a transparent background and shown as a normal 2D image.

- **Automatic size**: computed from the model bounds, `camera_rotation` and `pixels_per_unit` (default 64), plus `padding`. The model's origin sits at the node's position (a figure stands on the node).
- **Sorting like a sprite**: `z_index`, Y-sort and tree order apply.
- **Light**: `Light2D` lights the image like a sprite; the model itself is lit by a built-in directional light and an ambient colour (`use_default_light`, `ambient_color`) and does not see the game's 3D scene.
- Camera: orthogonal, isometric by default (-35.264°, 45°, 0).

## Cost

Every `Model2D` has its own viewport: image size x 4 bytes colour + 4 bytes depth, times the number of antialiasing samples (`get_estimated_memory_bytes()`; 128x128 with 4x MSAA = 512 KB), and one 3D pass per update.

`update_mode`:
- *Always*: every frame.
- *When Visible* (default): every frame while the node is visible.
- *On Change*: once after a change or `request_update()`, free in between; meant for many standing models.

## Not yet

Shadows of the model in 2D light (through a `LightOccluder2D` made from the silhouette) and a perspective camera. Test without rendering: `--test --test-case="*Model2D*"`. How it looks (edges, lighting, sorting with sprites) has to be judged on a real display.
