# Ray tracing and path tracing (GodotN)

GodotN integrates NVIDIA's path tracer from
[NVIDIA-RTX/godot](https://github.com/NVIDIA-RTX/godot) (branch `nvidia-pt-dlss`, MIT)
on top of the current Godot master. Status: **work in progress**, built on Linux,
not yet verified on a GPU.

## Three levels of "off"

| Level | How | Effect |
|---|---|---|
| Build | `scons raytracing=no` | The path tracer renderer, its shaders and tests are not compiled. The plain Forward+ renderer is used. |
| Export | Project setting `rendering/raytracing/enabled` is false | Build profile detection (`--detect-build-profile`) marks the `raytracing` option unused, so slim export templates leave it out. |
| Runtime | `RenderingServer.set_raytracing_mode(...)` | Player switch, only active when the developer enabled the project setting and the GPU supports ray tracing pipelines and ray queries. |

`raytracing=yes` is the default for engine builds. The project setting defaults to **false**.

## Project settings

- `rendering/raytracing/enabled` (default false): developer master switch.
- `rendering/raytracing/allow_player_switch` (default true): hint for game UIs, query it with `RenderingServer.is_raytracing_player_switch_allowed()`.
- `rendering/raytracing/use_vulkan_when_enabled` (default true): ray tracing only exists in the Vulkan driver, while new Windows projects start with Direct3D 12. With this on and ray tracing enabled, the engine starts Vulkan instead of Direct3D 12 (a `--rendering-driver` on the command line is never changed; if Vulkan can't start, the normal fallback to Direct3D 12 applies and ray tracing is off). Turn it off to keep Direct3D 12 on purpose; a warning then says that ray tracing is off.
- `rendering/raytracing/default_mode` (Off, Ray Tracing (preview), Path Tracing; default Off). Turning `rendering/raytracing/enabled` on only offers ray tracing now (the player or the game switches it on). Until 2026-12 the default was Path Tracing; a project that relied on that has to set `default_mode` to Path Tracing itself.
- Per viewport: `Viewport.use_pathtracing` still applies. The `Environment.pathtracing_enabled` flag does not decide whether a view is traced (the project setting, the global mode and the viewport do). SDFGI is switched off only for a viewport that is really traced; with no ray tracing hardware, mode Off, or `use_pathtracing` off on that viewport, SDFGI keeps working.

## Player switch API

```gdscript
if RenderingServer.is_raytracing_available():
    RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_RAYTRACED)  # or _PATHTRACED / _OFF
```

- `RAYTRACING_MODE_OFF`: plain rasterization.
- `RAYTRACING_MODE_RAYTRACED` (**preview**): the path tracer with one sample per pixel and at most one bounce. This is not a real hybrid renderer, see stage 4 below.
- `RAYTRACING_MODE_PATHTRACED`: uses the sample and bounce counts of the `Environment`.


## AMD and Intel GPUs

The path tracer uses Vulkan KHR ray tracing pipelines and works on any GPU that exposes them.
The only NVIDIA-specific part is the denoiser (DLSS Ray Reconstruction). On other GPUs it is
unavailable, so the image is noisier. NVIDIA announced a vendor-neutral denoiser without a date.

## DLSS / Streamline runtime files

Streamline support (`use_streamline`, default on) is only active on Windows. The Streamline
headers are in `thirdparty/streamline` (MIT). The runtime DLLs (`sl.interposer.dll`, DLSS models)
are **not** in this repository: they come from NVIDIA under NVIDIA's license. Download the SDK
from NVIDIA and run:

```
python tools/godot-noa/fetch_streamline_runtime.py --zip Streamline-SDK.zip --dest bin
```

Without the DLLs the engine runs normally, DLSS is simply unavailable.

## Stage 4 (planned): hybrid ray tracing for weaker GPUs

Goal: the normal rasterizer plus ray-traced shadows, reflections and optionally ambient occlusion,
vendor-neutral on `VK_KHR_ray_query` so it also runs on AMD and Intel. Not started. Starts only after
the path tracer is verified on a GPU.

What exists already in the fork: Vulkan ray query feature detection (`SUPPORTS_RAY_QUERY`), BLAS/TLAS
creation and updates (`mesh_storage`, `RenderingDevice`), ray-queried shadows for volumetric fog and
lights (`raytracing_shadow_query_inc.glsl`, `volumetric_fog_ray_query_inc.glsl`).

Touch points and rough size:

| Part | Files | Size |
|---|---|---|
| Acceleration structure for the raster path (TLAS per frame without the full path tracer state) | `render_forward_clustered.cpp`, `mesh_storage.cpp`, reuse of `render_raytracing` BLAS code | medium, 800 to 1500 lines |
| Ray-traced shadows in the forward pass (replace shadow map lookup per light) | `scene_forward_clustered.glsl`, light UBO flags in `light_storage.cpp`, new include based on `raytracing_shadow_query_inc.glsl` | small to medium, 300 to 600 lines |
| Ray-traced reflections (compute pass after depth/normal, blended into SSR slot) | new effect in `renderer_rd/effects`, new shader, hook next to SSR in `render_forward_clustered.cpp` | medium, 800 to 1200 lines plus a denoise step |
| Optional ray-traced AO | new compute shader next to SSAO | small, 300 lines |
| Settings and mode wiring | `RAYTRACING_MODE_HYBRID`, environment properties, project settings, build option stays `raytracing` | small |

Open questions: how much of the path tracer's material evaluation (closest-hit shading for
reflections) can be reused with ray queries only, and a vendor-neutral denoiser for reflections.
Effort: several days of focused work plus GPU testing on AMD and NVIDIA.

## Build without ray tracing (`raytracing=no`)

With `scons raytracing=no`, `RenderForwardClusteredPT`, `SceneShaderRaytracing`, `RenderRaytracing` and all ray tracing shaders are missing from the binary (checked with `nm`: 0 symbols). The ClassDB properties `Environment.pathtracing_*`, `Viewport.use_pathtracing`, `Light3D.shadow_renderers` and `VisualInstance3D.rt_blas_update` are then not registered.

Deliberately left in the binary (small, for scene/API compatibility): the `RenderingServer` API (`set_raytracing_mode` etc., which then reports `is_raytracing_available() == false`), the BLAS hooks and buffer flags in the mesh storage, and the C++ members of `Environment`, `Viewport` and `Light3D`. Scenes that stored these properties still load; the values are ignored.

## Denoiser

Without denoising, ray tracing and path tracing show grain. There are two denoisers:

- **DLSS Ray Reconstruction**: only with NVIDIA, Windows, Streamline, and when viewport scaling is set to DLSS.
- **Built-in denoiser** (`Environment.pathtracing_denoiser`: "Built-in", and the fallback for "DLSS Ray Reconstruction" when DLSS is not active): runs on every GPU with Vulkan ray tracing, so also on AMD and under Linux. Temporal accumulation with reprojection (velocity, depth and normal reject wrong history), then four À-trous passes guided by depth, normal and luminance variance. The lighting without albedo is filtered (colour divided by the albedo guides), so textures stay sharp. Mirrors are not filtered spatially. A change that the geometry does not explain (a shadow moves, a light switches) shortens the history. Sky and pixels without a normal pass through unchanged. A mode change or a viewport that skips a frame discards the history. One view only (no multiview).
- `None` turns both off and leaves the noise.

Quality: `rendering/pathtracing/denoiser_quality` (Low, Medium = default, High). Low does 2 À-trous passes with 3x3 (16 samples per pixel), Medium 3 with 3x3 (24), High 4 with 5x5 (96). On an RTX 3080 the denoiser cost about 2.2 ms at 1152x648 before this setting. Measured on lavapipe: floor noise 0.0037 (Low), 0.0031 (Medium), 0.0030 (High), so hardly any difference in simple scenes; High helps with fine detail.

Stable history: `rendering/pathtracing/denoiser_stable_history` (default off, new projects on). Without it, the long history is clamped to mean ± 3 sigma of the 3x3 neighbours of the current frame; where light arrives rarely (moss in forest shade at one sample per pixel), all nine neighbours are black, the bound is zero and the accumulated light is lost (measured: 16 % of the correct brightness at 1 spp). With the setting, the denoiser keeps a second, short history (about 6 frames) and clamps the long one to its 5x5 neighbourhood. The picture becomes brighter there (correctly), so it is off for existing projects. Cost: two RGBA16F textures (16 bytes per pixel, about 33 MB at 1080p) and 25 additional texture lookups in the temporal pass, only when the history is long enough. Measured on the RTX 5090 (share of the brightness of long accumulation without a denoiser, setting off / on): 1 spp 16.3 % / 94.3 %, 4 spp 39.2 % / 99.1 %, 16 spp 90.5 % / 99.5 %. Switched-off light is below 10 % after 31 frames (off) or 15 frames (on). Whole frame at 1 spp: 1080p 0.88 to 0.99 ms, 4K 3.66 to 4.01 ms; memory +34 MB and +128 MB. Motion: the shadow tail behind a sphere is somewhat longer and softer; there is no ghost image of the object. With the setting off, the picture is the same as before. Check scripts: `raytracing_denoise_dark_check.gd` (brightness against long accumulation at 1, 4, 16 spp) and `raytracing_denoise_fade_check.gd` (how fast switched-off light disappears).

With `raytracing=no` the denoiser is not in the binary. Cost: six compute passes at render resolution and about 60 bytes per pixel of textures (about 125 MB at 1080p).

Measurement (lavapipe, 640x360, one sample per pixel): floor noise (standard deviation) 0.028 without and 0.003 with the denoiser, mean brightness 0.736 against 0.733. Scripts: `tools/godot-noa/raytracing_diag.gd` (`DENOISER=0|1|2`) and `tools/godot-noa/raytracing_denoise_motion.gd` (moving sphere and camera, pictures to check for trailing).

## Brightness in all modes

`tools/godot-noa/raytracing_greycard.gd` measures a grey card in Off, Ray Tracing and Path Tracing. Direct sunlight on a plain surface is the same in all three modes. Meshes without a material now use the same default material in the path tracer as the rasterizer (albedo 0.6, roughness 0.8, metallic 0.2). Sky light in the path tracer is about 3 to 7 % above the rasterizer (a different ambient approximation).

## Closing the game while shaders compile

A ray tracing shader compile is one driver call that cannot be interrupted and can take minutes on a cold cache. Closing the game during it used to leave a dead window until it ended (5 min 22 s measured). `rendering/pathtracing/shutdown_wait_seconds` (default 0 = wait, as before) limits that wait in games: after the given seconds the process ends with its real exit code. The wait sits in `RenderingServer::finish()`, after the scene tree is freed, so exit notifications, saves, `user://` files and project settings are done; skipped are freeing the other servers, the rendering device (its pipeline cache is not written that time) and the worker pool. Never applied in the editor.

## Progress of the shader compile

`RenderingServer.get_raytracing_pending_shader_count()` returns how many hit shaders are known but not yet part of the live pipeline (0 when nothing is waiting or ray tracing is not in use). With `get_rendering_not_ready_reasons()` it lets a game show "n shaders left" instead of a white village during the first start with an empty cache. Take the largest value seen as the total of a progress bar.

`rendering/raytracing/switch_when_ready` (default off, so existing projects keep their behaviour): a view that should path trace keeps drawing normally until the hit shaders of the scene are compiled, then switches (after three calm frames in a row). While waiting, the acceleration structures of the scene are built through a scene request, which is what starts the shader compiles; the pipeline variant is the one the real frame will use. Off, the view switches at once and surfaces whose shader is still compiling are drawn with a stand-in (white when it cannot find a colour). A shader that appears after the switch is still handled by the stand-in. Closing the game aborts a compile between hit shaders; see `rendering/pathtracing/shutdown_wait_seconds` for the one long driver call at the end.

Shader disk cache: the base stages and every custom hit group are cached in `user://shader_cache/RaytracingShaders/<build and device>/` (SPIR-V keyed by the fully expanded source, driver binary keyed by the SPIR-V and the device cache uuid), so a second start skips glslang and the driver shader compile. It follows `rendering/shader_compiler/shader_cache/enabled`. Entries have a size and checksum; a missing, truncated or damaged file is ignored and rebuilt, files are written under a temporary name and renamed, folders of other engine builds or drivers are removed and the newest 2000 entries are kept. The Vulkan pipeline cache (which holds the expensive ray tracing pipeline compile of the driver) is saved on a worker thread right after each ray tracing pipeline is built, not only at a clean exit. Check: run `tools/godot-noa/raytracing_shader_cache_check.gd` twice with `rendering/pathtracing/debug/log_custom_materials=true`, once after deleting `user://shader_cache`.

## Async shader compilation

`rendering/pathtracing/async_shader_compilation` is `true` by default: new materials cause no stutter. While the hit-group shader of a material is still compiling, the surface is traced with the default hit group and the material's default parameters (albedo, metallic, roughness), without alpha test and without custom shader code, and then switches to the real shader without a gap. Measured (lavapipe): both objects of the diag scene are in the TLAS from frame 2; after 5 frames the real hit group is live. `RenderingServer.get_rendering_not_ready_reasons()` reports `PENDING_SURFACES` as long as stand-ins are still in use (useful for loading screens). With `false`, compilation is synchronous (a stutter on first appearance, but never a stand-in picture).

## Test scripts

```
xvfb-run -a godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> \
  -s tools/godot-noa/raytracing_diag.gd      # counters + screenshot (TRACE=1: per frame)
  -s tools/godot-noa/raytracing_modes_scene.gd  # Off / Ray Tracing / Path Tracing compared
```

## StandardMaterial3D features under path tracing

`BaseMaterial3D` hands its feature switches to the path tracer through the `rt_base_material_state` parameter
(triplanar, UV2 emission, AO, ORM, fades, back lighting, subsurface scattering, transmittance). The earlier port
never set that parameter, so those switches were always off in the path tracer; it is set again in
`BaseMaterial3D::_update_shader`.

- Back lighting: the backlight colour leaks light past the terminator, like the rasterizer (the backlight texture is not used).
- Transmittance: same model as the rasterizer's `SSS()`: a Gaussian of the distance the light travels inside the object (`exp(-(8.25 * t / depth)^2)`, or the multi-Gaussian skin profile in skin mode), times `clamp(boost - NdotL, 0, 1) / pi`, tinted with the transmittance colour and albedo. The rasterizer reads the distance from the shadow map; the path tracer traces a ray from the surface along the light direction and takes the distance to where it leaves the object (`lights_translucent_thickness()`), then casts the shadow ray from that exit point. Thick parts (a head seen from the shadow side) get nothing, thin parts (ears, nose edge, leaves) glow. It costs one extra ray per light sample, only on surfaces with transmittance and only where `NdotL < boost`. Earlier versions folded transmittance into the backlight, which added a flat glow everywhere and turned skin orange.
- Subsurface scattering: the rasterizer blurs diffuse light on screen; the path tracer replaces part of the diffuse term (up to 80 %, `0.5 * strength`) by an energy-neutral wrapped version of it on the smooth vertex normal (wrap 0.7 / 0.35 / 0.2 for r / g / b in skin mode, 0.4 otherwise). Light reaches past the terminator and pore-scale normal-map shading is softened, as after the blur, but the surface does not get brighter and no coloured pattern follows the normal map (an earlier version added an albedo-tinted glow from the shading normal, which showed pink patches in the detail-normal tiles and made skin about 7 % brighter). Exact blur radii are not reproduced.
- Rim (`rim`, `rim_tint`): added to the diffuse light of every light like the rasterizer; the rim texture (`texture_rim`) is not used.

Test: lavapipe sphere lit from behind, mean colour of the dark side: none 0.7/0.5/0.4, backlight 10.8/3.3/1.6, SSS 9.0/3.3/1.9, skin 9.0/2.1/0.9, transmittance 13.0/3.0/1.7 (8 bit).

## Light selection (resampled importance sampling)

Next event estimation picks one light per hit. It no longer picks uniformly: `lights_select` estimates each
candidate's irradiance at the hit (luminance, inverse-square distance, range window, spot cone, cull mask) and picks
proportionally (RIS, Talbot et al. 2005, written from the paper, vendor-neutral). Up to `RT_LIGHT_RESERVOIR_SIZE` (16)
lights are all visited, more lights are sampled with 16 uniform candidates. Lights that cannot reach the point cost no
shadow ray. This is the first stage towards ReSTIR DI (reuse of the choice over frames and neighbours).

Test (lavapipe, 64 coloured omni lights without shadows, 1 sample per pixel, no denoiser): error against the
rasterizer 0.0932 (uniform) -> 0.0598 (weighted), mean 0.2066 -> 0.2291 (raster 0.2396). Graycard and sun-only
scenes are unchanged.

## Light reuse over time (ReSTIR DI, stage 2)

`rendering/pathtracing/light_reuse` (default on, path tracing only) keeps one light reservoir per pixel for the primary hit. Each frame the pixel combines its fresh candidates from the selection above with the reservoir of the reprojected pixel of the last frame. History is rejected when depth differs by more than 10 %, the normal differs, or the light is gone. Reservoirs are combined as in Bitterli et al. 2020 (written from the paper, no RTXDI code), and the history count is capped at 5x the fresh sample count. Lights are matched across frames by a stable 18-bit id (`RT_LightData::id`), because the light buffer is sorted by camera distance and indices move. Bounce hits do not use it yet.

`rendering/pathtracing/light_reuse_spatial` (default off) also reads two random neighbours (radius 8 px). It is the faster variant for real time but biased: neighbours see different lights and no MIS weights are applied, so the picture is about 5 % darker on average, and it does not lower the noise in our test. Leave it off for accumulated pictures and screenshots.

Measured on Lavapipe (64 omni lights, 48 frames, denoiser off, static camera), mean linear brightness against the setting off (0.04146): temporal only 0.04173 (+0.6 %, within noise of the reuse), temporal + spatial 0.03945 (-4.8 %). Temporal std per pixel: 0.0521 off, 0.0265 temporal, 0.0276 temporal + spatial.

## Light limit

The path tracer uploads at most `RT_LIGHTS_MAX` = 1024 lights (nearest and brightest first, 64 KiB of buffer). It used to be 64: a scene with more lights lost the rest, so at 100 lights the picture was 27 % too dark and at 500 lights 88 %. The selection still visits at most 16 lights per hit (see above), so more lights cost mostly memory, not time. Lights past the limit are still dropped; use the Light Budget or merge lights for bigger scenes.

With 500 lights and one sample per pixel the picture still ends up about 6 % darker than the rasterizer (measured on the PC, 1024 limit). The selection is unbiased (16 uniform candidates, weight sum scaled by count / 16, a zero-weight set gives zero), and all 500 lights are uploaded, so the likely cause is clipping: a pixel that gets one bright light with a small selection probability exceeds 1.0 and is clamped on display, which lowers the mean of a noisy picture. Check: the same scene with every light at half energy should come closer to 1.0. This is not a systematic loss of light.

## Radiance cache (work in progress)

Plan: a world-space hash grid that stores the light arriving at a cell, so a path that has bounced a few times can read the cache instead of tracing on. It is built in steps, each behind a setting that is off by default, each tested on the PC before the next.

- Step 1 (this one): `rendering/pathtracing/radiance_cache/enabled` allocates a buffer of 2^20 cells of 16 bytes (binding 44, 16 MiB) and compiles the grid helpers (`rt_rc_cell`, `rt_rc_hash`, `rt_rc_index` in `raytracing_common_inc.glsl`, cell size 0.5 m). `radiance_cache/debug_cells` paints every primary hit with a colour taken from its cell hash, so the cells can be seen: flat squares of 0.5 m, no flicker when the camera moves, same colour for the same cell. Nothing is inserted or read yet; lighting is unchanged except for the debug colour.
- Step 2: every shaded path vertex adds its lit result (the light it sends back, direct light and emission, clamped to 8 per sample) to the cell of its position. There are two buffers of 2^19 cells x 32 bytes (bindings 44 and 45, 32 MiB together): a frame adds to the buffer of its parity, which is cleared at the start of the frame, and reads the other one, so a read always sees the complete previous frame and nothing races. A cell holds a key (to tell hash collisions apart; a cell taken by another key is skipped), a sample count and an RGB sum in fixed point. `radiance_cache/debug_radiance` shows the cell average of the last frame at the first hit instead of the normal shading (dark magenta = empty cell), so the picture should look like a blocky, slightly delayed copy of the normal one; moving objects lag one frame. Nothing reads the cache for lighting yet.
- Step 3: read the cache after the second bounce. Step 4: temporal blend over frames, cell size by distance from the camera, better collision handling.

The cache files a surface point under its position pushed a tenth of a cell (5 cm) out along the geometric normal (`rt_rc_pos`). Without it, a floor at y = 0 lies exactly on a cell boundary and rounding errors put its points into one of two cells from one query to the next, which left every second cell of the floor empty in the first test of step 2.

## Ray tracing (preview) samples and alpha-prepass materials

`rendering/raytracing/preview/samples_per_pixel` (1 to 8, default 1) sets the rays per pixel and frame in the Ray Tracing (preview) mode; indoor scenes with small windows are noisy at 1.

A material with `render_mode depth_prepass_alpha` and `ALPHA` counts as transparent for rays (it goes through the costlier glass-like path), as it does in the alpha pass of the rasterizer. For grass, hair and similar cut-out surfaces that should be cheap, set `rt_force_opaque` (the surface is then traced as opaque, not through the transparent-layer path).

## Ray tracing (preview) mode cost

Ray tracing (preview) uses one sample per pixel and at most `rendering/raytracing/preview/max_bounces` bounces (0 to 4, default 1, as before). With 0 the mode only traces shadows from the lights plus the cheap sky ambient of the direct-only path: no bounced light and no reflections, one or two rays per pixel, the cheapest setting. With 1 it also follows one diffuse or specular bounce. A reflections-only preview (a ray only for glossy surfaces, no diffuse bounce) needs a shader change and a GPU to test; it is not in yet.

## Light through thin objects

A surface with backlight, subsurface scattering or transmittance lit from behind used to shadow itself: the shadow ray hit the object's own back face. Now the ray starts `RT_TRANSLUCENT_THICKNESS` (5 cm, `raytracing_lights_inc.glsl`) inside the object, so parts thinner than that (leaves, ears, wax candles, a 2 cm plate) let the light through and thicker ones still block it. The raster has the same effect only for transmittance (thickness from the shadow map); with sun shadows its backlight and plain subsurface give 0 on a plate, the path tracer is brighter there on purpose.

## Light through leaves and more matte bounces

Two project settings, both for the path tracer:

- `rendering/pathtracing/max_diffuse_bounces` (1 to 7, default 2): how many matte bounces a path may take. The environment's max bounces only ever limited mirror-like bounces. Forests and interiors get most of their light over more than two matte surfaces; raise it to 4 or more there (costs time).
- `rendering/pathtracing/diffuse_transmission` (default off, so existing projects keep their look): indirect light (sky, bounced light) passes through surfaces that have `BACKLIGHT` or a transmittance, tinted by their albedo. Without it only direct lights shine through a leaf (see "Light through thin objects"); the sky and the light bouncing around never reach the underside, so crowns are dark inside and the ground below is too dark. With it, a path that hits a backlit leaf leaves on the far side with probability about `T / (T + R)` (T from backlight or transmittance, R from diffuse and specular) and carries the albedo, so light under a green leaf is green. Grass, cloth and paper work the same. Skin keeps its own subsurface model and is excluded.

Check: `tools/godot-noa/raytracing_leaf_check.gd` (leaf plane under a sky, brightness below it with transmission off, on, and with 2 or 4 diffuse bounces).

## `CUSTOM0` to `CUSTOM3` vertex streams

A custom shader that reads `CUSTOM0` to `CUSTOM3` gets the interpolated vertex stream of the hit triangle, in every stream format (RGBA8 unorm/snorm, half, float). A stream the mesh does not have reads as zero. The fetch is compiled in only for the streams the shader reads, so shaders that do not use them pay nothing. Each mesh surface costs 8 more bytes in the geometry table. Previously these built-ins were always zero for rays. Check: `tools/godot-noa/raytracing_custom_attrib_check.gd`.

## `MODEL_MATRIX` and `INSTANCE_CUSTOM` of MultiMesh instances

MultiMeshes up to `rendering/pathtracing/multimesh_merged_blas_max_triangles` are traced as one merged geometry with the placement of every instance baked in, so the traced instance is the MultiMesh node. As in the rasterizer, `vertex()` of a custom shader sees the matrix of the instance (node matrix times instance transform) in `MODEL_MATRIX`, and `VERTEX` and the normals are in the mesh's own space; `fragment()` sees the node matrix, like the rasterizer. The instance transform is bound only for materials whose shader reads `MODEL_MATRIX`; every other MultiMesh keeps the record layout it had (no extra stride, no extra reads). Bigger MultiMeshes are traced as one instance per MultiMesh instance and need nothing. For billboard MultiMeshes the matrix is the transform stored in the MultiMesh, before the billboard rotation. `INSTANCE_CUSTOM` and the instance colour are per instance. Check: `tools/godot-noa/raytracing_multimesh_matrix_check.gd`.

## Screen and depth textures

A shader that reads `hint_screen_texture`, `hint_depth_texture` or `hint_normal_roughness_texture` gets a placeholder under ray tracing; a warning names the shader and the uniform when it is translated. Water that computes its depth from the depth texture becomes invisible, and surfaces in the transparent path do not reflect anything yet. Until the depth behind a surface can come from a ray cast backwards, give such shaders a ray tracing path with `#if defined(RT)` (a fixed depth or a colour from the albedo).

## Derivatives in custom shaders (`dFdx`, `dFdy`, `fwidth`)

A shader that calls `dFdx`, `dFdy` (or the Coarse/Fine forms) or `fwidth` on anything else gets a warning naming the shader when it is translated for ray tracing. A hit shader that fails to compile names the Godot shader in the "Dumped failed shader" warning.

Path tracing runs spatial shaders as closest-hit shaders, where screen-space derivatives do not exist
(there are no pixel quads). The shader compiler therefore redirects them:

- `dFdx`, `dFdy` and their `Coarse`/`Fine` variants, with `VERTEX`, `UV` or `UV2` as the argument, are
  rebuilt from the pixel footprint of the ray on the hit triangle (a ray differential). `fwidth` of
  those three is `abs(dFdx) + abs(dFdy)`. Shaders that build a tangent frame from derivatives (for
  example the EyeMaterial) work this way.
- Any other argument (a swizzle such as `UV.x`, a varying, a computed value) gets a tiny constant
  (1e-6), the same as `fwidth` did before. Divisions stay finite, but the result carries no information.

Limits:

- The footprint comes from the camera projection and the hit distance. It is exact for primary rays
  and an approximation for bounced rays, because the ray cone is not tracked after a bounce.
- An orthographic camera uses the perspective formula.
- If `vertex()` changes `VERTEX` or `UV`, the derivatives still follow the unmodified triangle.
- The values are per hit, not per pixel quad: there is no 2x2 quantization, so `Coarse` and `Fine`
  are the same.

## Clear coat

`clearcoat` and `clearcoat_roughness` of BaseMaterial3D (and `CLEARCOAT` / `CLEARCOAT_ROUGHNESS` in custom shaders) are rendered like the rasterizer does: a second near-mirror GGX layer on the geometric normal (the coat ignores the normal map) with Kelemen visibility and an IOR 1.5 Fresnel, the base specular scaled by `1 - Fr`, and the base F0 recomputed for the coat interface. Direct light adds the coat lobe next to the base lobe. For bounces, each path picks the coat with probability equal to its Fresnel weight (the weights cancel, so the throughput is unchanged) and follows the mirror direction around the geometric normal; otherwise it continues with the base layer. Not covered: the coat's own tint or thickness (BaseMaterial3D has none), and area-light projections.

## Maps and features under path tracing

Read from the code; `tools/godot-noa/raytracing_map_check.gd` renders one sphere per row in raster and path tracing and prints OK or DIFFERENT, so the rows marked "unverified" get decided on the PC. "Works" = same inputs, same model as the rasterizer (global illumination makes small differences normal).

| Map or feature | Path tracing | Notes |
|---|---|---|
| Albedo colour and texture | Works | Alpha too. |
| Normal map and strength | Works | `normal_scale`. |
| Roughness / metallic textures and channel | Works | Channel selection honoured. |
| ORM texture | Works | |
| Ambient occlusion map | Works | `ao_light_affect` is unverified. Expect the path traced result to be brighter than the raster one (map check ratio about 1.6): the rasterizer darkens its ambient with the AO map, while the path tracer already gets real occlusion from the scene, so the map has a weaker effect there. Measured, not yet tuned. |
| Emission colour, texture, add/mix, on UV2 | Works | |
| UV1/UV2 scale and offset, triplanar (local/world) | Works | |
| Heightmap / parallax | Works (PR in review) | Simple and deep parallax; not with UV1 triplanar, like raster. |
| Detail layers (albedo, normal, mask) | Works (PR in review) | Blend modes, UV1/UV2, whiteout setting. |
| Rim | Works (PR in review) | Strength and tint; the rim texture is not used. Lights behind the surface are shaded when rim is on. |
| Clear coat | Works (PR 548) | Coat lobe and mirror bounce. |
| Anisotropy / flow map | Direct light | Anisotropic GGX (same terms as raster) for light highlights, flow map rotates the lobe; custom shaders' `ANISOTROPY`/`ANISOTROPY_FLOW` too. Bounce and sky reflections stay isotropic. |
| Backlight | Works | Backlight texture unused. |
| Subsurface scattering | Differs | Energy-neutral wrap of the diffuse term on the smooth normal instead of the screen-space blur. |
| Transmittance | Works | Ray-traced thickness. |
| Refraction | Glass | Real refraction instead of the screen-space trick (see "Glass"); smooth glass only, no absorption by thickness yet. |
| Alpha scissor | Works | Any-hit test with the material's own threshold. |
| Alpha hash | Works | BaseMaterial3D and custom shaders (`ALPHA_HASH_SCALE`): random coverage per pixel and frame (a pixel stays with probability alpha), averaged by the denoiser; the rasterizer's world-space dither pattern is not reproduced. |
| Alpha blend | Works | Layers are peeled. |
| Vertex colour as albedo | Works | Through a custom hit group (compiles in the background). |
| Unshaded, toon/Burley diffuse, toon specular | Works | Shading mode flags. |
| Proximity and distance fade | Works | |
| Custom ShaderMaterial | Works | Custom hit groups, derivatives supported; screen/depth-texture shaders differ. |
| SkinMaterial / EyeMaterial / HairMaterial | Works | Look-alike while the hit group compiles (see above). |

## Using the scene BVH from other passes (light baking, probes)

Everything below is what the path tracer itself does; another pass (a compute or ray-generation shader of the light baker, probe updates for BBLight) can do the same without new C++ for the scene side.

- **The acceleration structure.** `RTViewportState` holds the top-level structure (`tlas`) and, for transparent camera-lane instances, `tlas_transparent`. In the path tracer's shaders they are `set = 0, binding = 1` and `binding = 31` (`accelerationStructureEXT`). Instance masks (`RT_MASK_*`) pick what a ray may hit: camera-visible opaque, transparent, shadow casters.
- **Tracing.** `rayQueryEXT` works from any stage that has the structure bound, so a compute pass can trace without a pipeline of its own. `raytracing_shadow_query_inc.glsl` is the smallest working example (any-hit style alpha handling inside a ray query loop, `ray_query_shadow_transmittance()`).
- **Which surface was hit.** A TLAS instance's custom index is its first per-geometry entry; the entry for a hit is `RT_RQ_GEOMETRY_IDX(rq, committed)` (ray query) or `RT_HIT_GEOMETRY_IDX` (hit shaders), plus the primitive index and barycentrics from the query. With these:
  - `geometries[idx]` (`GeometryData`) gives the vertex and index buffers; `get_triangle_indices_ex()`, `fetch_uv()`, `fetch_uv2()`, `fetch_color()`, `fetch_tbn()` (normal, tangent, binormal) and `fetch_vertex_attributes()` in `raytracing_hit_inc.glsl` interpolate them at the hit.
  - `rt_entry_material(idx)` (`raytracing_entry_material_inc.glsl`) gives the `MaterialData` entry: albedo colour and texture, normal map, roughness, metallic, AO, emission, UV transform, flags, transmittance, clear coat, detail and heightmap. `material_uv_from_world()` plus `material_uv_sample()` sample its textures; `bindless_textures[]` is `set = 1, binding = 0`.
  - Shading a hit like the path tracer: build a `MaterialResult` (`raytracing_material_eval_inc.glsl`), turn it into `MaterialProperties` (`material_properties_from_result()`), then `lights_evaluate_*` in `raytracing_lights_inc.glsl` for direct light and `evalCombinedBRDFSeparate()` in `brdf_inc.glsl`. The fixed hit path of `scene_raytracing_raygen.glsl` ("HG0: StandardMaterial3D evaluation") is the reference. Materials with custom shaders or vertex colour only shade correctly inside their own hit group; a baker that does not need them can use the table entry (albedo, emission, roughness), which is also what the default hit group shows while custom shaders compile.
- **Rules of thumb.** Offset secondary rays along the geometric normal (`offset_normal`) and use a cutoff for the minimum distance; the instance mask decides whether the sky or only geometry is hit; alpha-tested geometry needs the any-hit style loop from `ray_query_shadow_transmittance()`, otherwise leaves and fences are solid.
- **From C++.** Build and update go through `RenderRaytracing::build_tlas`; a pass that runs in the same frame uses the viewport state's `tlas` RID in its uniform set. Whether the structure exists is `RenderingServer` raytracing availability, off when `rendering/raytracing/enabled` is false or the build uses `raytracing=no`, so a baker needs its own fallback.


## Glass (BaseMaterial3D refraction)

A BaseMaterial3D with `refraction` on is traced as glass instead of imitating the rasterizer's screen-space trick:

- The surface is an ordinary (opaque lane) surface with a smooth dielectric continuation: at each hit the path reflects with
  the Fresnel probability, otherwise it refracts into the surface (`refract` with the index of refraction, total internal
  reflection reflects) and the ray origin moves to the other side. Glass has no diffuse; it keeps the specular highlight of
  lights. The albedo tints the light that enters the glass (once per entry, so a closed sphere is tinted once, a thin shell once
  per pass).
- The index of refraction follows the refraction value: 1.0 (clear) at 0 up to 1.6 at |refraction| of 0.1 or more.
- Costs path length: a solid sphere needs two bounces to look through it, so use at least 3 bounces (the default). With
  max bounces 0 glass shows only its reflection.
- Not done yet: absorption by thickness (Beer's law), rough glass (the roughness value is ignored, glass is smooth), glass in
  the transparent lane, denoiser guides from behind the glass (the first glass surface owns them), shadows (glass casts a full
  shadow, like the raster material).
- Custom shaders are not glass; they keep using alpha blending.

## Strand hair (`render_mode rt_strand_hair`)

Custom hit groups ignore `light()`, so a shader whose look comes from its own light function (StrandHairMaterial) would be plain diffuse under path tracing. A spatial shader that declares `render_mode rt_strand_hair;` (ignored by the rasterizers) opts in to a built-in version of that model for **direct light** (directional, omni, spot): Marschner-style R / TT / TRT lobes with Karis' closed-form azimuth terms plus a Kajiya-Kay body lifted by `scatter`. It takes its parameters from uniforms with fixed names, read at hit time; a missing one keeps the StrandHairMaterial default:

`primary_roughness` (0.3), `cuticle_tilt_degrees` (3), `primary_strength` (1), `transmission_strength` (1), `secondary_strength` (1), `diffuse_strength` (1), `scatter` (0.5), `shadow_leak` (0), `tip_at_v_one` (true).

Optional contrast inputs: `strand_variation` (0; scales the per-strand cuticle tilt jitter, the strand id is `UV.x`) and `occlusion_strength` (0) / `occlusion_power` (1.5), which turn the vertex colour alpha (baked occlusion, 1 = open) into a factor that scales every light term. Per-strand albedo variation and AO are written by the shader's own `fragment()` and need nothing here.

The strand direction is the direction in which `UV.y` grows on the hit triangle (root to tip when `tip_at_v_one`). The albedo is the `ALBEDO` of `fragment()`. A strand is lit from both sides, so light behind a ribbon is not cut off by the plane. `shadow_leak` mixes the shadow ray result with 1. Indirect light (bounces, ambient) is unchanged, like in the rasterizer, where `light()` only sees direct lights. Shaders without the render mode compile exactly as before: the lobe code is only added to hit groups that opt in.

Check: `tools/godot-noa/raytracing_hair_check.gd` renders ribbons (wide band lit from the front, behind and the side, rolled, 1 to 128 coincident see-through strands, shadow leak) in both renderers and prints the PT/raster ratio per row.

## Scene requests: a TLAS for other passes

`servers/rendering/rt_scene_request.h` lets any pass (BBLight probes, the light baker) ask the renderer for the scene acceleration structure while path tracing is off. Nothing is built unless somebody asked in the last 4 frames; a request that is not renewed expires. The whole interface is part of the path tracer units, so `raytracing=no` removes it (the virtuals on `RendererSceneRender` then answer false and requesters keep their own path).

```
renderer->rt_scene_request(owner_id, RTSceneRequest{ layer_mask, gi_only, needs_materials, max_dynamic_update_interval, viewport });  // every frame you want it
RTSceneInfo info; if (renderer->rt_scene_get_info(info)) { /* info.tlas, geometry_buffer, material_buffer, bindless_block */ }
```

- A request made in frame N is served in frame N (cull and build run in `_render_scene()` after the requester's own pass); `rt_scene_get_info()` returns the structure of the most recent build, so a pass running before the build in the same frame sees the previous frame's structure. Several requesters are merged: layer masks or-ed, `gi_only` only if all want it.
- `layer_mask` selects instances by their layer mask; `gi_only` drops instances whose GI mode is disabled (neither baked nor dynamic), so hair, particles with GI disabled and excluded meshes are not in the structure. Shadow-caster bits are not requested separately: a request-only scene has no shadow groups for the path tracer.
- `needs_materials` and `max_dynamic_update_interval` are accepted and ignored for now (always true and 1). The first means material tables and custom hit groups are still prepared, the second that every dynamic instance is refit every frame.
- With path tracing on, the path tracer's own structure is used, with its own culling; requests do not apply.
- Build cost is the same as the path tracer's build phases (capture draws and BLAS refits for dynamic instances, one TLAS rebuild).

Binding it: `RTSceneInfo` hands out resources, not sets, because a uniform set belongs to the shader it is created for. The volumetric fog's ray query shadows are the working example (`render_raytracing_fog_shadows.cpp`, `volumetric_fog_ray_query_inc.glsl`): set 1 = TLAS (binding 0), `GeometryData[]` (1), `MaterialData[]` (2), a linear repeat sampler (3) plus the pass's own uniform buffer (4), set 2 = `bindless_block->create_uniform_set(shader, 2)`. BBLight's integrate shader, which already uses set 1 for the sky, can take the same buffers at any other set index.

### Checking it without a requester

`rendering/pathtracing/debug/scene_request_test` (default off) makes the renderer a requester itself and traces a 32x32 grid of rays downward from 50 m above the camera against the structure. It prints `RT scene request test: N of 1024 rays hit, mean distance ...` every 120 frames. `tools/godot-noa/raytracing_scene_request_timing.gd` turns it on and off for 100 and 1000 skinned instances and prints the GPU and CPU time per frame of both, plus the difference.

## EyeMaterial

`EyeMaterial` is a plain `fragment()` shader, so path tracing runs it through a custom hit group like any other: iris colour and texture, sclera colour, texture, redness and `sclera_shade_texture`, the tangent frame from `dFdx(VERTEX)` / `dFdx(UV)` (rebuilt from the ray footprint), the iris parallax offset and the Snell version (`cornea_refraction_index`) from `VIEW`, the glossy cornea (`ROUGHNESS` 0.04, `SPECULAR` 0.55) and the lid shading through `AO` / `AO_LIGHT_AFFECT` (see "Baked AO") all come from that one function. `tools/godot-noa/raytracing_eye_check.gd` renders both modes and prints the PT/raster ratio of iris, sclera and the whole sphere per row.

Not done: the iris is a painted offset below the cornea surface, as in the rasterizer; the ray is not bent into the eye and no second surface is traced, so a reflection ray sees the same iris and the cornea has no real lens effect. The lid shade is a fake AO in the shader; with real eyelid geometry in the scene the lids also cast real shadows, so the corners are darkened twice (set `lid_shadow_strength` to 0 for path tracing, or lower it).

## Burley diffuse energy

`rendering/shading/burley_diffuse/energy_conserving` (the rasterizer's removal of the surplus of the Burley term, see `BURLEY_DIFFUSE.md`) applies to the path tracer's direct light too, with the same fit (`godotBurleyEnergyFactor()` in `brdf_inc.glsl`, parameter `RT_PARAM_BURLEY_ENERGY`). Without it rough Burley materials were about 5 % brighter in the path tracer than in the rasterizer. Indirect light is unchanged (the rasterizer's ambient light is Lambert).

Strand hair shadow rays that would leave the ribbon through its own plane (a light in the plane of the ribbon, the jitter of a soft light) are bent to lie just above it, so a ribbon does not shadow itself at grazing angles; light behind a strand is not touched.

## Area lights

`AreaLight3D` is a rectangular one-sided emitter (it shines towards its local -Z). Path tracing samples a point on the rectangle for every light sample and weights it with `cos(light) * area / d^2`, so the lit wall, the falloff with size and the penumbra follow the size of the light. Before, an area light was traced as a point light at its centre, which made a bigger light no dimmer and its shadows hard.

Energy follows the rasterizer: the colour is multiplied by pi like every light, divided by the area when `area_normalize_energy` is on (lights of every size send the same power), and with physical light units multiplied by 1/(2 pi). The rasterizer's LTC integral of that colour equals the emitter radiance used here (diffuse = albedo * colour * form factor). The range window is measured from the nearest point of the rectangle with the rasterizer's attenuation exponent, minus the inverse square that the solid angle already gives. Not done: `area_texture` (a textured emitter), the light has no visible surface in the picture (as in the rasterizer), and the specular term is the ordinary GGX at the sampled direction instead of the rasterizer's LTC fit. `tools/godot-noa/raytracing_area_light_check.gd` compares the wall in front of the light (raster, PT, analytic form factor) and the penumbra width for sizes 0.5 / 1.5 / 3 m.

## Baked AO (AO texture, `AO`, `AO_LIGHT_AFFECT`)

Path tracing finds occlusion from geometry, but an AO texture holds cavities and creases the mesh does not have (skin wrinkles, fabric folds), so it is applied like raster does, **once, at the hit the camera sees** (bounce hits do not apply theirs):

- ambient light (0 bounces: the ambient approximation; with bounces: the diffuse bounce weight) is multiplied by the AO value;
- direct light, diffuse and specular, is multiplied by `mix(1, ao, ao_light_affect)`.

Where the mesh already has the cavity that the texture also bakes, the surface darkens twice (traced occlusion plus texture); the same is true in raster with SSAO, and the texture's AO strength is the control. Specular occlusion and multi-bounce AO are not applied. Before this the AO texture only showed in debug views, so `raytracing_map_check.gd`'s `ao` row read about 1.6 times raster.

## `SUN_DIRECTION` and `SUN_SHADOW` (self-shadow of a height map)

These two spatial built-ins (see `PARALLAX.md`) exist in custom shaders of the ray and path tracer as `vec3(0.0)` and a write-only float: the tracer lights with real rays, so the sun self-shadow of a height map (`BaseMaterial3D.heightmap_self_shadow`) does nothing there.

## A TLAS for other passes without path tracing (BBLight probes, light baker)

Answers to the questions of the BBLight probe plan, read from the code (nothing here was measured; there is no GPU in the cloud).

1. **Is a TLAS built in the raster Forward+ path?** No. `RenderRaytracing::build_tlas()` has exactly one caller: `RenderForwardClusteredPT::_render_scene()` (`render_forward_clustered_pt.cpp`), and only on the branch where `pathtracing_is_used()` is true (a non-off raytracing mode, the viewport allows it, `SUPPORTS_RAYTRACING_PIPELINE`). With path tracing off the function calls `RenderForwardClustered::_render_scene()` and no TLAS, BLAS, geometry table or material table exists. `raytracing` (the `RenderRaytracing` object) itself is only created on the first view that uses path tracing (`_setup_rt()`), which also initialises the RT shader set.
2. **What a TLAS build costs.** Per view and frame: the capture draws of deformed surfaces (skinned meshes, blend shapes, MultiMesh and particle bakes) into the capture arena, a BLAS refit for every dynamic surface that changed, a full BLAS build for new or force-rebuilt ones, then one TLAS rebuild that scales with the instance count, plus the geometry and material table uploads. Static meshes cost a one-time BLAS build only. Dynamic and skinned instances are the cost driver: one capture draw and one refit per instance per frame, regardless of how far away they are. There is no per-distance update interval today; every instance of the view is refit every frame. A distance-based interval (distant dynamic instances refit every 2nd to 8th frame, with their last BLAS reused) is possible for a GI-only TLAS, because probe rays tolerate stale distant geometry; it would be a setting of the request (`max_dynamic_update_interval`), not of the path tracer. I have no numbers yet; the first PC run should record `build_tlas` time with 100 and 1000 skinned instances.
3. **A "contributes to GI" mask.** The TLAS instance mask is full: bit 0 camera visible (opaque lane), bit 1 camera visible transparent lane, bits 2 to 7 six shadow-caster groups (`RT_SHADOW_GROUPS_MASK`). A GI bit means giving up one shadow group, or filtering by `GeometryData::layers` (the instance's layer mask) inside the ray query loop. Recommendation: do not touch the mask for the first version. A GI request takes a `layer_mask` and the TLAS for that request contains only instances whose layer mask intersects it (the same test the camera lane uses with `camera_visible_layers`), plus a per-instance opt-out through `GeometryInstance3D.gi_mode == GI_MODE_DISABLED`. Hair, particles and excluded meshes then are not in that TLAS at all, which is cheaper than skipping them per ray. This needs the request to own its TLAS (below).
4. **Descriptor sets.** The path tracer's RT shaders declare their sets themselves; the shared includes only use binding numbers inside them (`tlas` binding 1 of set 0 with the rest of the per-view RT data, bindless textures at set 1 binding 0). A pass is free to put the same resources at other set indices as long as it binds the same uniform-set resources. Suggested layout for BBLight's integrate shader: set 0 and set 1 as they are today (probe data, sky), set 2 = RT scene set (TLAS, `geometries[]`, material table, `rt_params`), set 3 = bindless textures. The request API should hand out the two RIDs separately (`rt_scene_set`, `bindless_set`) instead of the path tracer's whole set 0, which has bindings a probe pass has no use for (denoiser images, ReSTIR buffers).

### Proposed request interface (general, for BBLight and the baker)

```
struct RTSceneRequest { uint32_t layer_mask; bool needs_materials; uint32_t max_dynamic_update_interval; };
RTSceneHandle RenderRaytracing::request_scene(const RTSceneRequest &);  // per frame, per requester, cheap
bool RenderRaytracing::scene_ready(RTSceneHandle, RTSceneInfo &r_info);  // tlas, rt_scene_set, bindless_set, frame index
```

Rules: nothing is built unless a requester asked this frame; a request that is not renewed expires after a few frames and frees its TLAS; with path tracing off the request runs the capture and build phases of `_render_scene()` only (phases 1 and 2 of the comment at the top of `render_forward_clustered_pt.cpp`) without the path tracer's pipelines; the whole interface is behind the `raytracing` build option, so `raytracing=no` removes it and requesters must fall back to their own path. The interface is the same for a baker: it asks once with `layer_mask` of the bake set and `needs_materials = true`, traces, and releases.

Status: this is the design, not code. The build phases are tangled with the path tracer's frame (they use its render list, motion state and uniform buffers), so the safe way is a small refactor that moves phases 1 and 2 into a function the raster path can call, which can only be verified on the PC (with path tracing off, the picture must not change and the cost with no requester must be 0).

## Look while a custom shader compiles

Custom hit groups (ShaderMaterial, the fork's SkinMaterial, EyeMaterial and HairMaterial) compile in the background. Until a group is ready its surfaces use the default hit group, which shades from the material table entry. For a custom shader that entry is filled from uniforms with common names: colour `albedo`, `albedo_color`, `base_color`, `color`; colour texture `texture_albedo`, `albedo_texture`, `base_texture`, `albedo_tex`; normal map `texture_normal`, `normal_texture`, `normal_tex`, `normal_map` with strength `normal_scale` or `normal_strength`; and `roughness`, `specular`. Other shaders show white until their group is ready.

`RenderingServer.get_rendering_not_ready_reasons()` reports `RENDERING_NOT_READY_RT_SHADER_COMPILATION` while any group or pipeline is compiling and `RENDERING_NOT_READY_RT_PENDING_SURFACES` while surfaces wait for their entry. Warm-up code, screenshot tools and benchmarks should wait until it returns 0 for several frames in a row. The Vulkan pipeline cache covers the hit group libraries and the linked pipeline, so a second start skips the driver compile; the GLSL to SPIR-V step is repeated on every start.
