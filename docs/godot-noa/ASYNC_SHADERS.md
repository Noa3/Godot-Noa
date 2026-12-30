# Asynchronous shader compilation (Forward+ and Compatibility)

By default a new material stalls the game: the render thread waits until the shader code is compiled and the first
pipeline exists. Godot-Noa can leave that wait out. Three modes decide what a surface does while its shader is still
compiling:

| Mode | What the player sees | Stall |
| --- | --- | --- |
| Wait (default) | nothing different from stock Godot | yes |
| Hide Until Ready | the object, and its shadow, appear when everything is ready | no |
| Placeholder Until Ready | a plain default material (also in shadows), then the real one | no |

Existing projects behave exactly as before. Everything below is behind one master switch that is off unless a project
turns it on, also in the editor and also in the Compatibility renderer. New Forward+ and Compatibility projects turn it
on and use Placeholder (see "New projects").

## Settings

* `rendering/shader_compiler/async_compile/enabled` (project setting, default off). Off: the modes below, the
  per-object mode and `RenderingServer.set_shader_compile_mode()` have no effect (everything waits), and the
  Compatibility renderer compiles shaders one after the other and waits for each, with the same sequence of GL calls as
  before (the browser is not even asked for `KHR_parallel_shader_compile`). A project.godot without the setting is
  therefore off. On: the modes apply and Compatibility starts all variants of a shader together.
* `rendering/shader_compiler/async_compile/mode` (project setting, 0 Wait, 1 Hide, 2 Placeholder). Default 0.
* `rendering/shader_compiler/async_compile/editor_mode` (same, used by the editor itself). Hide or Placeholder keeps the
  editor responsive when a large scene is opened. Default 0 (Wait), also for new projects, until it has been tried on
  real GPUs.
* `GeometryInstance3D.shader_compile_mode` per object (Project Default, Wait, Hide, Placeholder). A boss that must
  never be seen with the wrong material can use Hide, a background prop can use Placeholder.
* `RenderingServer.set_shader_compile_mode(mode)` and `RenderingServer.instance_geometry_set_shader_compile_mode()`
  from scripts. Per material is not offered: the mode belongs to what is drawn, not to the material it uses, and a
  material is often shared by objects that want different modes.

## New projects

A project created in the project manager as Forward+ or Compatibility (also from a template) gets
`async_compile/enabled = true` and `async_compile/mode = 2` (Placeholder) written into its `project.godot`
(`ProjectOperations::create_project`, same place as the other new-project defaults; a template may set its own values).
Placeholder was chosen because it never leaves an object out: a surface whose shader is not ready is drawn with the
plain default material and switches to the real one in one frame. Hide would show empty space and is not a default.
Mobile projects do not get the settings. Delete the two lines (or set `enabled` to false) to go back to waiting.
`editor_mode` stays Wait.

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

## Compatibility renderer (OpenGL, OpenGL ES, WebGL 2)

The driver compiles on its own threads when it has `GL_KHR_parallel_shader_compile` (desktop drivers, ANGLE,
Android 3.2+ and WebGL 2 in the browsers that offer it; the web export asks for it when the page starts). Stock Godot
asks for the result of every shader right after it handed it over, so the render thread waits for each of them. Now:

* With `async_compile/enabled` on (and mode Wait), all variants of a shader (depth, colour, ...) are handed to the
  driver together and only then asked for their result, so a driver with several compile threads works on them at the
  same time. The result is the same as before. With the setting off this does not happen.
* With mode Hide or Placeholder, a shader is handed to the driver and asked again every frame by
  `GL_COMPLETION_STATUS_KHR`, which never blocks. Until it is done the object (3D) or canvas item (2D) is left out
  (Hide), or drawn with the default material (Placeholder; in 2D the item is drawn without its custom shader).
  The picture is the same as in Wait mode once everything is ready, shadows and depth included: the 3D surface is
  left out in all passes, because one check per shader decides.
* The specializations that other shaders needed lately (lights, shadows, fog, ...) are started together with a new
  shader, so that its first draw rarely has to compile one on the spot. What is still missing compiles on the spot
  as in stock Godot.
* At most a few milliseconds per frame are spent on handing shaders to the driver (some drivers parse the code in
  the calling thread). More shaders wait for the next frame.
* `GeometryInstance3D.shader_compile_mode` works per object. 2D has the project setting only.
* Without `GL_KHR_parallel_shader_compile`, or with `async_compile/enabled` off, all of this is off and the renderer
  behaves as before.
* A 3D surface that uses the default shader itself is never left out in Placeholder mode: the default shader is
  small and is waited for.

`rendering/shader_compiler/async_compile/mode` is shared with Forward+. The default is Wait.

## Limits

* Forward+ and Compatibility (OpenGL, web). Mobile ignores the setting and waits as before: its materials do not
  report whether their shader is ready (`MaterialData::is_shader_ready()` is true by default), so the deferred paths
  never fire and its instances stay on the blocking path. Only the warm-up (`ShaderWarmup`) helps there. WebGPU,
  which has no Compatibility path, is unchanged as well. Compatibility needs
  `GL_KHR_parallel_shader_compile`; without it everything waits as before (see below).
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

Compatibility renderer, same test project (`mode=lazy`, Mesa llvmpipe with its own shader cache switched off, 4 cores):

| Mode | 3D longest frame | 2D longest frame (24 shaders, `mode=canvas`) |
| --- | --- | --- |
| Wait | 12.6 s | 2.4 s |
| Hide | 0.8 s | 0.2 s |
| Placeholder | 1.3 s | 0.3 s |

Web export (Emscripten 6.0.12 template, Chromium with ANGLE on Mesa llvmpipe, the only cloud setup that exposes the WebGL
extension; headless Chromium with SwiftShader does not offer it and falls back to waiting, 6 s in 3D):

| Mode | 3D longest frame | 2D longest frame |
| --- | --- | --- |
| Wait | 12.7 s | 1.8 s |
| Hide | 0.35 s | 0.6 s |
| Placeholder | 0.74 s | 0.17 s |

The test project reads its arguments from the address in a browser (`index.html?mode=lazy&frames=60&async=1`).

Without `GL_KHR_parallel_shader_compile` (forced off) Wait is 11.9 s and Hide/Placeholder fall back to waiting
(11.3 s). Mesa runs the compile on the calling thread to a good part, so llvmpipe shows the benefit of not waiting
but not of compiling in parallel; a real NVIDIA/AMD driver has to be measured on the PC. The picture is identical in
all modes. A run with the shader cache of the game already filled is as slow as in stock Godot on llvmpipe (loading
program binaries recompiles there) and is not changed.

Without any scene object, camera and light only, the first frame costs 0.19 s. Frame times are not representative
for real GPUs; lavapipe rasterises on the same cores the compile threads use.
