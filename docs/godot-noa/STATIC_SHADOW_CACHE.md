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
CSG output is a mesh and is fine), and alpha tested casters whose texture was changed at runtime
(`ImageTexture.update`, `texture_replace`, ...; the shadow follows the texture content and Godot has no change
notice for that, so such a caster is treated as moving from the first change on).

Meshes with levels of detail are fine. A shadow draws the level the camera distance picks, so the kept copy
stores which level each static caster had (a signature over all of them, computed when the pass is drawn) and is
made again only when a caster really changes level. The image is the same as without the cache.

## When it is used

- Only for lights whose shadow was redrawn in at least 3 frames in a row (a quiet light never pays).
- Only if at least `min_static_casters` (8) casters are static and they are not outnumbered by moving ones.
- If the copy is made 4 times in a row without being reused (the light moves, or its casters change all the
  time) the cache is switched off for that light for 180 frames and its memory is freed.
- Copies that were not used for 600 frames are freed. Total video memory is capped by
  `static_cache/max_memory_mb` (64, mobile 16); lights that do not fit draw as before.
- Not used for reflection probes, the sun, or in Compatibility.

## Texture changes and levels of detail

- **Textures.** A shadow follows the alpha of an alpha tested material, and Godot has no change notice for the
  content of a texture. So a texture that was changed after it was created (`ImageTexture.update`, a replaced
  texture, a proxy, 3D textures) is remembered (`updated_at_runtime`) and a count of such textures goes up
  (`texture_runtime_update_epoch`). When the count changes, every caster re-checks its materials; a caster
  whose alpha tested material uses such a texture is treated as moving from then on (never kept), so the light's
  copy is made again without it. Opaque materials are not affected (their shadow does not read textures).
  Material parameter changes and texture swaps already bump the instance revision.
- **Levels of detail.** A shadow pass draws the level the camera distance picks. Meshes with levels of detail
  (Godot makes them for every imported mesh) are kept like any other caster, and the renderer computes a
  signature of the chosen level of every static caster when it draws the pass. A copy is only put back if the
  signature is the same, else the static casters are drawn again and the copy is made again. The image is the
  same as without the cache (0 difference at 13 frames, Forward+ and Mobile).
  Cost: with a still camera the copy is reused every frame. A moving camera changes the level of one caster
  or another from time to time: in the test (2,500 spheres with 9 levels, 3 spot lights) a slow dolly
  (0.08 m per frame) made the copy about every 4th frame, a fast one made it so often that the "4 builds in a row" rule
  switched the light's cache off for 180 frames (then it costs what it cost before).
- `static_cache/lod_max_age` (frames, default 0 = exact) lets a copy keep outdated levels of detail for that long.
  That changes the image a little: with 10 frames, at most 25/255 on about 300 pixels of 230,000 (silhouette of
  the coarse level in a shadow), with 30 frames up to 42/255 on about 700 pixels. Without the cache a shadow that
  is not redrawn also keeps the levels of detail it was drawn with, so this is the same kind of staleness.
  With 10 frames the copy was reused 235 times and made 24 times in the same run in which exact mode gave up.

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
  It also adds a static alpha tested box whose texture is changed at frame 185; run it with `--movers=1`,
  the moving caster makes the light redraw so a kept copy would show the old holes.
- `--lod=1` uses spheres with levels of detail (made with `ImporterMesh.generate_lods`, needs
  `module_meshoptimizer_enabled=yes` in a minimal build), `--camorbit=1 --camrange=8` moves the camera so levels change.
- `--lightmove=1`, `--allmove=1`, `--movers=0` cover the fall-back cases.
- `--mode=memory` (cost per plain node) and `--mode=cull --merge=1|--multimesh=1` (what merging static meshes
  would save: 5.8 ms CPU at 17,750 visible objects in Forward+, but worse shadows and culling; not built).

## Cached sun cascades

`rendering/lights_and_shadows/directional_shadow/cached_cascades/enabled` (off, needs a restart) gives the sun the same
treatment. A normal cascade is fitted to the part of the camera frustum it covers, so it moves whenever the camera
moves or turns, and everything in it is drawn every frame. A cached cascade is fitted to the **sphere around the camera**
that reaches the far end of its range (rotation does not change it), enlarged by `cached_cascades/margin` (20 % of the
radius), and kept where it is, snapped to its own texel grid, until the camera comes closer than the margin to its
edge. Only then it moves, by whole texels (no swimming), and what was drawn into it is drawn again. In between,
the casters that did not change for a while (the rules of this cache, see above) come from a copy of the cascade and
only the moving ones are drawn on top. The picture is the same as drawing everything into the same cascade (tested
pixel for pixel).

- Cost: one copy of the directional atlas (for a 4096 atlas with 16 bit depth 32 MB), limited by
  `cached_cascades/max_memory_mb` (256), counted apart from the positional cache. Texels are about 1.4 times larger for
  the same map size (sphere instead of frustum slice, plus the margin), so use a larger atlas where the copy makes it
  affordable (Ultra).
- Used for perspective cameras, 1 or 4 splits, in Forward+ and Mobile. Reflection probes, orthogonal cameras and the
  two-split mode draw as before (the two-split tiles are not square). A light that turns every frame, or whose casters
  change every frame, switches the copies off for 180 frames after four builds in a row without a reuse, the same as
  positional lights. While it is off, casters that cannot cast on what the camera sees are culled as usual.
- Two cameras that render the same sun in the same frame (split screen, viewports) take the volume from each other: it
  is correct, but nothing is reused.
- The cascade is kept per light, so the volume (position, size and the light's axes) is part of what the copy is keyed
  on, together with the casters and the light's own state.

Measured (software Vulkan, 2000 boxes, 2 moving casters, camera walking along x, 4096 atlas, `tests/static_objects`
`--mode=shadow --sun=1 --movers=2 --cam=near --camwalk=0.04 --cascades=0|1`):

| | draw calls | median frame | objects in frame | texture memory |
| --- | --- | --- | --- | --- |
| normal cascades | 29 | 13.4 ms | 549 | 34 MB |
| cached cascades | 12 | 10.9 ms | 258 | 66 MB |
| cached, sun turning 0.3 degrees per frame | 29 | 12.8 ms | 501 | |
| cached, camera 36 units per second | 11 | 11.0 ms | 237 | |

`--nocache=1` (same placement, nothing kept) against the cache gives the same picture byte for byte. Mobile runs it too
(12 draw calls). Not measured: GPU time on a real card, many viewports, a light that moves slowly.
