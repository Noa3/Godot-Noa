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
- Only if drawing the static casters costs more than putting the copy back (see "Cost gate" below).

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

## Cost gate (GPU-bound devices)

Putting the kept depth back is a copy of the whole shadow map (plus a barrier), whatever the scene holds. On the
PC tests the cache dropped draw calls as designed (cube 143 -> 21, spot 36 -> 11) but cost 0.4-0.7 ms (+7-25 %)
on the AMD integrated GPU with about 250 casters in range, because drawing 250 simple objects into a 512 x 512
map is cheaper than the copy; on the RTX 5090 the difference was 0.01-0.05 ms. The CPU saved about 0.5 ms.

So a light only uses the cache when its static casters are expensive enough to draw:

- Per caster the cull estimates the cost in triangles (`mesh_get_shadow_draw_cost`: the mesh's triangles, the
  middle level of detail for surfaces that have them, plus 16 per surface for the draw itself). It is kept with the
  other shadow flags and refreshed with them.
- The sum over the static casters of a pass must reach `static_cache/min_static_cost` (default 100,000
  triangles) for a 512 x 512 map and proportionally more for bigger maps (cost x extent^2 / 512^2); smaller maps use the same limit, because most of what the copy costs is a fixed part.
- If it does not, the light draws everything together as before (and the 3-redraws / 8-casters rules are not
  what decides, this one is). Nothing is stored for it.

The default is an estimate from the integrated-GPU numbers above (0.17 ms per copy is about 85,000 triangles at
a few hundred million triangles per second), not a measurement of the break-even point. `tests/static_objects/sweep.sh`
measures it: it runs the shadow scene with the cache off, always on (`min_static_cost=0`) and with the default
gate for 250 to 15,000 casters in range (boxes, and spheres with 576 and 4,096 triangles) and prints the GPU time
of the driver. Where "always on" starts to beat "off" is the value for that GPU class; set the default to the
highest break-even of the GPUs that matter (weak ones), and a quality level may raise it.

A software rasteriser (llvmpipe) is not a guide here: it draws triangles on the CPU and copies are cheap, so it
shows the cache winning even at 250 casters. Only counts are comparable.

### PC measurement (integrated AMD GPU and RTX 5090, Forward+ and Mobile, sweep.sh, 150-frame median GPU time)

- The cache copy costs a flat 0.2-0.55 ms for cheap casters, independent of how many there are. Boxes never win on the
  integrated GPU (always-on loses 5-12 % at every count); 4096-triangle spheres win from 250 casters (-0.9 ms, 11-17 %),
  -1.4 ms by 1000; 576-triangle spheres are about break-even.
- The scene's casters in light range saturate (the 15,000 run has the same casters in range as the 4,000 run), so the
  numbers above are per light range, not per scene. In the gate's units (static cost summed per pass, average over the
  passes of the sweep scene): boxes 1k-10k, 576-triangle spheres 29k (250) / 110k (1000) / 233k (4000), 4096-triangle
  spheres 194k (250). The default limit 100,000 per pass picked the better setting in every cell of the integrated GPU
  within 0.03 ms (the exception: 576 triangles at 15,000, where it stays off and gives up 0.1 ms). On the RTX 5090 on and off
  differ by at most 0.18 ms of 3.5 ms, so nothing there depends on the limit.
- The Low quality level makes shadow maps smaller; the limit does not shrink with them (floor of one 512 x 512 limit),
  so weak devices keep leaning towards off unless the casters are really heavy. No extra Low setting was added:
  raising the limit for Low would switch off the 4096-triangle case, which is the one that wins.
