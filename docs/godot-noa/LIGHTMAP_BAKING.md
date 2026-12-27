# Lightmap baking: review, measurements and plan

Scope: `LightmapGI` (`scene/3d/lightmap_gi.cpp`) and the GPU lightmapper `modules/lightmapper_rd`.
Real-time GI (SDFGI, BBLight) is a separate topic, see `BBLIGHT.md`.

## How a bake runs today

All phases run on the editor main thread behind a modal progress dialog. The GPU part uses a *local*
`RenderingDevice` of its own (not the one that draws the editor), so it cannot share GPU resources with
the editor's renderer, including the scene ray tracing structures of the path tracer.

| # | Phase (name in `get_last_bake_stats()`) | Where | What it does |
|---|---|---|---|
| 1 | Finding meshes, lights and probes | CPU + main GPU | Walks the scene; per mesh `RS.bake_render_uv2()` renders albedo/emission/ORM into UV2 space (one blocking read-back per mesh). |
| 2 | Begin Bake, Determining optimal atlas size, Blitting albedo and emission | CPU | All mesh charts are packed into **one atlas** (texture array of slices, `max_texture_size` per slice). |
| 3 | Optimizing acceleration structure | CPU | Builds the 128³ grid with triangle clusters that the compute shader walks (`lm_compute.glsl`, `trace_ray`). |
| 4 | Preparing shaders, Un-occluding geometry | GPU | Shader compile, pushes texel positions off walls. |
| 5 | Plot direct lighting | GPU | Per region of `region_size`² texels: one dispatch, then `submit()` + `sync()`. |
| 6 | Integrate indirect lighting | GPU | Per region and per `max_rays_per_pass` (default **4**) rays: dispatch, `submit()` + `sync()`. A high-quality bake (512 rays) is 128 round trips per region and slice, ultra (2048) is 512. |
| 7 | Baking light probes | GPU | `max_rays_per_probe_pass` (64) rays per dispatch. |
| 8 | Denoising | GPU (JNLM) or external `oidnDenoise` | JNLM is a non-local-means compute filter, cost grows with `(2*range+1)²` per texel. OIDN goes through PFM files on disk. |
| 9 | Retrieving textures | GPU to CPU | Read-back of every slice. |
| 10 | Saving and importing lightmap textures | CPU | EXR written, then re-imported as `CompressedTexture2DArray` (BC6H), synchronous. |
| 11 | Building / Saving light data | CPU | Probe tetrahedra, BSP, resource save. |

Since this change the phase list is available after every bake as `LightmapGI.get_last_bake_stats()`
and `LightmapGI.bake_to_file()` bakes without a dialog (build servers, tests, the benchmark below).

## Answers to the questions that started this review

**Is the lightmap already an atlas?** Yes. Every mesh chart is packed into one atlas, stored as one
texture array; the scene draws with that array and a per-instance UV2 scale/offset plus slice index. A
lightmap therefore adds no draw calls and no texture binds per object. A second, giant atlas for the
*materials* is a different thing and usually does not pay off (tiling, mip bleeding, memory, culling);
see the merging section of the plan below.

**Does OIDN take albedo and normals as guidance?** Not for lightmaps. The `RTLightmap` filter of Intel Open
Image Denoise takes only the colour image (plus the `directional` flag), no albedo and no normal. The
`--nrm` file that `_denoise_oidn()` used to write and pass was ignored by that filter and cost a file write per
atlas slice; it is gone. Guided denoising (`RT` filter) is for screen-space images, not for UV-space
atlases. Source: OIDN documentation (<https://www.openimagedenoise.org/documentation.html>).

**OIDN as a package.** The library is Apache 2.0 (<https://www.openimagedenoise.org/>), which allows
redistribution; nothing of it is stored in the repository. `misc/noa/extensions/catalog/oidn.json` is a `tool`
entry for version 2.5.1 with the official release files of the project (checked against sha256 values that were
computed from the downloaded files): `x86_64.linux.tar.gz` (67 MB, 107 MB on disk), `x64.windows.zip` (57 MB, 83 MB),
`arm64.macos.tar.gz` and `x86_64.macos.tar.gz` (51 MB each). There is no official Linux arm64 archive; there the
path of an own build goes into the editor setting `filesystem/tools/oidn/oidn_denoise_path`. The package manager asks
for consent, installs once for the editor (`<editor data folder>/tools/oidn/2.5.1`), and the lightmapper uses
that install when the editor setting is empty. The Lighting window warns when OIDN is selected and neither exists.

**tar.gz in the installer.** The tool installer used to take zip files only. It now also reads `.tar.gz`
(detected by content, so the catalog file name does not matter): the SHA-256 is checked first, then the archive
is streamed through zlib and a ustar reader (GNU long names and pax `path`/`size` records included) into a stage
folder, which replaces the old install in one step at the end. Refused with nothing installed: a name with `..`,
a backslash, a drive or an absolute path, a hard link, a device or fifo, a bad header checksum, a truncated
archive, or more than 4 GB. Symbolic links, which the OIDN Linux and macOS archives use for the library versions
(`libfoo.so -> libfoo.so.1`), are accepted only if they point at a file in the same folder; they are unpacked as a
copy of that file so the install never contains a link. Test: `tools/godot-noa/tests/tar_install` (twelve archives,
good and bad). Measured here with the real files: Linux, Windows and both macOS archives install; with OIDN the
denoise phase of the 256² test bake takes 0.3 s against 5.8 s for JNLM on the same CPU-emulated device.

**Hardware ray queries (`rendering/lightmapping/bake_performance/use_ray_queries`, off by default).** The lightmapper
has its own local rendering device, so the scene acceleration structure of the renderer (PR 559, "scene requests")
cannot be shared; it only uses the same acceleration-structure calls of `RenderingDevice`. With the setting on and
`SUPPORTS_RAY_QUERY` true, `LightmapperRD` builds one BLAS from the triangles it already has (positions and an index
buffer in the order of the triangle buffer, so a primitive index is a triangle index), one TLAS with one instance, and
compiles `lm_compute.glsl` with `USE_RAY_QUERY` (GLSL 4.60 and `GL_EXT_ray_query`, only in that variant; the normal variants stay GLSL 4.50 without the extension). `trace_ray()` then asks the hardware
for the candidates and keeps the rules of the grid traversal (bias, a front face wins over a back face in the same
plane, culling only decides front or back); shadow rays end at the first hit. Without support, or if building the
structure fails, nothing changes: the grid and clusters stay and the bake runs as before (`--verbose` prints which
one is used). Measured here on the software Vulkan device (ray tracing in the CPU driver, quality 1, 786k texels,
3 bounces, probes): direct 10.7 s to 2.8 s, indirect 187.8 s to 32.3 s, probes 0.43 s to 0.12 s. The pictures agree
(mean 0.9057 against 0.9058, mean absolute difference 0.0004, largest 0.026, no texel differs by more than 10 %);
they are not byte-identical because the two methods break ties differently at triangle edges. The real GPU numbers come
from the PC. Test: `rq=0|1` in `tools/godot-noa/tests/lightmap_bake`.

## What the review found

1. **Per-pass round trips.** `submit()` + `sync()` after every 4-ray pass keeps drivers from timing out but
   leaves the GPU idle between passes. A pass is only a few milliseconds long on a fast GPU, so the share of
   idle time can be large. **Done:** `DispatchBatcher` queues several passes per submit, sized from the measured time of
   the previous batch so one submit stays near `rendering/lightmapping/bake_performance/max_submit_time_ms`
   (default 150 ms, far below the 2 s driver timeout; 0 gives the old behaviour). The baked EXR is byte-identical with
   0 and 150 (md5 checked, quality 1, 1024² atlas). On the software Vulkan device the time did not change (it is
   compute bound, so there is no idle time to remove); the gain on a real GPU needs the PC measurement: run the
   benchmark with `submit=0` and `submit=150` and compare the direct, indirect and denoising phases.
2. **Denoising is a large share.** On the software Vulkan device used for these first numbers JNLM took
   about 35 % of a 1024² bake, as much as the whole indirect pass at low quality. A GPU is far faster, so
   this must be re-measured on the PC, but the cost formula says it matters at any speed. OIDN replaces it with
   a better filter, usually at lower cost, if the file round trip is not the bottleneck.
3. **Unused guidance file.** See above: `--nrm` is never used by `RTLightmap`.
4. **Synchronous import.** Phase 10 re-imports through the editor and compresses to BC6H on the main thread.
   It is constant overhead for small scenes and a visible stall for large ones.
5. **Hardware ray queries.** `trace_ray()` walks a grid of triangle clusters in a compute shader. On GPUs with
   `VK_KHR_ray_query` a BLAS built from the same triangle buffer (primitive index equals triangle index) can
   replace it behind the same function signature. The lightmapper has its own device, so only the
   acceleration structure API of `RenderingDevice` (`blas_create`, `tlas_create`) is reused, not the scene
   BVH. Alpha-tested materials need the candidate loop of the ray query, so that is part of the work.
6. **Memory.** Per atlas texel the lightmapper keeps albedo 4 B, emission 8, normal 8, position 16,
   un-occlude 16, light source 8, plus accumulation and destination 2 x 8 B (times 4 for directional
   lightmaps): about **76 B per texel**, **124 B** with directional lightmaps, times the square of the
   supersampling factor. A 4096² slice needs about 1.3 GB, or 2.1 GB when directional.
7. **No CPU lightmapper.** A machine without a Vulkan device cannot bake (a software device such as
   lavapipe works, which is how the numbers here were taken).
8. **Cancel** is checked once per pass or region, so it reacts within one pass (about a second).
   Aborting frees all GPU resources; checked by reading the code, not by an extra test.
9. **Seams, directional lightmaps, shadow mask, probes** exist (seam blending shader, SH L1 with packing,
   shadow mask for one directional light, generated and manual probes). Not present: baked ambient occlusion
   as a separate term, a preview while editing, rebake of changed objects only.

## Comparison with Unity's Lighting window (documentation only)

| Unity (Lighting Settings) | Here |
|---|---|
| Lightmapper: Progressive GPU / CPU | GPU only (`lightmapper_rd`) |
| Direct / Indirect / Environment Samples | one ray count per quality level (`rendering/lightmapping/bake_quality/*`) |
| Bounces (default 2) | `LightmapGI.bounces` (default 3) |
| Indirect Intensity | `bounce_indirect_energy` (applies to bounces) and per light `light_indirect_energy` |
| Albedo Boost | missing |
| Lightmap Resolution (texels per unit) | `texel_scale` (relative) times the mesh size hint |
| Scale In Lightmap (float) | `GeometryInstance3D.gi_lightmap_texel_scale` (float, same idea) |
| Max Lightmap Size | `max_texture_size` |
| Denoiser (OIDN / OptiX / Radeon) | JNLM or OIDN (external program) |
| Directional Mode | `directional` |
| Light mode Baked / Mixed / Realtime | `light_bake_mode` Static / shadow mask / Dynamic |
| Contribute GI | `gi_mode` Static |
| Progressive Updates, Auto Generate | missing |
| Baked Ambient Occlusion | missing |
| Adaptive Probe Volumes | `LightmapProbe` and generated probes, no streaming |

## Plan, ordered by expected gain per effort

1. This change: phase times, `bake_to_file`, benchmark kit. No behaviour change.
2. One **Lighting window** (Unity's Lighting window as the model): bake settings in one place with presets,
   a time and memory estimate that is calibrated by the last real bake on this machine, bake button.
3. **OIDN as a tool package** (done): one click install, auto-detected path, the unused normal file is gone; tar.gz installs.
4. **Batched passes** (item 1 above): built, measured on the PC next.
5. **Ray queries** for the bake, compute fallback with the same result (built, off until measured on the PC).
6. **Preview and partial rebake** on a worker thread, only for what changed.
7. Merging (separate, off by default): per room or cell for Mobile and Compatibility, HLOD with a baked atlas
   for the distance. Not for Forward+, where the scene is already instanced and merging made shadows and
   culling worse (`STATIC_SHADOW_CACHE.md`).

## Benchmark

`tools/godot-noa/tests/lightmap_bake` builds a room with pillars and lights, bakes it with
`bake_to_file()` and prints the phase table:

```
godot --editor --path tools/godot-noa/tests/lightmap_bake -- quality=1 pillars=12 bounces=3 denoise=1 texel=3
```

Add `submit=0` (one pass per GPU submission, the old behaviour) or `submit=150` (the default) to compare the batching.

Arguments: `quality` 0 to 3, `pillars`, `bounces`, `denoise` 0/1, `texel` (LightmapGI texel scale), `probes` 0/1.
Run it twice and use the second run: the first one includes shader and import caches.

First numbers (software Vulkan device, 4 CPU cores, `quality=0 bounces=2 denoise=1`, second run):

| texel | atlas | direct | indirect | denoise | save and import | total |
|---|---|---|---|---|---|---|
| 1 | 256² | 1.6 s | 7.2 s | 5.8 s | 2.0 s | 18.7 s |
| 3 | 1024² | 9.7 s | 61.1 s | 45.0 s | 1.7 s | 119.9 s |

These show the shape (indirect and denoise dominate, the CPU-side phases are small and constant), not what a
GPU does. The PC numbers (RTX 5090, RTX 3080, AMD iGPU) are the reference.
