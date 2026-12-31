# Occlusion culling: the load guard

Occlusion culling comes from Godot. `OccluderInstance3D` nodes provide occluders. Every frame, rays are cast through a low resolution depth map (Embree, module `raycast`), and every object that lies completely behind the map is not drawn.

This costs CPU, even when nothing is hidden. Whoever switches the setting on without thinking (or a player who switches it on in the graphics options) pays time for nothing in open scenes. The load guard measures this and switches occlusion culling off by itself while it does not pay off.

## How the guard works

Per viewport with occlusion culling, over windows of 30 frames:

1. **Cost**: time to update the scene, cast the rays and build the mips (measured per frame), plus 0.5 µs for every object test.
2. **Benefit**: number of occluded objects times 8 µs (`saved_cost_per_object_us`, roughly the cost of a draw call including the GPU work).
3. **Pause** if the benefit is smaller than the cost, or if the cost is above `max_cost_ms`. During the pause occlusion culling costs nothing, more objects are simply drawn.
4. **Retry** after `retry_seconds` (5 s). If the trial window again shows no benefit, the wait doubles (5, 10, 20, 40 s, with 60 s as the upper limit). When the player enters an area where a lot is occluded, occlusion culling switches itself on again at the next retry.

A pause can never make a visible object disappear. It only makes fewer objects invisible.

Without occluders in the scene (no `OccluderInstance3D`, or none with triangles) nothing is computed at all: no camera rays, no raycast, no mip chain. Before, all of this kept running every frame, even with an empty scene.

## Settings (project settings, group `rendering/occlusion_culling/guard/`)

| Setting | Default | Meaning |
| --- | --- | --- |
| `enabled` | on | Guard on/off. Off = behaviour as in Godot. |
| `max_cost_ms` | 3.0 | Hard upper limit for the cost per frame. |
| `saved_cost_per_object_us` | 8.0 | What an occluded object is worth. Set it higher for heavy objects (expensive shaders, many triangles). |
| `retry_seconds` | 5.0 | Wait after a pause. |

Query in the game: `RenderingServer.viewport_get_occlusion_culling_info(get_viewport().get_viewport_rid())` returns `state` (`disabled`, `off`, `active`, `paused`, `no_occluders`), `pause_reason`, `pause_count`, `update_cost_us`, `estimated_saving_us`, `tested_objects` and `occluded_objects`. With `--verbose` the engine writes every pause to the console.

## Measurements (cloud, 4 cores, lavapipe, 320x200, 2840 to 3588 cubes in the picture)

Test project: `tests/occlusion_guard` (`--scenario=dense|partial|open|none`, `--guard=on|off`, see `main.gd`).

| Scene | State | Cost/frame | Estimated benefit | Drawn |
| --- | --- | --- | --- | --- |
| dense (a wall hides everything) | active | 1.16 ms | 22.7 ms | 0 of 2840 |
| partial (small wall) | active | 1.16 ms | 2.9 ms | 2475, the same number as with the guard off |
| open (occluder hides nothing) | paused (`not_worth`) | 1.16 ms | 0 ms | 2840 |
| no occluder | no_occluders | 0 | 0 | 2840 |

In the open scene the frame time dropped from about 21.9 to 18.9 ms (software rendering, times are only rough). On a real GPU (RTX 3080, Forward+) the pictures with the guard on and off were pixel-identical, but the frame time difference in the open scene (19.23 vs 18.54 ms) was within the noise of about 1 ms. In the test with `retry_seconds=1` the guard paused four times in a row with waits of 1, 2, 4 and 8 s.

## Review of the existing code (`modules/raycast`, `servers/rendering/renderer_scene_occlusion_cull.*`)

- The depth map has `occlusion_rays_per_thread` (512) times the number of threads in pixels. On a machine with 32 threads that is 16384 rays per frame, on 4 threads only 2048. Whoever has many cores therefore pays more, and the cost per frame already grew with the core count before.
- Without occluders, camera rays, raycast, sorting and mips still ran every frame. This is now skipped.
- Every change to an occluder rebuilds the whole Embree scene (all geometries are created again). Many moving occluders (doors, vehicles) are therefore expensive. This is not changed here, the guard only catches it (cost per frame).
- With `jitter_projection` (on by default) the picture repeats every 9 frames, so with a standing camera nothing can be skipped without storing 9 maps. Not built, because it only helps standing cameras.
- Only the first camera counts (the code says so too, "For now just cull on the first camera").
- The guard looks at the CPU cost only and is blind to GPU time: if the game is strongly GPU bound, `saved_cost_per_object_us` should be set higher.

## Files

- `servers/rendering/renderer_scene_occlusion_cull.{h,cpp}`: `OcclusionCullGuard`
- `servers/rendering/renderer_scene_cull.cpp`: counting in `_scene_cull`, call in `render_camera`
- `modules/raycast/raycast_occlusion_cull.{h,cpp}`: skipping without occluders
- `tests/occlusion_guard`: test project
