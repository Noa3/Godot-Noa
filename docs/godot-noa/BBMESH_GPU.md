# BBMesh on the GPU - design note (stage 1)

Goal: extremely fine geometry (millions of triangles, dense forests, sharp shadows on them) by moving
BBMesh's cluster selection and culling from the CPU to compute shaders, drawn with indirect draws.
Everything stays switchable, the CPU path (`BBMeshInstance`, PR #54/#58) stays as the fallback for
Mobile and Compatibility. Only public techniques are used (cluster hierarchies, two-pass occlusion
culling with a depth pyramid, indirect multi-draw); no Unreal code.

## What the current renderer already gives us (checked in master c068a01a)

| Need | State | Where |
|---|---|---|
| Indirect draws | `RD::draw_list_draw_indirect(list, use_indices, buffer, offset, draw_count, stride)`; used for multimesh (GPU particles) | `rendering_device.h`, `render_forward_clustered.cpp` (indirect branch of the draw loop) |
| Multi-draw and first instance | `multiDrawIndirect` and `drawIndirectFirstInstance` are enabled in the Vulkan driver when supported | `rendering_device_driver_vulkan.cpp` |
| Indirect with a GPU-written count | In the driver (`command_render_draw_indexed_indirect_count`), **not exposed in `RenderingDevice`** | needs a small RD addition |
| Per-instance data | Instance data lives in a storage buffer; the vertex shader reads it with `gl_InstanceIndex`. A draw command's `firstInstance` can therefore pick the BBMesh instance without touching the material shaders | `scene_forward_clustered.glsl` |
| Depth pyramid | Only for SSR, built from the current frame's depth. There is **no previous-frame depth pyramid** for occlusion culling | `effects/ss_effects` |
| Compute culling of cluster lists | None (CPU culling via `RendererSceneCull`) | - |
| Mesh shaders | Not exposed in RD or the driver. Only an option for later, on NVIDIA/AMD, behind a feature check | - |

## Design

### Data (per `BBMeshData`, uploaded once)
- The original vertex buffer, unchanged. A second index buffer holds all cluster indices one after another (about 2x the leaf indices).
- Cluster table, 48 bytes each: self bounding sphere and error, parent bounding sphere and error, index offset, index count.
- Per instance: model matrix (already in the instance data), index of its mesh's cluster range, its slot in the render list.

### Per frame, per view (main camera, later each shadow cascade/cube face)
1. **Select + cull (compute).** One thread per (instance, cluster): keep the cluster if `self_error_px <= threshold < parent_error_px` (the same rule as `BBMeshData::select_into`), inside the frustum, not hidden by the previous depth pyramid. Survivors append a `DrawIndexedIndirectCommand {indexCount, 1, firstIndex, vertexOffset 0, firstInstance = instance slot}` to the compacted command list of their render-list item, and bump that item's draw count.
2. **Draw.** The existing render list item (one per instance and surface, so the material pipelines, sorting, motion vectors, TAA and decals all stay as they are) calls `draw_list_draw_indirect` on its command range instead of `draw_list_draw`. This is the same hook the multimesh indirect branch already uses.
3. **Occlusion (two passes, stage 2b).** Pass A draws what was visible last frame, the depth pyramid is built from that depth, pass B tests everything else against the new pyramid and draws what became visible. Needs a persistent per-cluster "visible last frame" bit buffer and one depth pyramid per view. Stage 2a ships with frustum and error culling only.

### Visibility buffer or not
A visibility buffer (triangle id in a G-buffer, materials resolved in a later pass) removes quad overdraw for pixel-sized triangles, but it would replace the forward material path: every material shader (including user shaders) would have to be resolved from vertex data in a compute/fullscreen pass, and transparency, decals, SSS, hair and the path tracer interplay all change. That is a rewrite, not a module. Decision: **keep forward materials** and draw clusters through them. Quad overdraw is measured first; the cluster error threshold already keeps triangles near 1 px. A software rasteriser for tiny triangles or a visibility buffer for opaque static geometry is stage 5b, only if the measurement shows overdraw dominating.

### Materials, shadows, motion vectors
- **Materials:** unchanged, one pipeline per render-list item as today.
- **Shadows:** same compute pass per shadow view (the clusters are selected for the light's view with the same pixel threshold relative to the *main* camera's distance, so the shadow does not pop differently from the lit surface). Cascades and cube faces are separate dispatches writing separate command ranges.
- **Motion vectors / TAA:** the instance data already holds the previous transform. A cluster change between frames is a LOD change below the pixel threshold, which TAA hides; optional dither fade later.
- **Ray tracing:** unchanged from #58: while ray tracing is active the stable simplified mesh is used and the GPU selection is skipped for that instance.

## Stages

1. **This note.** Done when reviewed.
2. **Select + cull + indirect draw (main view).** Build the GPU cluster tables, the select/cull compute shader, expose `draw_list_draw_indirect_count` in RD, hook the draw loop, project setting `rendering/bb_mesh/gpu` (default on when supported). 2b: previous-frame depth pyramid and two-pass occlusion.
3. **Shadows** with the same clusters.
4. **Instances in masses (foliage).** Two levels: instance culling first (frustum, distance, size), then clusters only for surviving instances through an indirect dispatch. Target millions of instances with a handful of draw items.
5. **Streaming** of cluster data (coarse levels resident, fine levels on demand); 5b software rasteriser for tiny triangles or visibility buffer, only if measured.

## Build and switches
- Code in `servers/rendering/renderer_rd/bbmesh/` plus shaders in `renderer_rd/shaders/bbmesh/`, compiled only when the module is enabled (`MODULE_BB_MESH_ENABLED`), so `module_bb_mesh_enabled=no` leaves it out of the build and of exports (slim export detection).
- Project settings: `rendering/bb_mesh/enabled` (existing), `rendering/bb_mesh/gpu` (new). Used only on Forward+ with `multiDrawIndirect` and `drawIndirectFirstInstance`; otherwise the CPU path runs.
- Touches shared renderer files (`render_forward_clustered.cpp` draw loop, `rendering_device.*`, `mesh_storage.*`), also edited by the path tracer work: those edits are small and agreed first.

## Measurement plan
- Benchmark scene `tests/bb_mesh_benchmark` extended: several million source triangles with many different meshes, shadows on, plus a forest mode (many instances of few meshes).
- Per run (JSON): CPU frame time, GPU frame time (render time), selected triangles, draw commands, culling pass time, with a warm-up. Compared: normal meshes, CPU BBMesh, GPU BBMesh.
- Popping: frame sequence with `compare_shots.py`, thresholds 1 px and 0.5 px.
- Release build only for timings (dev builds are about 6x slower on the CPU side).

## Open points
- Whether `drawIndirectCount` (Vulkan 1.2) is widely enough available to rely on; fallback is a fixed command count with zero-sized draws.
- The size of the command buffer (cap per frame, setting) and what happens when it overflows (drop the finest clusters of the farthest instances).
- Exact placement of the previous-frame depth pyramid so it works with the path tracer's and the upscalers' (DLSS/FSR) render scale.

## Stage 2a status (frustum and normal cone culling, draw through the renderer)
- `BBMeshInstance` with `rendering/bb_mesh/gpu` on (Forward+ only, **off by default** until measured on real GPUs) keeps
  one surface with the indices of all clusters. `BBMeshGPU::select_view()` writes `DrawIndexedIndirectCommand`s every
  frame; `RenderForwardClustered::_render_list_template` draws them with `draw_list_draw_indirect_count` (hook:
  `MeshStorage::mesh_surface_set_cluster_draw`). The instance index comes from the push constant, so firstInstance is 0.
- Two command sets per instance: color and depth passes use the culled set, shadow passes a set without view culling
  (a caster outside the frustum or facing away from the camera still throws a shadow into view).
- Culling in the compute shader: LOD error rule (as before), frustum (object-space planes; needs a uniform scale),
  normal cones (`BBMeshData::get_cones()`, meshoptimizer-style axis and cutoff from the triangle normals, front faces
  clockwise). Cones only when the material culls back faces (`cone_culling` Automatic/On/Off); mirrored transforms and
  non-uniform scale disable view culling for that instance.
- Tests: `tests/bb_mesh_gpu` (selection = CPU), `tests/bb_mesh_gpu_draw` (picture and shadow identical to the CPU path,
  cone/frustum counts), `tests/bb_mesh_benchmark/run_gpu_compare.sh` (four configurations on a real GPU).
- Next: two-pass Hi-Z occlusion (stage 2b).

## Draw count: runs of neighbouring clusters (measured, PC)

The RTX 5090 benchmark (Hi-Z branch, 1080p, heavy scene) showed the GPU path spending more GPU time than the CPU path
for the same triangles (3000 instances: 3.1 ms against 1.8 ms), spread over the depth pre-pass, shadow and opaque passes,
i.e. in the draws themselves. A cluster holds about 100 triangles, so one instance needed hundreds of indirect draws per
pass. Our reading (not measured on the GPU yet): the per-draw cost of the command processor dominates, not the triangles.

The select shader therefore merges selected clusters whose index ranges follow each other into one draw (runs never
cross a multiple of 32 cluster ids, so every thread decides alone whether it starts a run; the shadow set and the view
set are merged separately). Triangles are unchanged (tests: GPU index count equals the CPU selection, pictures
identical). Draws on lavapipe, cluster counts 1757 to 2992, per camera distance: sphere 60 to 9, terrain 840 to 175,
capsule 74 to 21. `BBMeshInstance.get_gpu_cluster_count()` now returns the draws, and the benchmark prints them.
