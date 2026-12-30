# BBLight: real-time light without precomputation

BBLight (Budget Based Light) is the name for everything GodotN adds in real-time lighting without baking (lightmaps). The goal: indirect light that runs on normal GPUs, changes with the scene, leaks as little as possible and scales with a time budget. Sources are public papers, talks and documentation only. No Unity or Unreal code is looked at or copied.

An overview of all GI paths in the source (cost, weaknesses, recommendation for the basis) is in [GI_REVIEW.md](GI_REVIEW.md).

## Summary

- **Godot already has a real-time GI: SDFGI.** In idea it is close to what Lumen does in software mode and to Unity's surface-cache GI (distance field of the scene, light cache, probes). BBLight therefore builds **no second system next to it** but improves SDFGI step by step where it visibly falls short.
- **Stage 1: a visibility test for the probes.** Less light leaking through walls, ceilings and floors. Can be switched off, no effect on existing projects.
- A **completely new system** (surface cache with a card per mesh, screen probes, mesh distance fields) would be months of work and would change the renderer files so much that every Godot update becomes a conflict. This is **not** recommended as a first step. Individual parts (mesh distance fields, detail pass) come as later stages, see below.

## What Godot (this fork) has today

Checked against source code and class reference.

| Method | What it can do | Where it visibly falls short |
|---|---|---|
| **SDFGI** (Forward+ only) | Real time, no precomputation. Cascades of a 128³ distance field around the camera, a light cache per cell, probes every 16 cells (at 0.2 m cells that is every 3.2 m) with 16 to 128 rays per frame each, averaged over time. Dynamic lights work. | Only static geometry contributes: **moving objects neither bounce light back nor occlude any** (as stated in the class reference). **Light leaks** through thin walls, especially indoors. The built-in countermeasure `use_occlusion` makes dark patches. Coarse: probes every 3.2 m, small details are missing in the indirect light. Expensive for iGPUs and phones, Forward+ only. |
| **VoxelGI** | Baked, but dynamic objects can contribute. | One box per volume, precomputation needed, does not scale to large worlds. |
| **LightmapGI** | Best quality, cheap at runtime. | Static only, baking takes time, not for procedural or changed worlds. |
| **SSIL / SSAO / SSR** | Fine details close to the surface. | Only what is on screen, short range. They do not replace GI. |
| **Path tracing** (fork, NVIDIA port) | Correct, also dynamic and without leaks. | Needs ray tracing hardware and a lot of compute; no solution for weaker cards. |

This gives the gaps that BBLight should close:

1. Light leaks (easy to see, very disturbing indoors).
2. Moving objects contribute nothing (doors, vehicles, figures with bright surfaces).
3. Too little fine indirect light (corners, under furniture).
4. Slow reaction to light changes with a low ray count.
5. For weak cards there is nothing usable except lightmaps.

## Which approach? The alternatives

| Approach | Picture | Effort | Conflict with Godot updates | Verdict |
|---|---|---|---|---|
| **Extend SDFGI** (chosen) | good where it falls short today | small to medium per stage | low (one compute shader, a few settings) | **yes** |
| Surface cache + screen probes (Lumen style) | very good | very large: cards per mesh, atlas, cache lighting, mesh distance fields, denoiser | high (scene shader, mesh import, renderer) | no, only if explicitly wanted |
| DDGI with distance moments (Majercik et al.) | good against leaks | medium | medium | fits badly: SDFGI probes store few rays as SH; the moments would need more |
| Radiance cascades in 3D | promising | large, research state | medium | watch, do not build |
| Screen space only (SSGI) | moderate | small | low | exists already as SSIL |
| Hardware ray tracing for probe rays | exact, dynamic | medium, depends on the path tracing work | low | **later as a backend**, only on RT cards |

## Stages

| Stage | Content | Effort |
|---|---|---|
| 1 | **Probe visibility**: fewer leaks | small |
| 2 | **Time budget**: a ladder of 5 GI levels and a controller that picks a level from the measured GPU time; integrated into the quality levels Low to Ultra (`RenderQuality`) | small to medium |
| 3a | **Moving objects, occlusion**: the shapes of `SDFShadowProxy3D` are written into the distance field every frame | small |
| 3b-1 | **Automatic proxies**: every moving mesh (GI mode Dynamic) gets a box by itself, nothing by hand | small |
| 3b-2 | **Moving objects, mesh distance fields** for small and moving objects with a shape of their own | large |
| 3c | **Moving objects bounce light back** and cast shadows into the GI light textures | medium |
| 4 | **Detail pass**: short rays in the distance field per pixel at half or quarter resolution, averaged over time, through the existing SSIL denoising | medium to large |
| 5 | **RT backend**: probe rays by ray query on RT cards, SDF on all others | medium |

Stages 3 and 4 improve the picture most and take the most effort. Until then SDFGI is not replaced but stays the foundation.

## Stage 1: probe visibility

**Problem.** For every pixel, SDFGI blends the 8 probes of the surrounding cell by distance and by the side of the surface. A probe behind a thin wall still counts fully. Bright light from outside therefore runs into a closed room.

**Solution.** The distance field against which the probes are traced anyway is already bound in the GI pass. For each of the 8 probes, a short ray from the pixel to the probe is marched through the field (sphere tracing). What is measured is **how much of the path lies inside solid matter**, not how closely the ray passes a surface. A ray that only grazes the floor is fine, one that goes through a wall is not. This keeps the result smooth and free of patterns in the probe grid. From about 1 cell of solid the probe is faded out, from 2 cells it is gone.

Two details that were necessary:

- **Ray start away from the wall.** A pixel sits on its wall, at a corner on two or three. The ray therefore starts one cell further along the surface normal (which always points to the open side); otherwise the pixel's own walls count as an obstacle. (The first version pushed the start along the gradient of the distance field; at corners the gradient has no clear direction and the start ended up inside the wall. On real hardware this produced lines one cell wide along all room edges.) Solid counts only if the ray is really inside it, not already near a second wall.
- **Never exactly zero.** A probe's weight falls continuously with the length inside solid (one cell: 1/64). If all probes in a corner are blocked, the least blocked ones win, instead of falling back to the normal SDFGI result (which leaks there).
- **Probes inside solid** (the middle of a thin wall) stay dark (integration shader, only with BBLight) and do not count when looked up. Their rays would start inside solid and, depending on how the filtered field rounds, read the light of the outer side: on an RTX 3080 this leaked five times as much as on software Vulkan at a 0.3 m wall.

**Settings** (project settings, `rendering/global_illumination/bblight/`):

| Name | Default | Effect |
|---|---|---|
| `enabled` | off | Switch. Off = picture as before, no extra cost. |
| `quality` | 1 | Steps per ray: Low 6, Medium 10, High 16, Ultra 24. In open space 1 to 3 steps are enough; the upper limit matters only in convoluted scenes. |
| `strength` | 1.0 | 0 = no effect, 1 = probes behind walls almost entirely gone. |

The values are read every frame, so a game can switch them at runtime with `ProjectSettings.set_setting()` (a player toggle). The module `render_quality` can include them in its levels.

**Out of the build.** `scons bblight=no` leaves out the code and the shader part (`BBLIGHT_DISABLED`). The build profile editor has the option `bblight`; it counts as used if `rendering/global_illumination/bblight/enabled` is on; otherwise a slim export build leaves it out (same pattern as `raytracing`).

**Existing projects.** Default is off. With `enabled = false` the push constant value is 0 and the shader skips everything; a run with and one without the switch differ in the test by at most 1/255 (probe noise). Compat and Mobile rendering are not affected (they have no SDFGI).

**Limits.**

- Works only where SDFGI works: Forward+, static geometry in the distance field.
- The field is as fine as the cascade's cell (default 0.2 m in cascade 0). Walls thinner than about one cell block only partially. This is so with SDFGI anyway (class reference: make walls thick enough). Recommended wall thickness for the default 0.2 m cell: 0.2 m and more.
- At single corners a thin, weak line (cell size) remains.
- Cost: up to 8 rays per pixel in the GI pass.

## Stage 2: time budget and quality ladder

**Idea.** SDFGI costs very different amounts depending on card and scene. Instead of a fixed setting there is a **ladder of 5 levels**, and a small controller picks the highest level that fits the budget from the measured GPU time. The budget (`rendering/global_illumination/bblight/time_budget_ms` or `RenderQuality.gi_budget_ms`, 0 = off) applies to the whole frame time, but only the GI is changed.

| Level | Rays per probe and frame | GI resolution | Light update | BBLight quality |
|---|---|---|---|---|
| 0 | 8 | half | 16 frames | Low |
| 1 | 16 | half | 8 frames | Low |
| 2 | 16 | full | 4 frames | Medium |
| 3 | 32 | full | 2 frames | High |
| 4 | 32 | full | 2 frames | Ultra |

The values are a **first estimate** and wait for measurements on real cards. Not on the ladder: convergence time (switching rebuilds SDFGI, which would cause a stutter and a short darkness) and cascades (tied to the `Environment`). The quality level therefore fixes the convergence time.

**Quality levels.** The ladder applies only if the project turns it on: `rendering/quality/gi_ladder_from_level` (0 = off, default; 1 to 4 = Low to Ultra, from this level upward). **Off** behaves like before BBLight: SDFGI only from Ultra, with the project settings for update speed and resolution; BBLight stays as set in the project. **On:** Low level 0, Medium levels 0 to 1 (15 frames convergence), High levels 0 to 3 and Ultra levels 0 to 4 (10 frames); SDFGI is allowed from the chosen level, and the levels switch the BBLight visibility test on and, when switching to `LEVEL_CUSTOM`, restore the project's values. As before, a level applies only if the `Environment` turns SDFGI on itself. The 3D templates can turn the ladder on for High once the GPU times per level are known. Existing projects keep their look and cost.

**Controller** (`modules/render_quality/gi_budget.h`, no engine dependency, separately testable):
- Moving average of the GPU time (time constant 0.5 s).
- Down: average one second above the budget; above 150 percent of the budget already after 0.3 s.
- Up: average at least 4 s below 75 percent of the budget. The step is on probation: if the picture goes over the budget again afterwards, it is taken back and the next attempt waits twice as long (up to 64 s).
- After every step the average is briefly ignored (1.5 s; 0.5 s when the budget is greatly exceeded).
- If the driver supplies no GPU time, the budget is ignored after 300 frames with a warning.

**Tests.**
- Simulation of the controller without the engine: doctest cases in `modules/render_quality/tests/test_gi_budget.h`, run with `scons tests=yes` and `godot --test --test-case="*GI budget*"` (five cases: settles, drops on a heavier scene, rises slowly again, fast on a large overshoot, off at budget 0, few changes with noise).
- In the engine (software Vulkan, whose GPU time is 100 to 400 ms): `--level=4 --budget=200` in `tests/bblight` goes from level 4 to level 1, tries level 2 and stays there. With `GODOT_NOA_FAKE_GPU_MS=14 ... --budget=16.6` (simulated time, 3 ms per level) it ends on level 0 after 7 s.
- Levels set the values (with `--ladder=1`, the default of `--level`): level 2/3/4 report stage 1/3/4, level 1 stage 0; with `--ladder=0` all levels report no stage; `--back` restores the project values; level 0 with a budget leaves the project's BBLight settings alone.
- Not tested: real GPU times and whether the level values have sensible spacing on RTX 5090, 3080 and iGPU (measure frame time per level and adjust the table), VR, switching to a scene with a different `Environment`.

## Stage 3a: moving objects occlude light

SDFGI knows only static geometry. A car standing in a doorway changes nothing in the indirect light. Stage 3a writes the simple shapes of the `SDFShadowProxy3D` nodes (box, sphere, capsule) into the distance field of every cascade each frame. Everything that reads the field then sees them without code of its own: the probe rays (`sdfgi_integrate.glsl`), the BBLight visibility test (`gi.glsl`) and the far shadows (see `BILDQUALITAET.md`).

**Sequence per frame** (`GI::SDFGI::bblight_restore_dynamic` and `bblight_stamp_dynamic`):
1. The static field of the cascades written last frame is restored from a backup copy.
2. Normal SDFGI runs as before (move cascades, recompute field, update light). It never sees an object.
3. For every cascade with at least one object in range: back up a copy of the static field, then a compute pass (`bblight_stamp.glsl`) that computes the distance to the shapes per voxel and writes `min(old, new)`. Voxels whose centre is less than half a cell from the surface count as solid, so objects smaller than one cell also stop rays.

**What it can and cannot do.**
- Moving objects occlude light: probes behind them see less sky and fewer bright surfaces; probes inside them are dropped in the visibility test. The room behind a box in the doorway gets darker when it stands there and bright when it is gone.
- They do **not bounce light back** (no bounce off a red car) and receive no light in the field: for rays they are black. That comes with 3c. Direct light and shadows still come from the shadow maps.
- The probes average over `frames_to_converge` frames (5 to 30), so the effect follows the object with this lag.
- The shape is only as accurate as the proxies (box, sphere, capsule), not the mesh.
- Objects smaller than about a third of a cell of the cascade (8 to 16 m cells in the outer cascades) are skipped there.

**Setting.** `rendering/global_illumination/bblight/dynamic_objects` (default off, needs `bblight/enabled`). Off means: no pass, no copy, no extra texture. With `scons bblight=no` the code is not in the build at all.

**Time budget.** The BBLight quality (the ladder of stage 2 sets it per level) limits the effort:

| BBLight quality | Proxies (nearest to the camera) | Cascades (finest first) |
|---|---|---|
| Low (levels 0 and 1) | 4 | 2 |
| Medium (level 2) | 8 | 3 |
| High (level 3) | 16 | 4 |
| Ultra (level 4) | 32 | all |

In addition, proxies that are too small or too far for a cascade are not processed at all. Without a proxy in the scene, stage 3a costs nothing. With objects the price is one read and write of the field (2 MB per cascade) plus the copy. Real GPU time is not measured.

**Test.** `tests/bblight` with `--door --cam=door --bb=1 --dyn=1|2 --sweep=4`: a box (GI mode off, with proxy) travels through the door. `--dyn=2` is the same box without stamping. Mean brightness, view from inside: without an object 0.0494, box in the door and stamping off 0.0494 (identical), stamping on **0.0227**. The build with `bblight=no` compiles and gives the old picture.

**Not tested:** real GPU and frame time, `y_scale` 50 % and 100 % (tested only with the default 75 %), rotated boxes and capsules, more than one camera, VR, interplay with terrain, atmosphere and weather (they supply no proxies).

## Stage 3b-1: automatic proxies

Developers do not have to place proxies by hand. Every visible `MeshInstance3D` with GI mode **Dynamic** (the setting Godot already provides for moving objects) gets a box that follows the mesh bounds (carried along rotated and scaled, every frame). Code: `modules/sdf_proxies/sdf_auto_proxies.cpp`, attached to the SceneTree's idle callback.

- Setting `rendering/global_illumination/bblight/auto_proxies` (default on, acts only with `bblight/dynamic_objects`). If `dynamic_objects` is off, nothing is tracked and no proxy is created.
- **Turn off per object:** another GI mode, meta `bblight_no_proxy = true`, or an own `SDFShadowProxy3D` as a child (which then applies instead of the automatic one).
- Test: `--dyn=1 --auto=1` (box without a proxy node, GI mode Dynamic): interior brightness 0.0227, frame for frame the same as with a hand proxy. `--auto=2` (meta set): 0.0494 as without an object.
- Limits: boxes block too much for figures or L-shaped objects (figures: see below).

### Refinements

- **Capsules for figures.** If the mesh has a `Skeleton3D` (skeleton path, otherwise the parent node), it gets up to 8 capsules along the long bones (longer than 12 % of the mesh height, longest first), radius 6 % of the height instead of the box. These are rules of thumb and must be tuned on real figures. Test: a figure 0.8 x 1.8 x 0.3 m in the door, interior brightness without an object 0.0494, as a box 0.0241, with skeleton capsules **0.0363** (blocks less, as intended). Without usable bones: box.
- **Effort.** Every mesh is fully checked only every 30 frames (spread out; visibility, GI mode, children, distance to the camera; beyond 500 m no proxy). Every frame only meshes with a proxy are tracked. Per mesh and frame, one comparison in a list remains.
- **Slim build.** A build with a profile keeps the module `sdf_proxies` as long as the option `bblight` is on in the profile (it is, if the project turns on `bblight/enabled`), even if `SDFShadowProxy3D` appears nowhere. Technique: `must_keep(env)` in the module's `config.py`, evaluated in the SConstruct. Whoever sets `bblight/enabled` only at runtime by script is not detected, as with BBLight itself.

## Stage 3b-2: mesh distance fields

A mesh that is not a box (L shape, ring, arch) gets a real distance field instead of the box. The field is a cube of 32 x 32 x 32 values (8 bit, 0.5 = on the surface) over the mesh bounds plus a 10 % margin, signed.

- **Baking** (`modules/sdf_proxies/mesh_sdf.cpp`): distance to the nearest triangle, sign by ray parity. Runs in a background job of the `WorkerThreadPool`, once per mesh resource (all instances share it). Until it is ready, the box applies. Up to 20,000 triangles (brute force; otherwise it stays a box). A field is kept only if the mesh fills less than 70 % of its bounding box; otherwise the box is enough.
- **Stamp pass:** a new shape 3 in the shader reads the field through a texture. Outside the field box the distance to the box plus the margin value applies. Far shadows see the field as its box.
- Settings: `bblight/mesh_fields` (default on, acts with `auto_proxies`), `bblight/bake_fields_at_runtime` (default off).
- **Never on first use in a finished game:** baking runs only in the editor (and in games started from the editor) or if `bake_fields_at_runtime` is on. An exported game never bakes; meshes without a ready field keep box or capsules.
- **Skinned meshes** (skin or skeleton) never get a field; they keep capsules.
- **Scaling and mirroring:** the field is stretched with the magnitude of the scale, distances with the smallest axis (never overestimated). Mirroring (-1; 1; 1) gives the same picture as a hand-mirrored mesh, so negative scale is handled correctly.
- **Memory limit:** fields may together occupy `bblight/field_memory_mb` (default 16); beyond that it stays a box.
- **Distance floor.** The field of static meshes holds the distance to the nearest solid voxel centre, so a neighbour of a solid voxel is at least one cell away. The stamp wrote smaller values there, the ray test (hit below 0.05 cells) thereby reached up to one cell further out than with static geometry, and the field blocked more than the reference. Now: solid if the voxel centre is at most half a cell from the surface, otherwise at least 1.0.
- **An atlas instead of eight textures.** All fields lie in one 3D texture (4 x 4 x 4 slots of 32³ = 2 MB). A field keeps its slot as long as it is needed, so there is no per-frame selection and nothing flickers. 64 different fields at the same time; a slot is reused only if it has not been needed for 120 frames. Whoever gets no slot stays a box (with `--verbose` "no free atlas slot" appears in the log). 50 moving objects that use the same mesh need exactly one slot.
- **Calm proxy selection.** At most 4/8/16/32 proxies per quality are written (the nearest to the camera). A proxy that was included last time counts as 25 % nearer, so objects at the limit are not swapped in and out from frame to frame and the light does not flicker.

### Fields in the export

- **Files instead of baking in the finished game.** The field of a mesh lies in `res://.godot/bblight_fields/<key>.fld` (Zstandard, a few KB). The **key comes from the mesh content** (triangles and format version): a changed mesh gets a new field. At runtime the background job first loads this file; only where baking is allowed (editor, or `bake_fields_at_runtime`) is baked and the file written. An exported game never bakes; without a file the box stays.
- **Export plugin** (`modules/sdf_proxies/editor/bblight_fields_export.cpp`, editor build only): runs only if `bblight/enabled`, `dynamic_objects`, `auto_proxies` and `mesh_fields` are on. It loads every exported scene, finds the moving meshes with GI mode Dynamic (`SDFAutoProxies::wants_field`), bakes missing fields (into the editor's cache so the next export reuses them) and puts the files into the game. Meshes that a box describes well (fill from 70 %) get no file. Meshes that arise only at runtime keep box or capsules.
- **Tested:** run 1 bakes and writes the file; run 2 with `--bake=0` (like an exported game) loads it and gives the same picture. A real export with the editor build (`--export-pack`, scene with an L mesh, GI mode Dynamic): the plugin bakes the field (1.3 KB), puts it in the cache and the pack file contains `.godot/bblight_fields/<key>.fld`. This also works **without a window** (`--headless --export-pack`); baking in the plugin needs no graphics card; with or without a prior `--import`. Check script: `tests/bblight_export/check_export.sh <editor build>` (test project with an L in a scene, an imported `.obj` L and a box; expects 2 files in the pack, the box gets none). **Not tested:** that a game loads the field from this pack, export for Android/Web.
- Test of the mesh field (`tests/bblight`, software Vulkan, `--lshape=1 --nosun`, sky light only, view into the room): interior brightness without an object 0.0090; L as a **static reference** (SDFGI voxelises it itself) 0.0029; L as a distance field **0.0029**; L as a box 0.0007 (also blocks the gap). With sun the reference is darker because the static L also removes the sun patch in the light cache, which a moving object cannot (no light in the field, see 3a).
- Not tested: frame time (baking and stamping), large meshes, rotated instances, meshes with open edges (sign by parity is wrong there), more than 64 different fields at once.

## Stage 3c: moving objects bounce light back

Until stage 3b, moving objects were black occluders: rays stuck to them and read a light of zero there (or the light that neighbouring walls had "bled" into the air voxels). Now they are surfaces with a colour of their own.

- **Order per frame.** Before: take last frame's objects out of the field, `update_cascades`, `pre_process_gi`. New: **stamping before the direct light** (`update_light`). The ray test for the sun and other lights in the direct-light pass now sees the objects, so they cast shadows onto the GI surfaces. This was not so before: a box in the doorway let 6 to 10 times more light into the room than a static crate at the same place (mean 0.0235 against 0.0023). Then `update_light`, then the **light pass**.
- **Light pass** (`bblight_stamp.glsl`, variant `MODE_BOUNCE`, `bblight_light_dynamic()`): one pass over the grid per cascade. For every voxel in the object and in the ring around the surface (up to 1.75 cells) that is air in the static world: normal from the gradient of the distance, albedo of the nearest proxy (from the mesh's material, otherwise grey), light as in SDFGI's direct-light pass: sun, point and spot lights from the same light list (not area lights), shadows by ray in the static field (without the objects), plus the probe light on the sides the sun does not hit (multiple reflection with `bounce_feedback`). It writes in the same format as SDFGI (RGBE9995 and a weight per direction); the probe rays read it unchanged.
- **Backup and reset.** The three light textures of the cascade are copied after `update_light` and copied back at the start of the next frame, like the distance field. Cost: one pass over 128³ per cascade plus three copies of about 20 MB per cascade in total. Memory for the backup is allocated only when the setting is on and an object stands in the cascade.
- **Setting** `rendering/global_illumination/bblight/bounce_light` (default on, acts only with `dynamic_objects`). Off: objects occlude and cast shadows but return no colour.
- **Measurement** (software Vulkan, picture comparison only). Room with a door, box in the door: static crate 0.0023, moving box with bounce 0.0026, without 0.0024 (before 0.0235). L mesh without sun: reference 0.0029, moving 0.0029. A red object outdoors (2 m box) in sunlight beside the house; difference to the scene without bounce in the red channel: floor beside the object +0.67 (static reference +0.61), house wall near the object +0.12 against +1.02, door/interior +0.43 against +3.51. So the nearby light is right, but the far field (light that arrives over the object's shadow side and several bounces) is about 12 % of the reference, too weak. The cause was not found; checked and excluded: number of sides, shadow test, probe index.
- **Limits.** Objects do not occlude each other in the light (the shadow test runs in the static field). Only the own cascade is sampled for the shadow; a ray that leaves it counts as free. Only sun, point and spot, no area lights, no emissives. SDFGI updates the light on static surfaces only every few frames (`frames_to_update_lights`): if an object moves away, its shadow on the GI light stays that long.

### Re-measurement after the first PC values

The first cloud numbers (floor beside +0.67 against +0.61 of the static reference) were a measurement error: with sun 1.5 the floor in the picture was burnt out. Measured correctly (pixels under 235, without the crate itself, red crate against static red crate, red channel), the first light at the floor was about 2.2 times and in the far field 12 to 35 %. A dump of the light texture showed the shadow sides were right and the sun sides about twice as bright. Cause: the objects' shadow march began 1.5 cells before the surface in the field without the objects, whereas the direct-light pass begins at the surface itself, in the field with the objects, and takes the smallest distance on the path as a soft shadow (grazing light thereby becomes weaker). Now the light pass does the same, and the ring around the surface is, as in SDFGI, the 26 neighbours (up to 1.25 cells).

Afterwards: mean over the picture without the crate, moving against static: 0.98 (crate near the door) and 0.93 (crate further away). At the floor beside the crate about 1.2 times. In the far field (door/interior, 3 to 8 m away) too little still arrives (crate near: 44 %, far: about 8 to 15 %). The dump of the light texture shows the same shadow sides as for the static crate, so the cause is not in the light written but in the path to it. Open. Repeat with `tests/bblight/compare_bounce.sh <godot> [x,y,z] [sun]`.

The ratio depends strongly on how the crate lies on the voxels: if its faces stand exactly on cell borders (position 1.8 / 1.0 / 4.8 with 0.2 m cells) it is 0.67 to 0.75; with a crate shifted by centimetres between 0.67 and 0.95 (probes) and 0.9 to 1.6 (picture). So it is no fixed factor, and a single position says little: always average several positions.

Brightness floor on a PC: with all graphics PRs in the build the absolute values there are higher (door test without an object 0.0384 against 0.0185, leak test without BBLight 0.0981 against 0.0203, with 0.0538 against 0.0023). Narrow down with `tests/bblight/main.gd`: `--sky=<f>` scales the sky light (0 = black), `--dumpenv` writes all brightness-relevant settings (environment, camera attributes, viewport, `rendering/`) to `user://env_dump.txt`; two builds can then be compared with `diff`.

## Known open issues

Everything below is off by default (`bblight/enabled`, `dynamic_objects`) or active only with BBLight on, so none of it changes an existing project. Measured on a PC unless noted.

- **Thin walls still leak a little.** Closed test room, sun on, mean luminance inside, stock SDFGI to BBLight, measured on a PC: 0.3 m wall 0.098 to 0.020, 0.2 m 0.128 to 0.063, 0.1 m 0.181 to 0.108. Cause of the difference between cloud and PC: lavapipe samples 3D textures nearest. With `BBLIGHT_EMU=1` (debug builds, filters by hand) the cloud reproduces the PC within 10 %, so the following was developed there. Two changes on the probe rays, both only with BBLight on: a ray hit counts one cell before the surface (no slipping into a wall one or two cells thick), and the face of a hit that counts is the one that looks at the ray (the light cache stores the share of each face, but in a thin wall the gradient of the field is flat or points to the outer face). Cloud with `BBLIGHT_EMU=1`, stock to old BBLight to new: 0.3 m 0.095 / 0.018 / 0.006, 0.2 m 0.126 / 0.057 / 0.028, 0.1 m 0.176 / 0.096 / 0.068. Where walls are thick enough to have no leak, light is not lost: door scene with 0.6 m walls stock 0.0374, new 0.0365; with 1.0 m walls stock 0.0258, new 0.0301. What stays: what the light cache holds for a wall thinner than a voxel cannot be split between its two faces, and the voxelisation of an exactly cell-aligned thin wall can have a hole in its middle. For walls of 0.1 m the real answer is the ray-traced probe update (`bblight/rt_probes`, below).
- **A moving object blocks light only about 42 % as much as the same static shape** in the PC door test (L-shaped object). Cloud: equal. Cause open.
- **Bounce from a moving object is 20 to 25 % too weak** (PC sweep over 8 positions: image 0.72, probes 0.80 of a static box of the same colour). Cause open; light-texture sums show the ring of voxels one cell too thick.
- **GPU time and memory per rung of the quality ladder are guesses**, not measured on a real card.
- **The debug dump** (`bblight_debug_dump`, `BBRAYLOG`, debug views, `BBLIGHT_*` environment variables) is for debug builds only and hard-wired to `tests/bblight`. It is removed before a release.

## Test

Built and run in the cloud VM with software Vulkan (lavapipe, no real graphics chip). Project: `tests/bblight`.

```
godot --path tests/bblight --rendering-driver vulkan --rendering-method forward_plus -- --bb=1 --out=on.png
godot --path tests/bblight --rendering-driver vulkan --rendering-method forward_plus -- --bb=0 --out=off.png
```

More arguments: `--quality=<0..3>`, `--strength=<f>`, `--door` (door in the front wall), `--cam=<in|out|door>`, `--thin=<m>` (wall thickness, default 0.3), `--frames=<n>`. The script writes `MEAN_LUMA`, the mean brightness of the picture.

The scene: a 6 × 6 × 3 m room with 0.3 m thick walls on a sunlit floor, camera inside. Without a door the room sees only its own dark walls from inside, so any light in the picture is leak.

| Case | BBLight off | BBLight on (Medium) |
|---|---|---|
| Room closed, wall 0.3 m | 0.0202 | **0.0023** |
| Room closed, quality Low / High / Ultra | | 0.0049 / 0.0024 / 0.0023 |
| Room closed, wall 0.2 m | 0.0597 | 0.0229 |
| Room closed, wall 0.1 m (half a cell) | 0.0971 | 0.0351 |
| Room with door, view into the room | 0.0524 | 0.0494 |
| Room with door, view to the door | 0.0869 | 0.0884 |
| Outside view of the room | 0.7533 | 0.7545 |

That is: leaks drop by about 85 to 90 percent where SDFGI can see the wall, and whatever really receives light (room with door, outside view) stays almost equally bright. Comparison picture: `/mnt/project-files/bblight/bblight-lichtlecks-vergleich.png` (top row brightened 6 times). Without `BBLIGHT_VISIBILITY` in the shader, the program compiles without errors and gives the picture as before.

Not tested: real GPU and frame time, multiview (VR), half-resolution GI, interplay with `use_occlusion`, large scenes with several cascade transitions, atmosphere, terrain (BBTerrain) and weather. Terrain with heights from the shader is not voxelised by SDFGI; BBLight changes nothing there.

## Files

- `servers/rendering/renderer_rd/shaders/environment/gi.glsl`: `bblight_*` functions and hook-in in `sdfvoxel_gi_process` (all under `BBLIGHT_VISIBILITY`).
- `servers/rendering/renderer_rd/environment/gi.cpp/.h`: reading settings, push constant (`bblight_steps`, `bblight_strength` in the previously unused fields), define.
- `servers/rendering/rendering_server.cpp`, `doc/classes/ProjectSettings.xml`: settings.
- `SConstruct`, `editor/settings/editor_build_profile.*`: build switch `bblight`.
- `tests/bblight`: test project.

## RT probes and direct shading

Setting `rendering/global_illumination/bblight/rt_probes` (Off, Auto, On; default Off) traces the SDFGI probe rays against the scene acceleration structure of the ray tracing builds instead of marching the SDF. The SDF path stays the fallback: without ray query support, with `raytracing=no`, or when the RT variant of `sdfgi_integrate.glsl` does not compile. Auto is On except on CPU devices.

`rt_probes_shading` decides how a hit is lit:

- **Cached**: the hit reads the SDFGI light cache of the finest cascade that holds it, a little inside the surface. One cached colour exists per voxel and face, so a wall thinner than a voxel still shares light between its two faces, and moving or skinned objects, moving lights and emissive surfaces only show up after the cache caught up.
- **Direct** (default; it only matters when `rt_probes` is on, which stays Off by default): the hit is shaded where it lands. Albedo and emission come from the hit material (bindless textures), light from the lights of SDFGI (directional, omni, spot and area lights; area lights use the same LTC diffuse integral as the scene lighting, scaled like it (colour times pi, integral divided by 2 pi: a factor 0.5 on the raw integral, 1 / 2 pi in physical light units), with the shadow ray going to a random point of the light per probe ray and frame) with a shadow ray for each of the four strongest lights at that point, and bounce light from last frame's probes with the same albedo feedback as the light cache. The 8 probes around the hit are blended and a probe that the hit cannot see (a ray to it is blocked) is left out, so thin walls do not pass light. Nothing is shared between two faces, so walls of any thickness do not leak, and what moves, switches or glows is in the probes after a few frames.

Luma in this document: `MEAN_LUMA` of the test is the mean of the encoded (sRGB) picture values, not of the light. For dark scenes (values below about 0.04) the two agree; for bright ones ratios of encoded means are not energy ratios (a picture twice as bright in light is about 1.4 times in encoded values). The test also prints `MEAN_LUMA_LIN` (mean of the linear light); numbers elsewhere in this document are encoded means unless they say linear, so read the percentages of the bright scenes as rough. Ratios in the dark scenes (thin walls, dark rooms) stand.

PC measurements (RTX 5090, Forward+, mean luma of the test room (encoded), path tracer as reference): door 0.3 m path tracer 0.0865, stock 0.1349, direct 0.1117, cache 0.0887, SDF path 0.0681; door 0.6 m path tracer 0.0740, stock 0.0391, direct 0.0780, cache 0.0551, SDF path 0.0373; thin walls 0.1 / 0.2 / 0.3 m without a door (path tracer 0): stock 0.181 / 0.128 / 0.098, direct 0.0013 / 0.0059 / 0.0073, cache 0.204 / 0.064 / 0.014, SDF path 0.081 / 0.030 / 0.0065. Direct costs about 0.1 ms more than cached (0.4 against 0.3 ms per frame), the path tracer 2.6 to 5.3 ms. Direct is the default shading because it is the closest to the path tracer in every scene we tried and does not leak; the SDF path stays the fallback without ray tracing hardware. The bounce light of direct mode uses the environment's bounce feedback (0.5): it is 1.05x the path tracer at the 0.6 m door and 1.29x at the 0.3 m door, and no single value fits both.

Test options: `tests/bblight --rt=2 --rtshade=0|1 [--react=lamp|move --nosun] [--pt=4]` (path tracer as reference), scene options `--wallcol=r,g,b --room=w,h --lamp=energy --sky=f --sun=f --area=energy --areasize=m --areadrop=m --spot=energy --noambient --sunlightonly`, `MEAN_LUMA_LIN` for linear light. `tests/bblight/mini.tscn` is the one-light, one-wall scene for light energies. Cloud numbers (lavapipe with `BBLIGHT_EMU=1`) are guides; real numbers come from a PC.

### Known limits of direct shading

- **Dark rooms next to a sunlit patch.** With dark walls (albedo 0.05), a 0.3 m wall with a door and a sunlit patch on the floor inside, SDFGI (stock and RT probes alike) lights the floor deeper in the room (cloud, encoded means: path tracer 0.0038, stock 0.0155, direct 0.0159; PC: 0.0035 / 0.0090 / 0.0092). A flat floor cannot be lit by a flat sunlit patch, but the probes' octahedral texels are coarse and smear the grazing light into the upward lobe. At a 0.6 m wall direct shows it more strongly than stock (cloud 0.0136 against 0.0084, path tracer 0.0029) because direct sees the patch at full brightness, the light cache averages it over its voxels. The averages are 3 to 4 of 255 in the encoded picture, so it is only visible with auto exposure; accepted for now. It is not a leak through walls and not the sun disc of the sky (a light-only sun gives the same numbers).
- **Area lights and the path tracer.** The raster renderer treats an area light as a fixed-power Lambertian emitter (the radiance falls with the area, `area_normalize_energy`), checked against the analytic value in a minimal scene (`tests/bblight/mini.tscn`: one white wall, one light, no bounce; pixel = pi * energy / area * form factor * distance^(2 - attenuation)). The path tracer's area light does not depend on the size of the light and has no emission cosine: at a light 2 m from a wall it gives the same value for 0.5 to 3 m side lengths (raster: 0.49 / 0.46 / 0.38 / 0.29), and at the walls of a room it is up to 7 times brighter than the raster. Omni lights agree exactly (energy / distance with the default attenuation). Calibrate area lights against the raster renderer, not against the path tracer, until the path tracer is fixed. Stock SDFGI (`sdfgi_direct_light.glsl`) uses the raw LTC integral without the factor, so its area lights are twice the raster value; left alone so that existing projects keep their look. With the sun and a door (cloud, linear light, `MEAN_LUMA_LIN`), RT direct is 1.3 to 2 times the path tracer, and the excess depends on the cell size (cells 0.4 / 0.2 / 0.1 m: about 2.0 / 1.8 / 1.3 times), so it is the probe smearing described above and not a mistake in the shading energy.

### RT probes and the light list

The RT probe rays shade a hit with the lights of SDFGI. The light lists of the cascades leave out lights above their maximum cascade (`sdfgi_max_cascade`, default 2), so the list of the outermost cascade is empty of positional lights with the default of four cascades. The RT probes therefore use a list of their own (every light that reaches the outermost cascade, `bblight_rt_lights_buffer`). Before, spot, omni and area lights gave no bounce light in RT mode with four cascades (a test with three cascades, like `tests/bblight`, did not show it; `tests/bblight_spot` has the default four).

### Dropped experiment: depth moments

A variant stored, per probe, a mean and a mean square of the ray distance (Chebyshev test as in DDGI) to cut light leaks at double walls and corners. It costs 1.5 MB per cascade and one extra ray, and it did not replace the "count the hit one cell earlier" trick of the SDF path (thin wall 0.1 / 0.2 / 0.3 m: 0.070 / 0.029 / 0.006 with maps against 0.068 / 0.028 / 0.006 without) nor did it help at a 0.6 m door or a double wall. It was dropped in favour of direct shading.
