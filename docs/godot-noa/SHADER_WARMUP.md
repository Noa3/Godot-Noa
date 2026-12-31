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

With asynchronous shader compilation on (Hide or Placeholder mode, the default for new Forward+ projects) the screen stays
on top of `next_scene` until its objects show their real materials (`get_pending_shader_compilations()` is 0), at
most `hold_timeout` seconds (default 5). The level runs underneath during that time, see `ASYNC_SHADERS.md`.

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

## Recording what a game really needs (PSO trace)

A scene file does not show materials and meshes that scripts create while the game runs. `PSOTrace` records them.
It works like Unity's `GraphicsStateCollection` (public docs: `BeginTrace`/`EndTrace`, saved as a file, merged by
appending, development builds only), not like Unreal's PSO precaching, which derives the pipelines from the loaded
components without a recording run (Godot already does that for the meshes it loads, with its ubershaders).

* Record: `PSOTrace.start_recording()`, play, `PSOTrace.save("res://game.psotrace")`. Or turn on the project setting
  `rendering/shader_compiler/pso_trace/record`: the game records from the first frame and writes
  `rendering/shader_compiler/pso_trace/output_path` when it quits. Several runs and several testers add up
  (`save` merges, `merge_files` combines files).
* Use: list the `.psotrace` file in `ShaderWarmup.warm_up_paths` (and add `*.psotrace` to the export's include
  filter). Surfaces that do not fit any more are skipped.
* The file holds shader code, vertex format flags and the primitive type per surface, and the optional shader
  groups the game turned on. It holds nothing tied to a graphics card or driver. Unity recommends one collection per
  graphics API and platform because it stores graphics states; this file stores less, and Godot builds the rest of
  the state itself.
* Only editor and debug builds can record. A release export has none of the recorder (the code is compiled out).
* Shader Baker: `rendering/shader_compiler/shader_baker/pso_traces` lists traces. If one can be read, the baker
  bakes the rare variants only when a trace used them. Measured with the test project: a trace that used them gave
  a 14.4 MB pack, a trace that did not gave 3.3 MB. This is more exact than `leave_out_rare_variants`, which
  guesses. A game that is not covered by the recorded play (a level nobody played) falls back to compiling on first
  use, as before.

What it does and does not do (measured with the software driver, 8 surfaces created by a script):

* The replay moves the shader compilation in front of the game: the shader cache had 30 misses in the run without a
  trace and none for the real objects after the replay.
* It cannot hand finished pipelines to the real material later (Godot keeps pipelines per shader object). The
  rest of the first-frame cost on the software driver (4.6 s without a trace, 2.5 s after a replay) is that driver
  compiling at the first draw, and it has no cache to share. On real drivers the pipeline cache they keep can make
  the second creation cheap. This was not measurable here. Measure it on the PC.
* 2D (canvas) and particle shaders and special states such as lightmaps are not recorded.

## Not part of this change

* Cutting the baker's FP16/FP32 duplicates or per-GPU-vendor packs: unmeasured.
* An automatic scan of the project for features that need the advanced group (TAA/FSR2, SSS, lightmaps, VoxelGI),
  which would turn `leave_out_rare_variants` on by itself.
* Compressing the pack ("Compress Files") is handled in the export-size work (PCK_COMPRESSION.md).

See also [ASYNC_SHADERS.md](ASYNC_SHADERS.md): objects can also skip the shader wait on their own (Hide or Placeholder mode), and the warm-up waits for them.
