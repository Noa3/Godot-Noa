# Shaders: ship them, warm them up, or compile them while playing

A game gets its shaders to the player in one of three ways. The developer chooses per project.

| Way | How | Download size | Cost for the player |
| --- | --- | --- | --- |
| Ship them | Export option "Shader Baker" (already in Godot) | grows | none for the shaders themselves |
| Warm them up | `ShaderWarmup` / `ShaderWarmupScreen` (module `shader_warmup`) behind a loading screen | small | a wait on the first start, a shorter one later |
| Compile while playing | nothing (the default) | small | long hitches the first time an effect appears |

All numbers below were measured with a software Vulkan driver (lavapipe, 4 CPU cores) on a test scene with 16 new
material shaders, a shadowed sun and omni light, glow, SSAO and one particle system
(`modules/shader_warmup/tests/project`). Absolute times on a real graphics card are much smaller. The ratios and
the sizes are what to look at.

## What was measured

* **Compile while playing:** the first frame after the scene appeared took **57 s** (Forward+) and **49 s**
  (Mobile). Godot waits for the "ubershader" pipelines of the first draw, so every new material stalls the frame.
* **Warm-up first:** the same scene then had its worst frame at **66 ms** (Forward+) and **60 ms** (Mobile). The
  warm-up itself took 11.5 s (Forward+, empty cache) and 5.8 s (Mobile). The number of pipelines compiled is the
  same in both cases (63 surface, 43 specialization pipelines), so the warm-up covers everything the scene needs.
* **Size of baked shaders:** with "Shader Baker" the pack of the test project grew from 0.03 MB to **14.4 MB**. About
  0.75 MB per distinct material shader, split into a base group (0.14 MB) and an "advanced" group (0.64 MB). A game
  with 300 material shaders would carry far more than the test project. Shipping nothing keeps the pack small and
  moves the cost to the first start.
* **Leaving out rare variants:** the advanced group holds variants that only some games use (motion vectors for TAA
  and FSR2, subsurface scattering, lightmaps, VoxelGI). The new project setting
  `rendering/shader_compiler/shader_baker/leave_out_rare_variants` leaves that group out of the baked pack:
  **14.4 MB -> 3.3 MB (-77%)**. A game that does use those features compiles the missing variants on first use, like
  without the baker. Default: off.
* **What baking saves in time:** the warm-up took 14.1 s without baking, 12.6 s with rare variants left out and 8.7 s
  with everything baked (the rest is pipeline creation by the driver, which no pack can carry).
* **Skipping the warm-up on the second start is not free:** the driver's pipeline cache (`user://vulkan/`) is what
  makes the second start cheap. The software driver keeps none, so a skipped warm-up cost a 6.9 s first frame. On
  real drivers this is smaller, but it has to be measured on the player's hardware class. That is why
  `skip_when_cached` is off by default.

## Using the warm-up

Quick way: make a scene with a `ShaderWarmupScreen` as root, set it as the main scene, fill in `warm_up_paths`
(scenes, meshes, materials to draw once) and `next_scene`. Files in `preload_paths` are only read ahead, the next
scene is read ahead automatically.

Own look: use a `ShaderWarmup` node and the signals `progress_changed(progress, status)` and `finished(skipped)`.

Project-wide settings (module `shader_warmup`):

* `rendering/shader_compiler/warm_up/paths`: added to every node's own list.
* `rendering/shader_compiler/warm_up/skip_when_cached`: default off, see above.
* `rendering/shader_compiler/warm_up/timeout_seconds`: the longest wait for one batch (default 30 s). After a
  timeout the warm-up still finishes but is not remembered.

How it works: the scenes are not run. The node reads the saved scene (meshes, materials, particles, sprites, lights,
environments) and draws one copy of each in a small hidden viewport with the same anti-aliasing and scaling
settings as the main viewport. Scripts, physics and audio are never touched. It waits until the rendering server
reports no pipeline compilation in flight (`RenderingServer.get_rendering_not_ready_reasons()`), then frees the
copies. Equal nodes are drawn once.

What cannot be warmed up: materials and shaders a script creates while playing, materials that are only assigned
by game logic, 3D bodies hidden behind `visibility_range`, UI controls other than `TextureRect`, `ColorRect` and
`NinePatchRect`. Hand such resources over with `warm_up_resource()` or list their files.

With the Compatibility renderer the warm-up runs on every start, because shader programs are built on first draw.

## Not part of this change

* Cutting the baker's FP16/FP32 duplicates or per-GPU-vendor packs: unmeasured.
* An automatic scan of the project for features that need the advanced group (TAA/FSR2, SSS, lightmaps, VoxelGI),
  which would turn `leave_out_rare_variants` on by itself.
* Compressing the pack ("Compress Files") is handled in the export-size work (PCK_COMPRESSION.md).
