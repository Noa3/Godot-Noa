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

## Ray tracing and path tracing

Index updates of a mesh surface invalidate its acceleration structure (BLAS), and the path tracer reads the surface buffers directly. A camera dependent selection would therefore rebuild the BLAS whenever it changes.

While ray tracing is active (`RenderingServer.get_effective_raytracing_mode() != OFF`), `BBMeshInstance` therefore shows a stable, camera independent version: the cut through the hierarchy whose error is at most `rendering/bb_mesh/rt_error_fraction` (default 0.001) times the mesh radius. It is built once (no padding triangles) and not touched again, so the BLAS stays cached. When ray tracing is switched off the instance returns to the camera dependent selection.
