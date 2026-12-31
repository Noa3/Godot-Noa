# Hybrid ray tracing (design)

Status 2026-12-31: reflections implemented (version 1, below), shadows not started.
Replaces the "Stage 4 (planned)" table in `RAYTRACING.md`, which listed the parts before the scene request existed.

## Goal

The normal Forward+ renderer with ray-traced reflections (also of things outside the picture) and ray-traced sun and
area shadows, without the path tracer's frame. Vendor-neutral: `VK_KHR_ray_query` only, no ray tracing pipeline, so it
runs on AMD and Intel too. Not a second renderer: a few compute passes inside `RenderForwardClustered`.

Rules that apply (Noa): optional; off for existing projects; not in the build with `raytracing=no`; the player can
switch it; an existing project keeps its look until the developer or the player turns it on.

## What is reused, what is new

| Need | Reused | New |
|---|---|---|
| Acceleration structure in the raster path | `RTSceneRequest` / `RTSceneInfo` (TLAS, geometry table, material table, bindless block). `_build_requested_scene()` runs **before** `RenderForwardClustered::_render_scene()`, so a pass inside the raster frame sees this frame's structure (moving objects do not lag a frame) | a requester that renews every frame while a hybrid effect is on, with `gi_only = false` (hair, particles must be reflected) |
| Tracing | `rayQueryEXT` helpers of `raytracing_shadow_query_inc.glsl` (alpha-tested hits), the fog pass `render_raytracing_fog_shadows.*` as the template for sets and uniform buffers | one compute shader per effect |
| Which surface was hit | `geometries[]`, `fetch_*()` in `raytracing_hit_inc.glsl`, `rt_entry_material()` and `material_uv_sample()` | none |
| Shading a hit | `material_properties_from_result()`, `lights_evaluate_*` (`raytracing_lights_inc.glsl`), `evalCombinedBRDFSeparate()` | a small hit shading include (direct light with shadow ray, emission, sky ambient), see below |
| Where the result goes | the SSR texture (`RB_SSR`, premultiplied rgb plus alpha) that `scene_forward_clustered.glsl` already blends into the indirect specular ("process ssr") | none: the forward shader stays as it is |
| Denoising | the structure of `pt_denoise.glsl` (reprojection with depth/normal rejection, variance guided filter) | a reflection variant: its own history textures and a short pass, no albedo demodulation needed |
| Fallback | SSR, then reflection probes (what happens today) | selection per pixel by the alpha of the result |

## Mode and switches

- `RenderingServer.RAYTRACING_MODE_HYBRID = 3` (appended, existing values keep their numbers). `set_raytracing_mode()`
  is still the player switch; `rendering/raytracing/default_mode` gets the same entry. `pathtracing_is_used()` today
  answers true for every mode but Off: it must exclude Hybrid (hybrid never takes the path tracer's frame).
- Project settings (all under `rendering/raytracing/hybrid/`, active only in mode Hybrid, so existing projects with
  default mode Off are untouched): `reflections` (default true), `shadows` (default true), `reflection_max_roughness`
  (0.5), `reflection_resolution` (Full, Half), `shadow_max_lights` (4).
- `Environment` keeps `ssr_enabled` meaning "screen space reflections wanted": in Hybrid mode the traced reflection
  replaces SSR for pixels it covers, and SSR stays the fallback. So a scene authored with SSR needs no change.
- Quality levels (`render_quality`): opt-in rule like `gi_ladder_from_level`: `rendering/quality/rt_reflections_from_level`
  and `rt_shadows_from_level`, both 0 (off, old behaviour) until a template chooses a level. The player's quality
  menu then switches the mode between Off and Hybrid. Not part of the first PR.
- Build: everything sits behind `#ifdef RAYTRACING_ENABLED` like the fog shadows; with `raytracing=no` nothing is
  compiled and the setting is ignored.

## Reflections (PR 1)

Placement: in `_pre_opaque_render()` where `_process_ssr()` runs now. It needs depth and `normal_roughness` (already
produced by the depth pre-pass that SSR forces), so `using_ssr` becomes `using_ssr || hybrid_reflections_active`.

Per pixel (compute, 8x8):
1. Early out: sky, roughness above `reflection_max_roughness` (SSR/probes handle those), or no normal.
2. Rebuild the world position from depth, view vector `V`, normal `N`. Direction: mirror for roughness below 0.05,
   else a GGX visible-normal sample (blue-noise indexed by pixel and frame). One ray per pixel (Half: per 2x2 block).
3. `rayQueryEXT` on the TLAS, instance mask camera-visible (opaque) plus transparent lane skipped in v1. Alpha-tested
   triangles use the loop from `ray_query_shadow_transmittance()`.
4. Hit: `fetch_*()` interpolation, entry material (albedo, roughness, metallic, emission, normal map). Shading =
   direct light of the sun and the nearest few positional lights with one shadow ray each (`lights_evaluate_*`),
   emission, and ambient from the sky (environment radiance octmap in the normal direction, scaled by the same
   ambient energy settings as the raster). Materials with custom shaders are shaded from their table entry (the
   documented limit of the scene request); it is exact for `StandardMaterial3D`/`BaseMaterial3D`.
5. Miss: environment radiance in the ray direction (`MAX_ROUGHNESS_LOD` lookup), so the sky and bright horizon appear
   in the reflection as the probe would show them.
6. Write premultiplied rgb and alpha (confidence: 1 on hit and miss, 0 where the pixel was skipped). SSR's roughness
   fade (0.6 to 0.7) in the forward shader still applies on top.

Denoise: temporal accumulation (reprojection by depth, rejection by normal and by hit distance difference so a
reflection that moves with a moving object does not smear), then one 5x5 bilateral pass whose radius grows with
roughness. Mirror pixels (roughness < 0.05) skip the filter. History is RGBA16F, two textures.

Cost target (RTX 5090, 1080p, Full resolution, one ray, medium scene): at most 0.6 ms for trace plus shade plus
denoise at 30 % of pixels reflective, plus the request's TLAS build, which is measured separately (open number:
`build_tlas` time with 100 and 1000 skinned instances, `rendering/pathtracing/debug/scene_request_test`). Half resolution
halves the trace part. Memory: two RGBA16F history textures (16 B/px, 33 MB at 1080p) only while the effect is on.

## Shadows, version 1

A screen-space visibility pass, not a replacement of the lighting loop. Settings (only active in mode Hybrid):
`rendering/raytracing/hybrid/shadows` (default on) and `rendering/raytracing/hybrid/shadow_max_lights` (1 to 4, default 4).

- **Which lights.** Every frame, before the shadow passes are built: directional lights with shadows first (by energy),
  then omni and spot lights by `energy * range^2 / (range^2 + camera_distance^2)`, up to the maximum. Area lights, lights
  without shadows and lights whose shadow opacity is 0 keep their shadow maps. `RenderForwardClusteredPT::_hybrid_shadows_select`.
- **Trace** (`hybrid_shadows.glsl`, MODE_TRACE). One ray per pixel and light from the rasterizer's depth and normal. The
  sun samples a cone of its angular distance, positional lights a disc of the light's radius (`light_size`), so the
  penumbra follows from the light's size without a blur setting. Transparent casters tint through the same stochastic
  test the sun shadow of the path tracer uses; the result per light is the mean of the colored transmittance. Pixels
  outside a positional light's range are not traced.
- **Filter** (MODE_RESOLVE). Bilateral 5x5 (depth plane and normal) and temporal accumulation with reprojection and a
  clamp to the 3x3 neighbourhood of the raw samples, so a moving shadow leaves no trail. Output: RGBA8 `shadow` in
  the render buffers' scope `rb_rt_hybrid`, one channel per light; memory 4 B/px plus the raw and two history textures (8 B/px each).
- **Shading.** `LightData::rt_shadow` and `DirectionalLightData::rt_shadow` (the former `pad`) hold 0 = shadow map or
  1..4 = channel + 1. The forward shader (`scene_forward_clustered.glsl`, `scene_forward_lights_inc.glsl`) then takes
  `rt_shadow_visibility(channel)` (texelFetch at the pixel, binding 42) instead of the cascades, the SDFGI far shadow
  and the contact shadow (directional) or the atlas lookup (omni, spot). The shadow-map transmittance of subsurface
  materials is skipped for those lights. The contract with the fine-shadows work (`SHADOW_DETAIL.md`): a ray-traced
  light replaces the shadow-map term, the contact term and the far term.
- **Raster pass skipped.** `RenderForwardClustered::_pre_opaque_render` leaves a light with a channel out of the
  shadow lists: no shadow map pass, no contact shadow pass. `light_instance_get_rt_shadow_channel(light_instance)`
  tells it (set in `_hybrid_shadows_select` at the start of `_pre_opaque_render`, valid until the end of the frame; it is
  per view and per frame because it depends on the mode and on this frame's acceleration structure, so it cannot be
  asked before a render call). With **volumetric fog** on, the passes are kept (the fog reads the shadow maps) and
  only the surface term comes from the rays.
- **Fallbacks.** No TLAS this frame, pass not ready, XR (two views) or a reflection probe render: every light has its shadow
  map as before, nothing is skipped. A frame where the pass reports failure drops the lights from the list for that frame.

Known limits of version 1: area lights are not traced; the visibility is one value per light, so coloured shadows of
stained glass lose their tint; sun and lights outside the first four stay on shadow maps; the light selection is per frame
and not per pixel, so a fifth light that matters in one corner has no ray-traced shadow there; fog shadows are separate.

## BBLight, path tracing and the rest

- BBLight's RT probes request the same scene: requests merge (layers or-ed, `gi_only` only if all want it, so the
  hybrid requester makes it false and BBLight probes see hair and particles too; documented, cheap).
- Path tracing on: the path tracer's own frame is used and the hybrid passes are off for that view.
- Reflection probes and SDFGI stay in the frame as the fallback layer.
- Fog: ray query fog shadows keep their own pass.

## Testing

- Shadows: `raytracing_hybrid_shadow_check.gd --light=sun|omni` renders a box on a floor with the shadow map (mode Off) and with the
  rays (mode Hybrid): the shadow must be as dark, the lit floor as bright, and the pictures must differ (soft edge).
- Cloud (lavapipe has ray query): a scene with a mirror floor and an object outside the screen; check script
  `raytracing_hybrid_reflection_check.gd` renders SSR-only and hybrid and compares the reflection of the off-screen
  object (SSR cannot show it, hybrid must), and checks that with the mode Off the picture is identical to before.
  Compile checks with the glslang harness do not cover compute shaders, the engine build does.
- PC: frame time of the passes on the 5090 and an AMD GPU, TLAS build time, the picture with moving objects.

## Reflections, version 1: what is in and what is not

In: `RAYTRACING_MODE_HYBRID`, `rendering/raytracing/hybrid/reflections` (default true, only active in mode Hybrid) and
`reflection_max_roughness` (0.4); one ray per pixel for smooth surfaces; GGX sampling above roughness 0.03; hit shading
with the first directional light (shadow ray), ambient (colour or sky) and emission, metals reflect the sky; miss =
environment radiance; spatial filter (7x7 taps, spacing grows with roughness) plus temporal accumulation; full and half
size SSR textures; SSR still runs when the Environment has it on and keeps the pixels this pass does not trace.
The scene request is made with `gi_only = false` (owner 3); a viewport with `use_pathtracing` off is skipped; views with more
than one view (XR) are skipped.

Not in yet (each is a known limit, not a surprise): positional lights at the hit (only the sun), transparent surfaces
(rays pass through blended materials), custom shader materials (shaded from their material table entry), normal maps
at the hit, clear coat, reflection of the reflecting surface itself (one bounce only), second lights, a fixed `ray
distance` limit, hit shaders of custom materials compile because the scene request builds them (first use stalls
nothing, the pass shows the table entry meanwhile).

Check: `tools/godot-noa/raytracing_hybrid_reflection_check.gd` (mirror floor, red sphere above the picture; PASS when
the mirrored sphere is red in Hybrid and not in Off; `--roughness=0.25` for a glossy floor).
