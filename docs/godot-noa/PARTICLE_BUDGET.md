# Thinning out far particles and a limit for the whole game

Two things against too many particles at once. Both work through the `amount_ratio` thinning that already exists, need no new compute pass, and change nothing for systems that are not thinned (see below).

## What is new

| What | Where | Default |
|---|---|---|
| **Distance reduction:** the farther a system is from the camera, the fewer particles it emits | project settings `rendering/particles/distance_reduction/*` | **off** (existing projects look as before) |
| **Limit for the whole game:** sum of the expected living particles over all systems that are simulated in a frame | `rendering/particles/budget/max_particles` | **1,000,000**, 0 = no limit |
| Per system switch | `GPUParticles3D.distance_reduction` | **off** in the class and so in every scene of an existing project (a scene file without the property loads as off). A `GPUParticles3D` added in the editor starts with it **on**. Only matters when the distance reduction or the limit reduces something. |
| Change at runtime | `RenderingServer.particles_set_budget()`, `particles_set_distance_reduction_enabled()`, `particles_set_distance_reduction_range()` | |
| See what a system really emits right now | `GPUParticles3D.get_applied_amount_ratio()` | |

Distance reduction settings: `start_distance` (30 m, full amount up to here), `end_distance` (120 m, the minimum from here on), `min_ratio` (0.15). In between the curve is smooth (smoothstep).

## How it works

- Every system that is simulated in a frame gets a ratio: the developer's `amount_ratio` times the distance factor. With the distance reduction off and under the limit, it is **exactly** `amount_ratio`, as before.
- When the sum of `amount x ratio` is above the limit, one common factor lambda is searched so that the sum meets the limit. Each system gets `ratio x lambda^exponent`. The exponent is large for far and small systems and small for near and large ones, so **far and small effects give up first and most**, near large ones least. The limit never takes a system below 2% of its value. Systems with `distance_reduction = false` (the default for nodes of existing scenes) and 2D particles are counted but not reduced.
- **No popping:** the engine rolls the ratio for each particle when it restarts (`AMOUNT_RATIO`). Particles that are alive are never touched. When the ratio falls, the system gets thinner over one lifetime. The value is also smoothed with a time constant of about 0.4 s.
- The first time the limit is exceeded (and for every new limit) a warning is printed **once** in the debugger.
- The distance is the distance from the camera to the nearest point of the system's visibility AABB (the nearest camera if there are several). A very large AABB therefore makes a system count as "near". The distance comes from the previous frame's culling.

## What it does not do

- It does **not** save compute or draw calls: buffers, compute passes and draw calls stay at `amount` slots (the "only living particles" change is a separate step). What is saved is what depends on living particles: filled pixels, blending, lighting, process shader work of the living particles.
- Custom process shaders are only thinned if they read `AMOUNT_RATIO` (`ParticleProcessMaterial` does).
- GPUParticles2D is not thinned.

## Suggestion for new projects

The distance reduction changes how far effects look, so it is off for existing projects. For **new** projects I would turn it on (project templates set `rendering/particles/distance_reduction/enabled=true`): the loss is hardly visible at 30 to 120 m and scenes with many effects stay smoother. This is not built in yet; it is Noa's decision.

## Measured (cloud, software GPU, counts and ratios only)

Scene `tests/particles_bench` `--case=far`: 60 systems with 500 slots each (30,000), in a row from 6 m to 240 m in front of the camera, unshaded billboard quads.

| Run | living particles (read from the buffer) | frame time (software GPU, relative only) |
|---|---|---|
| both off | 30,000 | 61.5 ms |
| distance reduction on (30/120 m, 0.15) | 12,115 | 42.6 ms |
| limit only, 12,000 | 11,942 and 12,043 | 41.9 ms |

Picture comparison (fixed seed, `--fixed-fps 60`, frame 240): in the area of the near systems (under 30 m) **0 of about 9,000 particle pixels** differ, in the far band 77 of 1,700. These numbers are a first indication; what it saves on a real map only the PC shows.

Test: `godot --path tests/particles_bench res://budget_test.tscn` (11 checks: off = as before, distance curve, per-system opt-out, the limit meets its value within 5%, far systems give up more, limit lifted = back to normal). Passes on Vulkan and Compatibility.

## Measuring on the PC (RTX 5090)

```
# without thinning
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --seconds=10
# with thinning: put this in tests/particles_bench/override.cfg
#   [rendering]
#   particles/distance_reduction/enabled=true
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --seconds=10
# limit only
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --budget=100000 --seconds=10
```

The scene prints `BENCH case=far ... frame_ms=...` and, with `--gpu-profile`, the GPU time per pass. Delete `override.cfg` afterwards.
