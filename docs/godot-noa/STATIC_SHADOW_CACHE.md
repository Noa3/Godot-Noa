# Static shadow cache (positional lights)

## What Godot does without it

- **Forward+** merges equal mesh + material pairs into instanced draws on its own. **Mobile** and
  **Compatibility** do not (PR 169 and 194 add it). 2D batches neighbouring items with equal texture
  and material in all three renderers. There is no Unity-style static batching or static flag.
- An omni or spot shadow is only redrawn when something in the light's range changed, but then it is
  redrawn completely. One moving character in a lit room makes every light that reaches it redraw all
  its shadow casters, every frame. The sun is redrawn every frame (far splits: see SHADOW_REUSE.md).

## What this adds

A shadow that is redrawn again and again splits its casters into
*static* (not updated for `min_static_frames` frames) and *moving*. The depth of the static ones is
drawn once and kept in a per-light texture. In the following frames it is copied back and only the
moving casters are drawn on top. The depth values are the same ones a full redraw gives, so no switch
is needed; `static_cache/enabled` (default on, restart) only exists to turn the memory use off.

Nothing has to be flagged, no project file or node is changed. "Static" is detected by the
renderer: every update of an instance (transform, mesh, materials, visibility, layers) stamps it, and a
script that moves, hides or re-materials a static object makes it moving again in the same frame.

Never static (always drawn as moving): skeletons and blend shapes, animated shaders (TIME), materials with
their own `vertex()` function (it can read global uniforms), materials that use a live viewport texture,
per-instance shader uniforms, visibility ranges, everything that is not a plain mesh (MultiMesh, particles,
CSG output is a mesh and is fine), and meshes with levels of detail (the level follows the camera, a kept
copy would not; `lod_camera_tolerance` > 0 allows them and remakes the copy when the camera moved that far).

## When it is used

- Only for lights whose shadow was redrawn in at least 3 frames in a row (a quiet light never pays).
- Only if at least `min_static_casters` (8) casters are static and they are not outnumbered by moving ones.
- If the copy is made 4 times in a row without being reused (the light moves, or its casters change all the
  time) the cache is switched off for that light for 180 frames and its memory is freed.
- Copies that were not used for 600 frames are freed. Total video memory is capped by
  `static_cache/max_memory_mb` (64, mobile 16); lights that do not fit draw as before.
- Not used for reflection probes, the sun, or in Compatibility.

## Memory

One copy per light and pass, as big as the light's shadow in the atlas, in the atlas depth format:

| Light | Pass copies | Default atlas (4096, 16 bit) |
| --- | --- | --- |
| Spot / Dual Paraboloid omni | 1 / 2 | 0.5 MB / 1 MB |
| Cube omni | 6 | about 4.7 MB (cube faces are 32 bit depth) |

Measured (Forward+, software Vulkan): 3 cube lights +14 MB, 4 spot lights +2 MB. A bigger shadow
atlas or fewer subdivisions make copies bigger; the cap above keeps it bounded.

## Where it sits in the code

- `RendererSceneCull::_shadow_collect_casters` splits the casters of every shadow pass and builds the
  content id (sum of per-instance hashes of pointer + revision, plus the light's own revision, pass and
  size). `RenderShadowData` carries `static_instances`, `cache_mode`, `cache_id`.
- `LightStorage::shadow_static_cache_*` keeps the textures (store / restore / sweep / budget).
- `RenderForwardClustered` and `RenderForwardMobile::_render_shadow_pass` queue "static pass (clear) +
  store copy" or "restore copy" followed by the moving casters (no clear); the copies run between the
  passes in `_render_shadow_end`.
- With the cache on, the light does not use the tighter camera-based caster culling (the copy has to be
  complete). That is the only visible difference to a run without the cache: that culling leaves a few
  pixels of old shadow outside what the camera needs; the cached result equals a run without tighter culling
  pixel for pixel.

## Measurements (llvmpipe, 640x360, not GPU times)

tests/static_objects, `--mode=shadow`, 2000 or 5000 plain cubes (no scripts), 1 to 2 moving cubes.

| Case | Draw calls off -> on | Frame ms off -> on |
| --- | --- | --- |
| Forward+ spot, 3 lights | 36 -> 11 | 25.4 -> 19.5 |
| Forward+ dual paraboloid, 3 lights | 63 -> 14 | 29.7 -> 27.3 |
| Forward+ cube, 3 lights | 144 -> 14 | 51.4 -> 47.0 |
| Forward+ spot, 4 lights, 5000 cubes | 45 -> 11 | 30.0 -> 26.4 |
| Forward+ cube, 4 lights, 5000 cubes | 187 -> 22 | 71.9 -> 62.7 |
| Mobile spot, 3 lights | 810 -> 250 | 34.2 -> 24.2 |
| Mobile cube, 3 lights | 1070 -> 256 | 65.5 -> 53.0 |
| Moving light (never reusable) | | 50.7 -> 48.2 |
| Every 4th object moving | | 49.9 -> 49.6 |
| No moving object (cache not used) | | 19.0 -> 19.1 |

A software rasteriser also draws the main view, so the real saving is in the shadow part of the frame;
GPU times on real hardware are still missing.

## Test

`tests/static_objects/main.gd` (arguments after `--`):

- `--mode=shadow --n=2000 --lights=3 --range=60 --movers=2 --lighttype=spot|dp|cube --cam=near --frames=200`
- `--events=1` moves, hides and re-materials static cubes and moves a light at set frames;
  `--shots=prefix` saves frames around them. Run once as is and once with a project override
  `rendering/lights_and_shadows/positional_shadow/static_cache/enabled=false` (override.cfg, needs a restart)
  and compare the images.
- `--lightmove=1`, `--allmove=1`, `--movers=0` cover the fall-back cases.
- `--mode=memory` (cost per plain node) and `--mode=cull --merge=1|--multimesh=1` (what merging static meshes
  would save: 5.8 ms CPU at 17,750 visible objects in Forward+, but worse shadows and culling; not built).
