# What a small particle system costs the CPU, and where the engine spent it

Measured with `tests/particles_bench` (`--case=many`) and the counters patch `tools/godot-noa/bench/particles/pstats.py` (local only, never committed into the engine). Cloud numbers: CPU time of `ParticlesStorage::update_particles()` per frame, Forward+ on a software GPU. The CPU part is independent of the GPU, so the milliseconds are real; GPU time is measured on the PC.

## Before

| Scene | Update time per frame |
|---|---|
| 1 system, 12,800 particles | 0.02 ms |
| 400 systems, 32 particles each (the same 12,800) | 3.1 ms (7.8 us per system) |

Breakdown of the 400 systems (one fine-grained run):

| Part | Share |
|---|---|
| uploading the frame parameters (`buffer_update`) | **36 %** |
| compute list begin and end | 11 % |
| the rest of the process step (binds, push constants, checks) | about 35 % |
| copy pass and bookkeeping | about 18 % |

The frame parameters struct holds 32 attractors and 32 colliders, about **6.6 KB**, and the whole struct was copied for every system in every step, even when no attractor or collider is used.

## Change

Only the prefix the shader reads is uploaded: the header, plus the attractors and colliders that are in use (the arrays come last in the struct). With trails the struct array keeps its full upload. Nothing else changes, the shader sees the same values.

## After

400 systems: **3.1 ms -> 2.3 ms** per frame (-25 %), same particles, same picture. `tests/particles_bench/frame_params_test.gd` checks that colliders and attractors still work (the particles stay on the floor, the pulled system ends up tighter than the loose one).

## What is left, and what would remove it

Each system still costs two compute lists, around ten binds, one push constant and one draw. Merging many small systems into shared buffers and one dispatch (a "batch") would remove most of the remaining 5.8 us per system and the same number of tiny GPU dispatches. It needs shared particle and instance buffers with per-system offsets, a system table in the shaders and a first-instance offset for the draw call, so it is a larger change. Whether it pays depends on the GPU time of 400 tiny dispatches on the PC (`--case=many --systems=400 --amount=32 --gpu-profile`, look at "Update GPUParticles"). Batching only the compute lists was measured and is not worth it: list begin and end are 11 % of the time.

## Running the bench on a GPU that cannot present (`--offscreen`)

An integrated GPU that drives no display can fail to create the swapchain for the window. The bench can render into its `SubViewport` only, with the window viewport switched off and nothing presented:

```
godot --path tests/particles_bench --gpu-profile --gpu-index N -- --case=many --systems=400 --amount=32 --seconds=10 --offscreen
```

`--gpu-index` and `--gpu-profile` are engine flags and go before the `--`. The GPU and CPU profile blocks and the `BENCH` line are printed as usual. Times are for the 960x540 `SubViewport`, so compare runs on the same GPU only.
