# Asynchronous shader compilation (Forward+)

By default a new material stalls the game: the render thread waits until the shader code is compiled and the first
pipeline exists. Godot-Noa can leave that wait out. Three modes decide what a surface does while its shader is still
compiling:

| Mode | What the player sees | Stall |
| --- | --- | --- |
| Wait (default) | nothing different from stock Godot | yes |
| Hide Until Ready | the object, and its shadow, appear when everything is ready | no |
| Placeholder Until Ready | a plain default material (also in shadows), then the real one | no |

Existing projects behave exactly as before. The mode is off by default, also in the editor.

## Settings

* `rendering/shader_compiler/async_compile/mode` (project setting, 0 Wait, 1 Hide, 2 Placeholder).
* `rendering/shader_compiler/async_compile/editor_mode` (same, used by the editor itself). Hide or Placeholder keeps the
  editor responsive when a large scene is opened. It is off until it has been tried on real GPUs.
* `GeometryInstance3D.shader_compile_mode` per object (Project Default, Wait, Hide, Placeholder). A boss that must
  never be seen with the wrong material can use Hide, a background prop can use Placeholder.
* `RenderingServer.set_shader_compile_mode(mode)` and `RenderingServer.instance_geometry_set_shader_compile_mode()`
  from scripts. Per material is not offered: the mode belongs to what is drawn, not to the material it uses, and a
  material is often shared by objects that want different modes.

## Waiting for it

* `RenderingServer.get_pending_shader_compilations()` is the number of objects that still show a placeholder or nothing.
* `RenderingServer.get_rendering_not_ready_reasons()` has the new flag `RENDERING_NOT_READY_SHADER_COMPILATION`.
* `ShaderWarmup` and `ShaderWarmupScreen` wait for that flag as well, so a loading screen that warms up the first level
  also covers objects in Hide and Placeholder mode. While a warm-up runs, shaders compile with full priority again.

If a level is entered without a warm-up and the first picture must not be an empty scene, wait until
`get_pending_shader_compilations()` is 0 (or use Placeholder).

## How it works

* The shader code of every variant already compiled on worker threads. What blocked was the render thread asking
  for the result: the update of the material parameters, `ShaderData::is_valid()` when an instance first uses the
  material, and the first ubershader pipeline at draw time. In Hide and Placeholder mode none of them waits.
* The material update is repeated every frame until its shader is ready (`MaterialData::is_shader_ready()`).
* An instance whose materials (including `next_pass` and the overlay) are not ready all shows the placeholder, or
  nothing. When they become ready, the pipelines of the real surfaces are requested and the placeholder stays until
  they exist. The switch happens for the whole instance in one frame, in the depth, shadow and colour passes alike, so
  there is no flicker and nothing stays missing.
* While the surfaces are not visible they do not change what the renderer allocates or compiles (e.g. the advanced
  shader group for subsurface scattering). That group is started in the background as soon as the real surfaces are
  built and the switch waits for it.
* Shader compilation tasks run in the background (low priority) when any instance may skip the wait. The default
  shader (used by placeholders) always compiles first. Only high and low priority exist in the worker pool, so
  "nearest to the camera first" is not possible, and low priority work uses only a part of the threads.

## Limits

* Forward+ only. Mobile and Compatibility ignore the setting and wait as before.
* Placeholder is the plain default material (white, lit). A texture-aware placeholder needs the albedo texture of the
  real material and is not done.
* Shown surfaces still wait when the renderer needs a new kind of pipeline for the whole scene (the first shadow, the
  first use of a screen effect). That is not a new material; `ShaderWarmup` covers it.
* Engine shaders (glow, SSAO, particles, ...) are not materials and still compile on first use.

## Measurements (cloud, lavapipe, 4 cores, empty shader cache)

Test project: `modules/shader_warmup/tests/project` (`mode=lazy async=0|1|2`), 16 new materials, sun and omni shadows,
glow, SSAO, particles. Longest frame while the scene appears:

| Mode | Longest frame | Notes |
| --- | --- | --- |
| Wait | 11.7 s | first frame |
| Hide | 1.5 s | what is left is the first draw of the default material and particles (0.9 s without any scene object) |
| Placeholder | 1.5 s | final picture identical to Wait |

Without any scene object, camera and light only, the first frame costs 0.19 s. Frame times are not representative
for real GPUs; lavapipe rasterises on the same cores the compile threads use.
