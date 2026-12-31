# Upscaler: FSR 3.1

GodotN includes AMD's FidelityFX Super Resolution 3.1 (the temporal upscaler only) as an extra mode next to FSR 2.2. The mode runs through Vulkan on any graphics card, not only AMD. It renders the 3D picture at a lower resolution and builds a sharp full-resolution picture from several frames.

## Use

- Project setting `rendering/scaling_3d/mode`: entry **FSR 3.1 (Slow)** (value 7).
- In a script: `get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR3`, with `scaling_3d_scale` below 1.0 (for example 0.67 for "quality" or 0.5 for "performance") and optionally `fsr_sharpness`.
- **Forward+** only. In Mobile and Compatibility the mode falls back to bilinear, like FSR 2.
- Existing projects are unchanged: the default is still bilinear, and a project that chose FSR 2 keeps FSR 2.

## Leaving it out (2D games, smaller executable)

`scons fsr3=no` builds the engine without FSR 3.1 and its shaders. The entry disappears from the list, and a project that still asks for mode 7 gets FSR 2 with a warning. A 2D game does not need the mode anyway, since it only affects the 3D picture.

## What was changed

- `thirdparty/amd-fsr3/`: AMD's sources from the FidelityFX SDK v1.1.4 (MIT licence, see `COPYRIGHT.txt`) and two patches (see `thirdparty/README.md`). This version still has its shaders as GLSL; newer versions are HLSL only.
- `servers/rendering/renderer_rd/effects/fsr3.{h,cpp}`: connection to Godot's RenderingDevice (resources, pipelines, constant buffers, running the passes).
- Shader wrappers in `servers/rendering/renderer_rd/shaders/effects/fsr3/`.
- New enum value `VIEWPORT_SCALING_3D_MODE_FSR3 = 7`; the hook in `_render_3d_upscaling` is its own branch next to FSR 2.

## Limits

- Checked only on lavapipe (software Vulkan), not on a real graphics card. With a test image at 50 % resolution and a moving camera, FSR 3.1 is on the level of FSR 2.2 and above bilinear. Frame time, behaviour on AMD and NVIDIA, and VR (one shared context for both eyes, as with FSR 2) are open.
- Godot's own adjustments to FSR 2 are only partly carried over to FSR 3: motion vectors for static objects are derived from depth (carried over). Clamping the reactivity mask to 0.9 is **not** carried over, and there is no transparency and composition mask yet. Transparent surfaces can therefore smear more than with FSR 2.
- No frame generation and no upscaler of its own. AMD's Lanczos table is not used: the falloff is resampled with the reference variant (slightly more expensive), because the table variant gave a blurry picture here.
- DLSS and XeSS are not part of this.
