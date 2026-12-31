# Virtual shadow maps

Design for a page-based shadow map for the sun (later local lights), the counterpart of Unreal's Virtual Shadow Maps (VSM).
It sits next to the existing cascaded shadow maps, is off by default, Forward+ only, and falls back to the cascades.
Background and the cheaper steps that come first: [SHADOW_DETAIL.md](SHADOW_DETAIL.md) (receiver plane bias, contact shadows, cached cascades), [STATIC_SHADOW_CACHE.md](STATIC_SHADOW_CACHE.md), [MEMORY_BUDGET.md](MEMORY_BUDGET.md).

## 1. What our shadows hold today

Computed from the code (`light_storage.cpp`, `render_quality.cpp`). Depth is 16 bit by default (`directional_shadow/16_bits`, `positional_shadow/atlas_16_bits`), 32 bit costs twice as much.

| Part | Bytes |
| --- | --- |
| Sun atlas (`directional_shadow/size`) | size² × 2 (4 cascades share it, each cascade is size/2 wide) |
| Positional atlas (`positional_shadow/atlas_size`) | size² × 2 |
| Omni cube shadows | one cubemap per tile size: 6 × (tile/2)² × 2, only while such lights exist |
| Static cache of positional lights (PR 452 / 1114) | at most `static_cache/max_memory_mb` (64 MB, mobile 16 MB), one copy of a map per light that qualifies |
| Cached sun cascades (stage C) | at most one more sun atlas (copy of every cascade), own limit `cached_cascades/max_memory_mb` (256 MB) |

Per quality level (`RenderQuality` presets, 16 bit):

| Level | Sun atlas | Positional atlas | Both | With sun cascade cache |
| --- | --- | --- | --- | --- |
| Low | 2048² = 8 MB | 2048² = 8 MB | 16 MB | +8 MB |
| Medium, High | 4096² = 32 MB | 4096² = 32 MB | 64 MB | +32 MB |
| Ultra | 8192² = 128 MB | 8192² = 128 MB | 256 MB | +128 MB |

These are fixed numbers typed into a preset or a project setting. They do not look at the card: a 32 GB card and a laptop iGPU get the same 64 MB at Medium, and the sharpness is the same too, because the texel size follows the map size, not the pixels on the screen.

Sharpness for this memory (720p, 70 degrees, measured in SHADOW_DETAIL.md): 4 cascades of 2048² give 1.0 to 5.7 shadow texels per screen pixel (blurry only below 3 m). To stay at 1.1 or better everywhere at 1080p one needs about 7 clip levels of 4096², that is 224 MB (16 bit) and all of it drawn every frame.

## 2. What a page pool takes

Unreal: pages of 128 x 128 texels ([Epic documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine)); a page is drawn and kept only where the depth buffer shows a pixel that needs it; the pool size is `r.Shadow.Virtual.MaxPhysicalPages`, default 2048, scalability levels 512 / 2048 / 4096 / 8192 ([cvar list](https://indxzero.github.io/ue544cvarwiki/articles/r.shadow.virtual.maxphysicalpages)). The documentation gives no byte count; with 32 bit depth (our assumption) a page is 64 KB:

| Pages | 16 bit | 32 bit |
| --- | --- | --- |
| 512 (Unreal low) | 16 MB | 32 MB |
| 2048 (Unreal default) | 64 MB | 128 MB |
| 4096 | 128 MB | 256 MB |
| 8192 | 256 MB | 512 MB |

How many pages one frame needs for about one shadow texel per screen pixel: the pixels that need a page are about `width x height / 128²` = 126 pages at 1080p (506 at 4K) if every pixel hit its page with the ideal texel size, and surfaces seen at a shallow angle (a ground plane) need two to five times more. So roughly **300 to 700 pages at 1080p (20 to 45 MB at 32 bit), 1200 to 2800 at 4K (75 to 180 MB)**. This is an estimate; stage 5 measures it. Against 224 MB for the clip levels above, a page pool takes a fifth to a tenth of the memory for the same sharpness, and the pool is a number we can choose, with a graceful loss of sharpness (coarser level) when it is too small.

Saving by caching: a page that no caster entered or left since it was drawn is not drawn again. In a typical frame (camera walking, a few moving characters) most visible pages are cached; only the strip at the camera's moving edge and the pages around moving casters are drawn. Unreal calls cached pages "very cheap". The cached sun cascades (stage C) already save the drawing of whole static cascades; the pages save it finer (a moving camera does not redraw a whole cascade).

## 3. The middle way and where it leads

One shadow memory budget instead of typed-in sizes:

- Budget = a share of the VRAM budget (`MemoryBudget`, PR 1102 reads the driver's budget with `vram_from_driver`; an explicit `vram_mb` wins), for example 6 %, clamped to 32 MB .. 512 MB. With no budget known the current numbers stay.
- Atlas sizes, the page pool, and the kept copies are chosen **inside** that budget. The kept copies (PR 1114 positional, cascade cache) are `MemoryBudget` consumers of level `CACHE` (rebuildable exactly), so they give memory back first when other things need it.
- Sparse residency without GPU-driven culling is possible: **the CPU culls per page group** (see 5). That is the plan. It is limited by how many pages can be drawn per frame (a budget, as Unreal also has), which caching keeps small. GPU culling (BBMesh GPU selection, PR 348) is a later step that removes that limit; it is not needed for the first result.

## 4. Design: sun clip levels with a page pool

```
camera depth ──► mark pages ──► allocate/evict ──► draw dirty pages ──► sample in the forward shader
(frustum, then   (needed set)    (pool, page table)  (CPU culled per page)   (page table lookup, PCF)
 depth buffer)
```

- **Clip levels.** Level L is a square in the light's own axes, side `S0 x 2^L`, centred on the camera and snapped to a whole page, with a virtual size of 8192 x 8192 texels = 64 x 64 pages (texel size `S0 x 2^L / 8192`). 13 levels cover 0.25 m to 2 km at 1080p with about one texel per pixel. A pixel uses the level whose texel size is closest to its screen footprint (from view distance, fov and viewport height, no derivatives), plus a user bias.
- **Page table.** One entry per virtual page (64 x 64 per level), addressed with wrap-around (toroidal) so that moving the level by whole pages keeps the pages that stay inside. An entry holds the physical page index and flags (resident, needed this frame, dirty, static). Stored in a storage buffer, read by the shader.
- **Pool.** One depth texture of 128 x 128 pages in a grid, size from the budget. A free list and an LRU list; when the pool is full, pages that are not needed this frame go first, oldest first. If needed pages exceed the pool the whole frame uses a coarser level bias (about 3 steps of 12 % size loss per halving), never a hole.
- **Marking.** Stage 4: from the camera frustum (CPU, conservative, no readback). Stage 5: a compute shader reads the depth buffer, computes level and page per pixel and sets a bit per page; the bits are read back asynchronously (1 to 2 frames late). Newly needed pages show the fallback for those frames.
- **Drawing.** The pool is a depth texture with a framebuffer like the sun atlas, so the existing shadow pass appends (`_render_shadow_append`, which already takes a rectangle) draw into the page rectangle with the page's own orthographic projection. Per frame at most N dirty pages (setting). Casters per page: one light-space query per level box, then every caster is binned to the pages its light-space bounds touch (O(1) per caster); only dirty pages build render lists. Static and moving casters are told apart as in PR 1114.
- **Invalidation.** A caster that moved (or appeared/disappeared, or changed material) invalidates the pages its old and new bounds touch. Stage 6 keeps static casters in a separate layer so a moving character does not redraw the static pages around it.
- **Sampling.** A function in its own include file next to `scene_forward_lights_inc.glsl`: world position to light space, level, absolute page, page table, PCF taps inside the physical page (a tap that leaves the page does its own lookup). Pages that are not resident use the cascade result. One bit of `ImplementationData.shadow_flags` (added by PR 1110) switches it.
- **Fallback.** While VSM is on, the existing cascades are still drawn, but small (one 1024² cascade, static cache from stage C makes it nearly free); the shader uses them where a page is missing and wherever the card cannot do VSM. With VSM off nothing changes.
- **Contact shadows, receiver plane bias, hybrid ray tracing.** Same contract as in SHADOW_DETAIL.md: the shadow factor is `VSM or cascade term x contact term x far term`; a light with ray-traced shadows replaces its terms and skips its raster pass.

Local lights (spot, omni faces) use the same pool and page table with one virtual map per face; they come after the sun.

## 5. Culling per page, CPU first

CPU: one convex query per clip level (the level box, as the cascade cull does today), then binning: a caster's light-space AABB gives a page range `[x0..x1] x [y0..y1]` in O(1); the caster goes into the lists of the dirty pages in that range only. Cost is proportional to casters x pages touched, and only for dirty pages. A page pass appends one render list of its casters (the same `_fill_render_list` as a cascade pass, just smaller). The limit is the number of passes per frame: each costs a render pass and a CPU list build, so the per-frame page budget (default 64) is the lever. A later step merges many pages into one pass (vertex shader chooses the page matrix, `gl_ClipDistance` clips to the page rectangle).

GPU-driven: BBMesh GPU selection (PR 348) already selects instances on the GPU; feeding it the page rectangles would produce per-page indirect draws and remove the pass limit. That needs indirect multi-draw in the shadow pass and is a separate project; nothing in the first stages depends on it.

## 6. Stages

Every stage is its own PR, has a result you can measure, is off for existing projects, and does not change the picture when off.

| Stage | Content | Result | Size |
| --- | --- | --- | --- |
| 1 | Cached sun cascades (camera-centred volumes, kept static depth), on PR 1114 | Fewer draw calls and less GPU time with a moving camera; the volume placement is the base of the clip levels | small, in progress |
| 2 | Shadow memory report and budget: kept copies are `MemoryBudget` consumers, `auto` sizing of the atlas from the VRAM budget | Bytes per level shown; memory follows the card | small |
| 3 | `VirtualShadowMap` core in its own files: level placement, toroidal page table, pool allocator with LRU, budget to pool size; unit tests, no GPU | Tested allocator and addressing | medium |
| 4 | Sun clip levels drawn into the pool (frustum marking, CPU per page, per-frame page budget), sampling in Forward+, cascade fallback | Visible: about one texel per pixel at all distances; memory table measured | large |
| 5 | Depth buffer marking (compute) with asynchronous readback, built | Fewer pages for the same picture, pool of 1/3 to 1/5 | medium |
| 6 | Static layer and invalidation by moved casters, built | Moving characters do not redraw static pages | medium |
| 7 | Local lights on the pool; GPU culling through BBMesh | Many lights with fine shadows | large, later |

Merge cost: stages 3 to 6 live in new files (`servers/rendering/renderer_rd/shadow/virtual_shadow_map.*`, one shader include). The hooks in files that Godot updates touch are small: pool creation and page passes in `RenderForwardClustered` (about 40 lines), the page plan in `RendererSceneCull` (about 30 lines), one include and one branch in `scene_forward_clustered.glsl`, project settings. Mobile and Compatibility never run it.

### Stage 4: what is built

Switch: `rendering/lights_and_shadows/directional_shadow/virtual/enabled` (off, needs a restart), plus `pool_size_mb` (64), `16_bits` (true), `max_pages_per_frame` (64) and `resolution_bias` (0). Files: `virtual_shadow_pages.*` (page table and pool, stage 3), `virtual_shadow_sun.*` (clip levels and page marking, no GPU), `renderer_scene_cull_virtual_shadow.cpp` (casters and draw list per page), `renderer_rd/storage_rd/light_storage_virtual_shadow.cpp` (pool texture and page table buffer), `scene_forward_virtual_shadow_inc.glsl` (lookup).

How it runs each frame:

1. The brightest shadow-casting `DirectionalLight3D` of the view owns the pool (one light only). Its clip levels are squares in the light's x/y plane, each twice as wide as the one before, placed so that one texel is about one screen pixel at the distance the level serves.
2. Pages are marked from the camera frustum slice of each level (the depth buffer takes over in stage 5, see limits).
3. A page is drawn when it is new or when a caster inside it changed (key = casters, their shadow revision, and the level placement). New pages go first, coarse to fine, then stale ones, at most `max_pages_per_frame` per frame. A page that is stale but valid keeps being sampled until its redraw.
4. The fragment shader picks the level from the view depth, reads the page table (a storage buffer, binding 45) and the pool texture (binding 46), and filters with the cascades' PCF kernel. Where the page is missing it tries up to three coarser levels, then the cascades.

The cascades are still drawn, as before: they are the fallback, and fog, contact shadows and other effects keep using them. So stage 4 costs memory and time on top of the cascades; the saving comes with stage 5 and 6.

Limits of this stage: Forward+ only; perspective cameras only; one light; no reflection probes; no PCSS (the filter is the soft PCF of the cascades, `shadow_blur` has no distance-to-caster effect); frustum marking over-estimates the pages (about 1300 pages for a vertical sun and 100 m, about 3200 for a low oblique sun, so a 2048 page pool fills over a few frames and falls back to the cascades where it is full); the directional light's `pad` field is not used (the light index sits in the page table header), because the ray tracing thread owns that field.

Measured on lavapipe (software Vulkan, so only the direction counts), `tests/virtual_shadow_map`, 960 x 540:

| Scene | Cascades only | Virtual shadow map |
| --- | --- | --- |
| Slats of 8 mm, stripe contrast (0 = none, 1 = full) | 0.28 | 0.60 |
| Far view up to 80 m, picture | | same as cascades |
| Texture memory (whole process) | 43.6 MB | 108.3 MB (64 MB pool) |
| Pool of 2 MB (64 pages) | | far view unchanged, cascades fill in |

### Stage 5: pages from the depth buffer

Stage 4 asked for every page that the view frustum touches, which is about two to four times what the picture shows. Stage 5 (`virtual/depth_marking`, on) finds the pages that visible surfaces use:

1. After the depth pre-pass, a compute pass (`virtual_shadow_mark.glsl`, class `RendererRD::VirtualShadowMark`) looks at one pixel in every 4 x 4, rebuilds its view position from the depth, picks the level and page exactly as the lookup in `scene_forward_virtual_shadow_inc.glsl` does, and sets one bit per page (64 x 64 bits per level, at the page's table index) in a small storage buffer.
2. `LightStorage` reads the buffer back asynchronously (`buffer_get_data_async`), keeps the last four readbacks and ORs them. They are only kept while the levels stand where they stood when the marks were made (a key over the sun's basis, level scale, level count and first page size), so a turning sun or a new pool throws them away.
3. `VirtualShadowSun::update()` still computes the frustum pages, but asks for a page only if the marks show it or one of its eight neighbours. The neighbours cover what the view uncovered since the readback (about 3 frames of latency); a page that is still missing falls back to the cascades for that long.

So the frustum estimate stays as the upper bound and the first frames, and the depth buffer cuts it down. Needs the depth pre-pass (on by default), no MSAA, one view and the whole render target; otherwise stage 4 behaviour. Transparent surfaces do not mark, they use whatever pages are there.

Measured on lavapipe, `tests/virtual_shadow_map`, pictures identical with and without marking:

| Scene | Pages asked for, frustum | Pages asked for, depth marking |
| --- | --- | --- |
| Far view (up to 80 m) | 822 | 326 |
| Near view (slats) | 488 | 298 |
| Far view, camera walking: pages in the pool / drawn per frame | 1874 / 19 | 937 / 3 |

### Stage 6: static layer and keys by caster

Two changes in how a page is kept up to date:

1. **Keys from the casters' side.** Stage 4 compared each page with every caster of its level (pages x casters). Now each caster adds its hash to the pages it covers (casters x pages they cover, limited to the requested pages), keeping one key for the still casters and one for the moving ones. A caster counts as still when it did not change for `shadow_static_cache_min_frames` frames and cannot change without being updated (the same test as the static shadow cache of PR 1114); everything else counts as moving and makes its pages new each frame.
2. **Static layer** (`virtual/static_layer`, on, restart). A page with still and moving casters used to be drawn from scratch each frame, so a character walking past a building redrew the building. Now such a page owns a slot in a second depth texture (an eighth of the pool, at least 16 slots, same page size; `VirtualShadowStaticLayer`, CPU only and tested). The first time, the still casters are drawn into the page and copied to the slot; afterwards the slot is copied back (a 128 x 128 texture copy) and only the moving casters are drawn over it. A slot is tied to the pool page and to the key of the still casters, so a changed still caster, a moved level or an evicted page makes the slot stale; the slot used longest ago is taken when none is free, and a page without a slot is drawn the old way. The copies run in the shadow pass list (`cache_before` / `cache_after`, the mechanism of the positional static cache).

Measured on lavapipe, `tests/virtual_shadow_map --mover=1` (81 static slats and one moving box), pictures identical with and without the layer:

| Scene | Casters drawn per frame, no layer | with layer | Draw calls | Video memory |
| --- | --- | --- | --- | --- |
| Near view, box walking through the slats | 53 | 3 | 222 -> 172 | +8 MB |
| Far view, camera walking, box moving | 86 | 7 | 128 -> 49 | +8 MB |

Not done: skinned or morphing meshes still count as moving even when they stand still (a still skeleton would need its own revision counter); the layer is not shared between lights because only one sun has a map.

## 7. Effort and gain on a strong and a weak card

| | Strong card (RTX 5090, 32 GB) | Weak card (iGPU, shared memory) |
| --- | --- | --- |
| Pool | 4096 pages, 256 MB (32 bit), under 1 % of VRAM | 512 to 1024 pages, 16 to 32 MB (16 bit) |
| Sharpness | about one texel per pixel at 4K | about one texel per pixel at 720p to 1080p, coarser level when full |
| Cost | page passes: CPU bound (list build per page) until stage 5 and the merge step; GPU cost is smaller than 7 clip levels | the page budget per frame keeps it at a few passes; the 4-cascade look stays as the Low level |
| Gain | sharper, and a quarter to a tenth of the memory of equal-sharpness cascades | same sharpness as today's Medium at about the same memory, steady cost after warm-up |

Not measured yet: everything in the last table. Stage 4 measures the pages needed (lavapipe, counts and memory) and the PC measures GPU time (RTX 5090 and the AMD iGPU).
