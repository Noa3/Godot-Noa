# Global illumination review (2026-12-26)

Scope: how every real-time and baked GI path works in this fork's code, what it costs, where it is really weak,
and whether SDFGI is still the right base for BBLight. Baked light (LightmapGI, the lightmapper) is covered here
only as a comparison; it has its own thread.

What is measured and what is not: numbers marked **(measured)** come from our own runs (the PC with the real GPU,
or the cloud with lavapipe, a software Vulkan that does *not* filter 3D textures like a real GPU, see "Test
methodology"). Numbers marked **(computed)** come from texture formats and loop counts in the code. Everything
else is a judgement. GPU times on real cards for the SDFGI passes have not been measured yet (see "Gaps").

## 1. The paths, as they are in the code

| Path | Where | What happens per frame | What the surface shader reads |
|---|---|---|---|
| Ambient / sky | `environment` ambient light, sky radiance, `ReflectionProbe` | Nothing indirect is computed. The sky is filtered to a radiance map once per change. | One irradiance lookup, no occlusion. |
| LightmapGI | `scene/3d/lightmap_gi.cpp`, `lightmapper_rd.cpp` | Nothing at runtime. Baked in the editor with a GPU path tracer. | Lightmap texture array via UV2, L1 SH probes for dynamic objects. |
| VoxelGI | `scene/3d/voxel_gi.cpp`, `voxel_gi.glsl`, `gi.cpp` | Static: nothing. With "dynamic objects" the baked voxel grid is re-lit by a compute pass. | 4 or 6 cones per pixel through a 3D texture (`voxel_gi/quality`), up to 8 boxes per view. |
| SDFGI | `GI::SDFGI` in `servers/rendering/renderer_rd/environment/gi.cpp`, shaders `sdfgi_*.glsl`, lookup in `gi.glsl` | See below. | Per pixel in a compute pass (`process_gi`, full or half resolution): 8-probe weighted lookup for diffuse, SDF ray march for specular. Forward+ only. |
| SSIL, SSAO | `effects/ss_effects.cpp` | Screen-space horizon pass at full or half size, adaptive importance map, blur, reads the previous lit frame. | Added to ambient light. Only what is on screen. |
| Path tracing (fork) | separate thread | Reference quality, needs ray tracing hardware. | Not a real-time path. |

### SDFGI in detail

Each frame, in order:

1. **Cascades** (up to 8, default 4): a 128³ R8 distance field around the camera, cell size doubling per cascade
   (`sdfgi/min_cell_size` 0.2 m by default). When the camera moves by a cell, the border slab is re-voxelized by
   rendering the scene geometry from three axes into albedo/emission/normal targets (`render_sdfgi`).
2. **Light cache**: every solid voxel stores direct light (RGBE9995) plus two anisotropic weight textures. Static
   lights are cached, up to 128 dynamic lights are re-evaluated in slices (`frames_to_update_lights`, 1 to 16 frames).
   `bounce_feedback` adds the probe light back into the surface voxels.
3. **Probes**: `PROBE_DIVISOR` 16 gives 9 probes per axis per cascade (729), one every 16 cells, so 3.2 m in the
   finest cascade. Each probe shoots 8 to 128 rays per frame through the SDF (sphere tracing, hit when the distance
   is below 0.05 cell), reads the light cache at the hit, and accumulates 16 SH coefficients over a history of
   `frames_to_converge` frames (5 to 30).
4. **Lookup** (`gi.glsl`): trilinear blend of the 8 probes around the pixel, weighted by the normal, with blending
   between cascades at their borders; reflections march the SDF per pixel.

Costs:

- **Memory (computed):** per cascade the five 128³ textures take 2 (SDF) + 2 (backup) + 8 (light) + 8 + 4 (aniso)
  = 24 MB, plus occlusion data and the solid-cell buffer, so about 25 to 30 MB per cascade, 100 to 120 MB for the
  default 4. With BBLight dynamic objects: one more SDF backup per cascade (2 MB) and the field atlas (default cap
  16 MB).
- **Probe rays (computed):** 729 probes × cascades × ray count per frame. With 4 cascades and 16 rays that is
  about 47 000 rays per frame, each a few dozen SDF samples. Cheap against the per-pixel part.
- **Per pixel:** the lookup is 8 probe fetches plus, for specular, an SDF march. This is the part that scales with
  resolution, which is why half resolution exists (`gi/use_half_resolution`).
- **GPU time on a real card:** not measured by us. Upstream's own numbers say SDFGI is among the most expensive
  Forward+ features. Our measurement plan is in "Plan".

## 2. Real weaknesses (what we have seen, not what the manual says)

SDFGI:

1. **Thin walls leak.** The field is 1 byte per cell and the finest cell is 0.2 m. A wall thinner than about two
   cells has holes and a flat field, so probes inside or beside it hold the light of the other side. **(measured)**
   closed test room, sun on, mean luminance inside: stock 0.0202; BBLight probe visibility 0.0014 at 0.3 m walls
   (cloud). The PC with a real GPU leaks more than the cloud at all thicknesses: 0.3 m 0.098 → 0.020, 0.2 m 0.128 →
   0.063, 0.1 m 0.181 → 0.108 (stock → BBLight, PR 394 @5d617d5fca). Open work, see "Thin walls".
2. **Moving objects do nothing** in stock SDFGI: no shadow in the GI, no bounce. BBLight stages 3a to 3c add proxies
   and mesh distance fields. On the PC the moving L-shaped door test blocks only about 42 % of what the same static
   shape blocks, and the moving-box bounce reaches 72 % (image) to 80 % (probes) of a static box **(measured)**.
3. **Resolution:** probes every 3.2 m, 0.2 m voxels. Small contact shadows and indirect detail are missing; this is
   what the planned detail pass (stage 4) is for.
4. **Latency:** a light change needs `frames_to_converge` frames to show (5 to 30) plus the light-update slices.
5. **Forward+ only**, and all cascades are rebuilt when the environment or cascade count changes.
6. **Cascade scrolling** can pop where the probe lattice moves.

VoxelGI: one box per volume, bake required, memory grows with the volume's resolution, also leaks through thin
geometry (same voxel resolution problem), cone tracing cost per pixel multiplied by the number of overlapping boxes.
SSIL/SSAO: no off-screen light, halos, noise at half size. They refine other GI, they do not replace it.
Ambient/reflection probes: no occlusion at all; the cheap fallback for Compatibility and weak devices.

## 3. Test methodology: what the cloud can and cannot say

Found while chasing the thin-wall leak: **lavapipe returns nearest-neighbour values for the SDFGI 3D texture
although the sampler is linear.** A GPU-side ray log (`BBRAYLOG`, debug builds, PR 394 @43b850ec57) shows every
step's value equal to the CPU's nearest value (2, 4, 7, 0), never the linear one (1.6, 3.6, 7.0, -0.2). So the
cloud's SDFGI images (moire stripes, darker rooms) are not an absolute reference for anything that depends on field
filtering. The cloud stays valid for: crashes, shader compile errors, relative before/after of logic changes that
do not depend on filtering, and API validation. Final numbers always come from the PC.

## 4. Is SDFGI still the right base?

Yes. Reasons:

- It already covers the hard infrastructure: cascades that follow the camera, incremental voxelization, a light cache,
  dynamic lights, temporal accumulation, a lookup in the surface shader. A replacement has to rebuild all of it.
- Its two real defects (leaks, moving objects) are being fixed inside it and the fixes are small, local and off by
  default. The remaining defect, resolution, has a staged answer (detail pass, RT backend).
- A software distance field is also the only thing that runs on every Vulkan card. A ray-tracing backend on top of
  the same probes (stage 5) removes the resolution problem where hardware allows it, and falls back to the field
  elsewhere.

Alternatives, for the record:

| Option | Picture | Effort (one person, with the PC tests) | Risk | Verdict |
|---|---|---|---|---|
| Keep SDFGI, finish BBLight stages, RT backend for probes | good, exact on RT cards | 2 to 4 weeks for the leak fix and integration, 3 to 5 weeks for the RT backend and detail pass | low, local changes, off by default | **recommended** |
| DDGI-style probes with visibility moments (Majercik et al.) | good against leaks | 4 to 6 weeks, replaces probe storage and lookup | medium: moments need more rays per probe than SDFGI spends, and the SDF visibility test in stage 1 already gives most of the benefit | not now |
| Surface cache + screen probes (Lumen style) | very good, handles detail | 4 to 6 months: per-mesh cards, atlas, cache lighting, screen-space tracing, denoiser | high: scene shader, mesh import and renderer all change, every upstream merge conflicts | only if Noa decides for it |
| World-space radiance cache / radiance cascades in 3D | promising, research state | unclear | high | watch, do not build |
| Hardware-ray-traced per-pixel GI (ReSTIR-style) | best | with the path tracing thread's BVH, 6 to 10 weeks | medium: only RT cards, needs our denoiser | the ceiling for stage 5, after the probe backend |

No change of base is recommended, so nothing needs Noa's decision here.

## 5. Plan (in this order)

1. **Comparison harness** (`tests/gi_compare`): the same scenes rendered by SDFGI, BBLight, VoxelGI, SSIL-only and
   ambient-only, plus the path-traced reference on the PC. Per method: picture error against the reference
   (mean and p95 luminance difference, SSIM), GPU time per pass (timestamp queries), memory, leak scenes with
   0.1, 0.2, 0.3 m walls, a moving object and a moving light, frames until converged after a change. Scenes:
   closed room (exists), Sponza-like interior, outdoor with a thin fence, moving door.
2. **Thin walls**: pending the PC run of the ray log and the variants (see below).
3. **Integration** of the finished BBLight stack into master, off by default (branch `claude/bblight-integration`).
4. **RT backend for probe rays** on RT cards, sharing the BVH and hit shading with the path tracing thread
   (through the coordinator). Falls back to the SDF.
5. **Detail pass** at half resolution with our own denoiser; reuse of expensive results between frames is
   coordinated with the renderer thread so nothing is built twice.

## 6. Thin walls: where it stands

- The cloud and the PC voxelize identically (same raw bytes at 0.3, 0.2, 0.1 m), so the difference between them
  is not the voxelization. It appears afterwards, in the probes. Thin walls do have holes in the field at 0.2 m
  (a cell of value 2 inside the wall) and one solid cell at 0.1 m.
- In float arithmetic on the same field, the probes inside the room lose no ray to the outside. On the PC they are
  still bright. Candidate causes, with a switch for each (`BBLIGHT_VARIANT`, debug builds): hit distance 0.5 cell,
  half steps, the hit face chosen by the ray (a thin wall has a flat field, so the gradient can be zero or point
  to the outer face), no face weights. The PC run decides which one is the cause.
- If a limit remains afterwards: minimum wall thickness for the default 0.2 m cell is about 0.3 m; thinner walls
  need a smaller `sdfgi/min_cell_size` or a thicker collision-free blocker. That goes into the documentation per
  quality level.

## 7. What can go into master now

All BBLight settings are off by default (`bblight/enabled`, `dynamic_objects`), so none of the PRs changes an
existing project's picture. PR 154 gives the `RenderQuality` levels a GI ladder, but only when the project turns it
on with `rendering/quality/gi_ladder_from_level` (off by default, so Medium and High keep no SDFGI and Ultra keeps
its old behaviour); the 3D templates can switch it on for High once GPU times per rung are known.

| PR | Content | PC status | Can go in without the leak fix |
|---|---|---|---|
| 151 | stage 1 probe visibility | in test builds | yes |
| 154 | stage 2 time budget and quality ladder | in test builds | yes (the level ladder is opt-in) |
| 319, 325, 329 | stage 3a/3b-1/3b-1b analytic and automatic proxies | tested, probes OK | yes, behind `dynamic_objects` |
| 334, 354, 359 | stage 3b-2 mesh distance fields, export, atlas | export tested, moving L at 42 % on PC | yes, behind `dynamic_objects`; the 42 % is open work |
| 371, 378 | stage 3c light bouncing from moving objects | probe ratio measured, 20 to 25 % deficit | yes, behind `dynamic_objects`; deficit is open work |
| 385 | test tooling | | yes |
| 394 | leak work (lookup, buried probes) + diagnostics | pending the ray log | not yet: the debug dump is hard-wired to the test scene and gets removed with the fix |

These are merged as one integration branch (`claude/bblight-integration`) on top of master, because the stack is
linear and a dozen single merges would each need the same conflict resolution.
