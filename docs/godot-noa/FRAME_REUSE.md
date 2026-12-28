# Reusing rendered work between frames, and other renderer savings

Question (Noa): when the player stands still and only the camera turns, can already rendered information be shifted and reused, and are there more effective ways to save rendering time?

This page has four parts: what the renderers already reuse (checked in the code), how to measure where the time goes, the proposed order of work with expected gain and risk, and the other findings of a code review of the renderers. Numbers marked *estimate* are not measured yet; the measurement in part 2 decides whether a step is built.

## 1. What is reused today (code audit, master 93cdc7db92)

| Work | Reuses history? | What happens on camera rotation | What happens on movement |
|---|---|---|---|
| Directional shadow map (Forward+/Mobile) | No. The atlas is cleared and all splits are drawn every frame. `reuse_far_splits` (PR 187) keeps far splits while nothing in them changes. | Cascade centre moves with the view direction, so every split is redrawn (PR 187: far splits are kept while the drift stays under 4 %). | Same. |
| Omni/spot shadow maps | Yes. They stay in the shadow atlas and are redrawn only when the light or a caster changed (`shadow_atlas_update_light`, version compare). PR 452 adds a cache of static casters. | Nothing to do. | Nothing to do. |
| Sky radiance (reflection of the sky) | Yes. Incremental mode builds one mip level per frame, redraw only when the sky is dirty (`sky.cpp`). | Nothing to do. | Nothing to do. |
| Reflection probes | Yes. Update mode "once" renders once. | Nothing to do. | Nothing to do. |
| SDFGI | Yes, and not tied to the view: the probes and cascades are world space and time-sliced (`frames_to_update_lights`, probe history). | Free. | Cascades scroll with the camera; only newly entered regions are rebuilt. |
| Volumetric fog | Reprojects the previous froxel grid (`volumetric_fog_process.glsl`, blend 0.9, jittered), but **every cell is still computed every frame**. History is used to denoise, not to save cost. | Cells that fall outside the previous frustum get no history (screen edge fills with noise for a few frames). | Cells still reproject; fog moves with the camera. |
| SSAO / GTAO | No history. Half-resolution option and an importance map (adaptive samples inside one frame). | Full cost every frame. | Same. |
| SSIL / SSR | They read the **previous frame's colour** (reprojected, `last_frame`) as the bounce/reflection source, but compute the effect itself fresh every frame. | Full cost. | Full cost. |
| TAA, FSR 2/3, DLSS | Yes, with a velocity buffer (static pixels get velocity from depth reprojection). This is the proven form of "reuse the last frame". | Handled by reprojection, new screen edge is the only fresh data. | Same. |
| VRS | Only a user texture or the XR eye tracking mode (`VIEWPORT_VRS_TEXTURE`, `VIEWPORT_VRS_XR`). There is no image-based rate (from edges, motion or luminance). | - | - |

Reading: nothing in the per-frame screen-space and fog passes saves GPU time by reuse today. The only reuse that saves work is on the light side (positional shadows, sky, probes, SDFGI).

### Why not shift the whole last frame

Shifting the finished picture and rendering only the new strip works for pure rotation of a perfectly static scene, and the saved share is large: at 90 degrees per second and 60 fps a 90 degree field of view changes only about 1.7 % of the width per frame. In a game it fails for reasons that need extra layers to fix: moving characters and particles must still be drawn (so depth and colour must be kept separately and merged), shadows and light from moving things fall on the static picture, specular highlights change with the view direction, shader animation (`TIME`, wind) changes every pixel, and resampling the old picture every frame blurs it unless it is rebuilt from a larger guard-band image. That is a separate renderer path with a lot of risk for a gain that exists only while nothing moves. Reusing individual expensive effects (below) keeps the normal path and gets most of the benefit.

## 2. Measuring where the time goes (to run on Noa's PC)

New test project `tests/frame_cost` and runner `tools/godot-noa/bench/frame_cost/run.py`. Three procedural scenes without assets: `outdoor` (sun with four shadow splits, thousands of trees/boxes, SDFGI, SSAO, SSIL, SSR, volumetric fog, glow, ACES), `indoor` (8 omni and 4 spot lights with shadows, 2 reflection probes, pillars) and `mixed`. Camera paths are counted in frames, not time, so every run sees the same path: `stand`, `turn` (1.5 degrees per frame = 90 degrees per second at 60 fps), `walk`, `turnwalk`. The runner starts the engine with `--gpu-profile` (per pass GPU time, averaged per second), drops the warm-up and writes Markdown tables. It also prints GPU average, p95 and max (spikes) and wall time.

Native resolution and with the upscaler, all motions, on the RTX 5090 (and again with `--gpu-index` for the 3080 or the iGPU):

```
python3 tools/godot-noa/bench/frame_cost/run.py --godot <engine binary> \
    --res 2560x1440 --upscalers none,fsr2 --only matrix --out out/5090
python3 tools/godot-noa/bench/frame_cost/run.py --godot <engine binary> \
    --res 3840x2160 --upscalers none,fsr3 --scale 0.67 --only matrix --out out/5090_4k
```

(`fsr3` only exists in a build that contains PR 197; the project falls back to FSR 2 and says so.) Which effect costs what, by switching one off at a time (all on, then each of ssao, ssil, ssr, sdfgi, fog, glow, shadows, taa off; standing and turning):

```
python3 tools/godot-noa/bench/frame_cost/run.py --godot <engine binary> \
    --res 2560x1440 --only ablation --out out/ablation
```

Mobile renderer: add `--method mobile`. Single run by hand: `godot --path tests/frame_cost --gpu-profile --disable-vsync -- --scene=outdoor --motion=turn --upscale=fsr2 --off=ssao,ssr`. Scene size: `--objects=N` (default 1500).

Reading the result: *per pass* table = where the time is; *stand vs turn* columns = which passes change with rotation (shadows, fog edge cells); *none vs fsr* = which passes shrink with the internal resolution (screen-space effects, opaque pass) and which do not (shadow maps, SDFGI, fog grid are independent of it); p95/max = spikes.

### CPU side

GPU numbers say nothing about CPU-bound scenes (many objects). In a scene with about 23,000 visible surfaces (software rendering, only the CPU part counts) the render thread spends per frame: filling the render lists 4.3 ms, writing instance data 5.1 ms, sorting 3.4 ms, culling and light setup 2.2 ms (four shadow passes included). The instrumentation is `tools/godot-noa/bench/frame_cost/cpu_split.patch` (temporary timers around those calls; it prints `CPUSPLIT ...` every 30 frames; apply with `git apply`, do not commit). Scene: `--scene=outdoor --motion=turn --objects=40000 --off=sdfgi,ssil,ssr,fog,ssao,glow`.

## 3. Proposed order

Rule: only build a step when the measurement shows its pass to be a large share of the frame in a scene that matters; every step is one small PR; anything that changes the picture is a project setting that is off by default. Gains are *estimates* until the PC numbers are in. With an upscaler the internal resolution is lower, so the share of screen-space passes shrinks; compare `none` and `fsr` before building steps 3 to 5.

| # | Step | Picture | Expected gain (estimate) | Risk | Switch |
|---|---|---|---|---|---|
| 1 | Radix sort of the render lists (Forward+, Mobile, Compatibility). PR 554. | identical | CPU: 3.4 ms to 0.9 ms per frame measured in a 23k surface scene; under 0.4 ms in either state with 3k surfaces. | none (ties keep their order instead of unspecified) | none |
| 2 | Parallel `_fill_render_list` and `_fill_instance_data` (shadow passes and main list on the worker pool, prefetch of the next element's data). | identical | CPU: 4 to 8 ms of the 9 ms measured above in a 23k surface scene on 4 cores, less on fewer. | medium (shared caches written while filling) | none |
| 3 | Temporal accumulation for SSAO/GTAO and SSIL: compute half of the samples per frame, reproject the previous result with depth/normal rejection. | slightly different (less noise or fewer samples) | pass cost down 30 to 50 % (about 0.2 to 0.8 ms of 1.5 ms at 1440p on a fast GPU; more on slower ones) | ghosting at disocclusions and at the new screen edge when turning; needs the velocity/depth history | `rendering/environment/ssao/temporal`, off |
| 4 | Volumetric fog: update only part of the froxel grid per frame (alternating slices or checkerboard) and reproject the rest; for rotation keep a few cells of guard band so the screen edge has history. | slightly different | Render Fog pass down 30 to 50 % (fog is 1 to 3 ms on mid GPUs with many lights) | lag in fast changing fog (lights switching), edge noise when turning | `.../volumetric_fog/partial_update`, off |
| 5 | Directional shadows: rotation-stable cascade fit (centre on the camera, radius from the split distance) so that a pure turn does not move the cascades, then the near splits are reusable like the far ones in PR 187. | near splits lose some texel density (about 1.2 to 1.6 times the area for a 90 degree view) | skips shadow pass of splits 0 and 1 on turning frames (0.3 to 1.5 ms on dense scenes) | shadow quality in the near split, needs the static-caster check from PR 187/452 | `.../reuse_far_splits/rotation_stable`, off |
| 6 | Image-based variable rate shading on GPUs that support the attachment (edges, luminance, velocity from the previous frame). | blockier in flat or fast areas | opaque pass down 5 to 20 % at 4K, only on hardware with fragment shading rate attachments | visible blockiness on thin high-contrast detail; compute pass for the rate image | `.../vrs/adaptive`, off |
| 7 | Warp the finished image to the newest camera rotation just before output (late reprojection). | corrects latency only | no GPU saving; only for VR or lagging frames | black edges, wrong parallax for near objects | not recommended without a measured latency problem |

Overlap to settle through the coordinator: step 3 touches `ss_effects` and the SSIL/SSR last-frame texture (material/reflections thread, GTAO PR 244); step 4 touches `fog.cpp` and `volumetric_fog_process.glsl` (fog and smoke zones PRs 157, 172, 186, 202, 214); step 5 touches the shadow setup in `renderer_scene_cull.cpp` (PRs 187, 338, 347, 351, 452, 408/431/440 are in the same area); BBLight/SDFGI (PRs 151 to 394) is world-space and unaffected by rotation, so there is nothing to reuse there.

## 4. Code review of the renderers: findings

Ranked by gain, risk and how they can be measured. "Identical" = the picture does not change, so these can be small PRs.

| Finding | Where | Gain | Risk | Measure |
|---|---|---|---|---|
| Render lists are sorted with an introsort that reads the 128 bit key through the element pointer in every comparison (cache miss per comparison). The source says "should eventually be replaced by radix". Radix sort of key copies is 2 to 4 times faster (PR 554). | `render_forward_clustered.h`, `render_forward_mobile.h`, `rasterizer_scene_gles3.h`, called for the main opaque list, the motion list and every shadow pass | CPU, grows with surface count (see step 1) | none | micro benchmark (below) and `CPUSPLIT` |
| `_fill_instance_data` and `_fill_render_list` run serially on the render thread, one random memory access (instance, surface, mesh format) per element. Only scene culling is threaded. | `render_forward_clustered.cpp` 897 ff, 1200 ff | CPU, about 9 ms of 15 ms in a 23k surface scene (step 2) | medium | `CPUSPLIT` |
| Every shadow pass fills and sorts its own list over the culled casters; a cube omni light does it six times and then converts the cube into the dual paraboloid atlas (`copy_cubemap_to_dp`). With a cached shadow this only happens on change, but a moving caster near a light redraws all six faces. | `_render_shadow_pass`, `shadow_atlas_update_light` | GPU+CPU for lights with moving casters; PR 452 already caches static casters | low | ablation `shadows`; frames with a mover close to an omni light |
| Directional shadow atlas is cleared whole every frame and all splits redrawn, also when the view did not move and nothing in the splits changed. | `directional_shadow_*`, `_render_shadow_pass` | covered by PR 187 for far splits, step 5 for near splits | medium | `Render Directional/SpotLight Shadows` pass |
| Fog froxel grid, SSAO, SSIL and SSR are computed fresh every frame although the previous frame's result is available. | `fog.cpp`, `ss_effects.cpp` | steps 3 and 4 | medium (ghosting) | ablation `fog`, `ssao`, `ssil`, `ssr` |
| VRS exists only for a user texture or XR. | `vrs.cpp`, `renderer_scene_render_rd.cpp` `_update_vrs` | step 6 | medium | ablation at 4K |
| Compatibility: base pass encodes the first shadowed light separately in sRGB. Already fixed behind a setting (PR 363). Compat batching of equal objects: PR 194. | `drivers/gles3` | see those PRs | - | - |
| Open work that already covers renderer cost and is not repeated here: Mobile instancing (169), far shadow reuse (187), Compat merging (194), light budget (338/347/351), depth pyramid (345), indirect drawing (316), static shadow cache (452), occlusion guard (408), room culling (431), dynamic resolution (439), FSR 3.1 (197). | - | - | - | - |

Not examined here: the 2D renderer (own thread "2D auf Unity-Niveau bringen"), shader code quality of individual material features (thread "Materialien, Schatten und Reflexionen verbessern"), the path tracer, the RenderingDevice render graph itself (barrier and command recording cost needs a profile on the GPU machine; start with the GPU numbers from part 2 and look at it only if CPU time per frame is still high after steps 1 and 2).

### Micro benchmark of step 1

Sorting 2,000 to 200,000 surfaces with random shader/material/mesh keys (about 40 shaders, one material per 8 surfaces), scattered heap objects of the size of a surface cache entry, best of 7 runs:

| surfaces | now (introsort through pointer) | key copy + introsort | key copy + radix (this PR) |
|---|---|---|---|
| 2,000 | 0.09 ms | 0.09 ms | 0.03 ms |
| 10,000 | 0.66 ms | 0.58 ms | 0.20 ms |
| 50,000 | 4.9 ms | 3.4 ms | 1.5 ms |
| 200,000 | 28.6 ms | 16.9 ms | 9.1 ms |

In the engine (scene with about 23,000 visible surfaces, render thread per frame): sorting 3.4 ms before, 0.9 ms after (main list 2.0 to 0.56 ms, four shadow passes 1.4 to 0.36 ms). Pictures are pixel identical in Forward+ and Compatibility; Mobile differs from itself by at most one level between two runs. The change is PR 554.

## Finding frame spikes

The average frame hides the frames that make a game feel uneven. `--gpu-profile-spikes[=factor]` (engine option, default factor 1.5) prints, for every frame whose GPU time is at least `factor` times the running average and at least 0.2 ms above it, the passes that grew most against their own average, with GPU time and CPU command recording time, plus the wall time since the previous frame. The first 120 frames are only used to settle the averages, and at most 200 spikes are printed per run.

`run.py --spikes` passes it on and writes `spikes.md` (and `spikes_ablation.md`): per run the number of spike frames, how much longer they are, which passes explain them, and the five worst frames. Use `--display-driver x11|wayland` and `--gpu-index N` to pick the display server and the GPU.

```
python3 tools/godot-noa/bench/frame_cost/run.py --godot <engine> --res 2560x1440 --scenes outdoor --motions walk,turnwalk \
    --spikes 1.4 --only matrix --gpu-index 0 --out /tmp/spikes
```

A wall time much larger than the GPU time in a spike frame points at the CPU side (cull, uploads, shader or pipeline compilation, the driver), not at a pass.
