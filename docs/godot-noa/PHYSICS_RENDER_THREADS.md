# Separating physics and rendering

## What Godot already separates

- **Its own clock.** Physics runs at a fixed rate (`physics/common/physics_ticks_per_second`, default 60); the picture runs as fast as the GPU allows.
- **Physics interpolation** (`physics/common/physics_interpolation`) smooths motion between two physics steps. **Off** by default. Useful on monitors above the physics rate (for example 144 Hz with 60 ticks).
- **Separate threads.** `physics/3d/run_on_separate_thread` and `physics/2d/run_on_separate_thread` run the physics server in its own thread, and `rendering/driver/threads/thread_model` = *Multi-Threaded* does the same for rendering. All three are **off** by default.
- Not separated: scripts (`_physics_process`) and the physics step share the same main loop. If a step takes too long, the picture stalls too. A separate physics thread only partly changes that (see below).

## What this fork does

1. **New 3D templates** (`3d_high`, `3d_light`) switch physics interpolation on. The templates' free camera moves in `_process` and therefore has `physics_interpolation_mode = Off`. Existing projects and the 2D template are unchanged.
2. **Netcode adjusted.** `NetInterpolator` moves remote objects from its buffer in every drawn frame. With physics interpolation that would only be visible once per tick, so it sets `physics_interpolation_mode` of its target to *Off* while interpolating (if the mode was still *Inherit*) and gives it back when it leaves the tree. `NetPredictor` moves the correction's visual offset (`visual_path`) in the physics step with interpolation instead of in `_process`, so it moves smoothly.
3. **Measuring tool** `tools/godot-noa/bench/physics-render-threads` (see there).
4. **Separate threads stay off by default** until a PC measurement shows they are stable and faster. Only then will they become the default for new projects (through the templates, not for existing projects).

## Rules for scripts and add-ons with a separate physics thread

- Query the space state (`get_world_3d().direct_space_state`, also 2D) **only in the physics step** (`_physics_process`), otherwise you get "Space state is inaccessible right now".
- Move physics objects in the physics step, not in `_process`. What is moved in `_process` (camera, effects) needs `physics_interpolation_mode = Off` when interpolation is on (or `reset_physics_interpolation()` after a jump).
- The fork's own modules that touch physics query the space state only in the physics step (checked: `spatial_audio`, `large_world` `ProjectileTracer3D`; `FloatingOrigin` calls `reset_physics_interpolation()` after shifting).

## Stability measurement in the cloud

Measuring project, editor build with Godot Physics and Jolt, Vulkan through lavapipe (CPU, so only 30 to 48 fps and the timings mean little). 7 configurations times 2 physics engines, 5 s each, 120 bodies in 2D and 3D: **no error or warning lines, all space queries and all tracer hits correct, and body positions after 180 physics steps are identical across all configurations of one engine** (threads and interpolation do not change the result). The mover's smoothness improves with interpolation (variation 0.11 against 0.2 to 0.35).

Still open (needs a PC with a real GPU): frame times with 300+ bodies, the rendering thread on NVIDIA and AMD, a test at 144 Hz and above, a check of the templates on screen.
