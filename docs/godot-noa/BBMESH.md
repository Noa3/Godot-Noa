# BBMesh (Budget Based Mesh) - prototype

Cluster LOD in `modules/bb_mesh`. **On by default** (module and project setting `rendering/bb_mesh/enabled`; `rendering/bb_mesh/auto_apply` for automatic use of large static meshes exists but stays off until the GPU test passes; `min_triangles` = 20000).
Disable at build time with `scons module_bb_mesh_enabled=no`; when off it is not compiled.

- `BBMeshData.build_from_mesh(mesh, surface)` builds a cluster hierarchy (meshoptimizer: meshlets, grouping, simplification with a locked border). It is saveable as a Resource.
- `BBMeshInstance` (a MeshInstance3D) selects clusters per camera at runtime, either by pixel threshold (`error_threshold_px`) or by triangle budget (`triangle_budget` > 0, a binary search over the threshold).
- Sources: public papers and talks, plus meshoptimizer (MIT). No Unreal code and no code taken from Godotite.

Known limits: selection runs on the CPU and the index buffer is rebuilt when the selection changes (no GPU-driven rendering); static triangle meshes only; vertices on UV or normal seams stay locked as border; node scale is ignored (error and distance cancel out for uniform scale). Ray tracing does not use the clusters; it should get a simplified mesh version per mesh (to be agreed with the NVIDIA ray tracing thread, entry point mesh_storage).

## Budgets

- `error_threshold_px` is the quality target. Budgets only cap the triangle count by raising the threshold; they never add detail beyond it.
- `BBMeshInstance.triangle_budget`: cap per instance.
- Project setting `rendering/bb_mesh/view_triangle_budget`: cap for the whole view, shared by all instances through one common pixel threshold, so distant or small objects lose detail first and frame times stay steady.

Benchmark: `tests/bb_mesh_benchmark` (see `main.gd` header, `compare_shots.py` for the popping indicator).

## CPU cost (what was changed after the first GPU test)

- The ArrayMesh is created once; later selections only rewrite the index buffer (with some slack capacity, padded with degenerate triangles). If the selection leaves the capacity band, the surface is replaced on the server using vertex data converted once per `BBMeshData`.
- A selection is redone only when the camera moved by more than 2 % of its distance to the mesh, or settings changed.
- `rendering/bb_mesh/max_cluster_tests_per_frame` limits the work per frame; the instance that waited longest goes first.
- Cluster tests use squared distances (no square root); budgets use a histogram over the threshold instead of repeated selection.
- Benchmark: `BBMeshInstance.get_scheduler_time_ms()` is reported as `bbmesh_cpu_ms` in the JSON.

## Two-pass Hi-Z occlusion: measured, not merged

A two-pass Hi-Z occlusion test for the GPU path was built and measured (PR 1199, branches `claude/bbmesh-hiz` and
`claude/bbmesh-hiz-profile`, both kept). It is correct (0 differing pixels against the version without it, after a
sampling bug at coarse pyramid levels was fixed) but it does not pay off, so it is not part of the engine.
GPU ms at 1080p, plain meshes / BBMesh CPU path / GPU no culling / GPU culling / GPU with Hi-Z:

| Scene | RTX 5090 | AMD iGPU |
| --- | --- | --- |
| heavy, 600 instances | 2.45 / 0.26 / 0.69 / 0.66 / 1.50 | 50.68 / 8.47 / 8.40 / 7.79 / 8.83 |
| heavy, 3000 instances | 12.02 / 1.83 / 3.29 / 3.09 / 6.62 | not run |
| open, 120 instances | 0.36 / 0.18 / 0.33 / 0.35 / 0.53 | 8.23 / 4.82 / 4.14 / 3.78 / 4.17 |
| occluded, 120 instances | 0.41 / 0.11 / 0.16 / 0.18 / 0.30 | 9.50 / 2.46 / 2.14 / 2.08 / 1.95 |

The resolve step (re-testing every cluster against the depth pyramid) is the largest part: 0.77 ms (600) and 3.68 ms
(3000) on the 5090, 1.25 ms (600) on the iGPU. Even with a free resolve, heavy 3000 on the 5090 would be about 3.0 ms
against 3.1 ms without Hi-Z, and heavy 600 on the iGPU about 7.6 against 7.8 ms. Only the occluded scene on the iGPU
gains (about 0.4 ms). Decision: keep the normal GPU culling (frustum, normal cones), drop Hi-Z. A fallback for frames
without a depth pyramid (MSAA etc.) would have cost 0.2 to 0.7 ms more.

## GPU path: when to use it (measured, PC)

After merging neighboring clusters into one indirect draw (`bb_mesh_gpu.cpp`, select shader), the RTX 5090 numbers for
the GPU path with culling, before -> now (BBMesh CPU path for reference): GPU ms heavy 600 0.66 -> 0.44 (0.22), open 120
0.35 -> 0.19 (0.17), occluded 120 0.18 -> 0.13 (0.08); CPU ms heavy 600 1.52 -> 0.99 (0.48), heavy 3000 9.62 -> 5.22
(1.38). Draws with culling: 6683 / 32773 / 2295 / 997. On the AMD iGPU the GPU time is unchanged within noise (heavy 600:
7.68 ms against 8.58 ms for the CPU path). The draw count explained the GPU time, but the CPU path still wins on a
strong GPU. Advice: `rendering/bb_mesh/gpu` stays off by default; use the GPU path on weak GPUs, the CPU path on strong
ones. No further tuning planned.

## Ray tracing and path tracing

Index updates of a mesh surface invalidate its acceleration structure (BLAS), and the path tracer reads the surface buffers directly. A camera dependent selection would therefore rebuild the BLAS whenever it changes.

While ray tracing is active (`RenderingServer.get_effective_raytracing_mode() != OFF`), `BBMeshInstance` therefore shows a stable, camera independent version: the cut through the hierarchy whose error is at most `rendering/bb_mesh/rt_error_fraction` (default 0.001) times the mesh radius. It is built once (no padding triangles) and not touched again, so the BLAS stays cached. When ray tracing is switched off the instance returns to the camera dependent selection.
