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
