# Stylised (anime) look: what the engine has, what is missing

Question (Noa, 2026-12-26): what is missing in Godot-Noa to reach and show the visual quality of stylised anime
games (the genre of Zenless Zone Zero or Genshin Impact)?

Scope: the **technique** is the subject, not any game's content. Sources are public: developer talks and papers on
toon rendering (for example the Guilty Gear Xrd talk by Junya Motomura at GDC 2015, miHoYo's own Unity Dojo 2021
talk, Unity's open-source "Shading Model" wiki, community toon-shader write-ups). No game files, shaders or
decompiled code were used or looked at. The demo scene is an original design.

The audit was made against `master` (07361b31d5) and the open PRs of this project. Status: **have** = works today
with settings or the shading language, **partly** = building blocks exist but a developer has to write the
shader or glue, **missing** = nothing there.

## 1. Audit

| # | Technique | Status | What exists (checked in the code) | What is missing |
|---|---|---|---|---|
| 1 | Ramp and multi-band shading | partly | `BaseMaterial3D` has `DIFFUSE_TOON` / `SPECULAR_TOON`: one smooth step, no ramp, no bands (`scene_forward_lights_inc.glsl`, `smoothstep(-roughness, ...)`). A custom `light()` can do anything. | A ready ramp material: gradient or band count, per-material ramp row, tint of the shadow. |
| 2 | Face shadow from a threshold map driven by the light direction | missing | `light()` has the light vector, `MODEL_MATRIX` is readable in the shader. | The shader function, the head basis from the head bone, a way to make the threshold map. |
| 3 | Custom / smoothed normals | missing | The importer keeps the mesh normals. Skinning transforms `VERTEX`, `NORMAL`, `TANGENT` but **not** `CUSTOM0..3`, so data must live in tangent space. | A baker (import step) that writes smoothed normals into tangent space for outlines. |
| 4 | Outlines: constant screen width, per-vertex control | partly | `BaseMaterial3D.grow` (distance along the normal in object units, so the line gets thicker when the model is scaled and thinner far away), `STENCIL_MODE_OUTLINE`. The custom post-process shader sees only colour and depth (`post_process_custom.glsl`), no normals or object ids. | Inverted hull with screen-space width, width and colour from vertex data, distance fade. Edge detection post effect needs a normal or id input. |
| 5 | Hair highlight band ("angel ring") and hair shading | partly | `HairMaterial` (PR 116) is realistic anisotropic hair; `BaseMaterial3D.anisotropy`. | A toon hair highlight (view-space band with mask), no new engine feature needed. |
| 6 | Hair shadow on the face | missing | Spatial shaders can read the depth texture (`hint_depth_texture`). | The depth-offset test in a face shader. |
| 7 | Eyes and brows visible through hair | partly | Spatial shaders have `stencil_mode read/write/compare_*` (also Mobile: `used_opaque_stencil`). | A ready overlay material and the setup. |
| 8 | Stencil | have | See 7. | |
| 9 | Rim light from depth (screen-space) | missing | `rim` is a Fresnel term only. Depth texture is readable. | Depth-based rim in the toon shader. |
| 10 | Metal look with matcaps | missing | Nothing in `BaseMaterial3D`; trivial in a shader. | A matcap input in the toon material and sample matcaps. |
| 11 | Coloured shadow edges | partly | In `light()`, `ATTENUATION` of a directional light is the shadow term; `shadow_opacity` exists. No per-light shadow colour. | Done inside the ramp (shadow tint, edge tint). No engine change. |
| 12 | Per-character lighting apart from the environment | partly | Light `light_cull_mask` and `shadow_caster_mask` allow a character-only light with its own shadow. Ambient, reflection probes and SDFGI cannot be switched per object. | A character helper that overrides light direction and ambient per instance (instance uniforms). |
| 13 | Tonemapping that keeps colours | partly | Linear, Reinhard, Filmic, ACES, AgX. All of them desaturate or shift bright colours; none is hue-preserving. Colour correction by 3D LUT exists (`adjustment_color_correction`). | A hue-preserving tonemapper (small engine item), or a post effect first. |
| 14 | Bloom | have | Glow with additive/screen/soft light/replace/mix and HDR threshold. | Soft-knee tint is a nicety (post-process volume). |
| 15 | Painted skies and clouds | partly | Sky shaders, `AtmosphereSkyMaterial` (physical), volumetric clouds (PR 121, realistic). | A stylised painted sky (gradient by sun height, flat cloud shapes, stars). |
| 16 | Stylised grass and water | partly | BBTerrainFoliage (PR 105), BBWater (PR 110), Wind Kit grass shader. All aim at a realistic look. | Toon variants (flat colour steps, shore foam lines, stylised wind). |
| 17 | Soft, stable character shadows | have | Shadow blur, filter quality, dedicated light with `shadow_caster_mask`. | |
| 18 | Effects: trails, dissolves | partly | Spline Kit ribbons and trails, particles, shader language. | Presets: dissolve with glowing edge, slash arcs, glow trail. |
| 19 | Animation on twos, smears | missing | `AnimationMixer` can be advanced by hand (`ANIMATION_CALLBACK_MODE_PROCESS_MANUAL`, `advance()`). | A node that steps animation at 12 / 8 fps while hair keeps simulating at full rate; a vertex smear shader. |
| 20 | Spring bones for hair and cloth | have | `SpringBoneSimulator3D` with collisions (engine), jiggle bones in Soft Body Kit (PR 287). | |
| 21 | Phones (Mobile renderer) | partly | Mobile has stencil, depth texture, light cull masks; no normal-roughness texture. Instancing PR 169. | Kit shaders must stay inside Mobile limits, an outline hull doubles draw calls. Real phone not tested. |
| 22 | Colour grading | have | 3D LUT and adjustments in `Environment`. | |

Reuse: material types (PR 116) for realistic skin or hair that can sit beside toon characters, the post-process module
for grading, god rays (PR 149), light beams (PR 153), fog zones (PR 157), Spline Kit ribbons for trails, Decal Kit for
stylised ground marks, Wind Kit for foliage, Soft Body Kit for jiggle. The 2D figure system (Puppeteer) is the
answer for 2D anime characters; this kit is about 3D.

## 2. Ranking by visible effect and effort

| Rank | Item | Effect | Effort | Where it belongs |
|---|---|---|---|---|
| 1 | Toon material: ramp, bands, shadow tint, stylised specular, rim from depth, matcap, character light | very high | small | package `toon_kit` |
| 2 | Outline with screen-space width, vertex control, smoothed normals + the import baker | very high | medium | package (baker as import script); engine import option later if developers ask |
| 3 | Face threshold shadow + hair shadow on face + head basis helper | high (the signature look) | medium | package |
| 4 | Eyes and brows through hair (stencil overlay) | medium | small | package |
| 5 | Hue-preserving tonemapper + grading preset | high for the overall picture | small to medium | engine (one enum value, all renderers) after the package works |
| 6 | Painted sky and clouds, toon water and grass | high for the world | medium | package examples |
| 7 | Step animator ("on twos") and smear shader | medium | small | package |
| 8 | Effect shader presets (dissolve, slash arc, glow trail) | medium | small | package examples |
| 9 | Normal and object-id input for post-process effects (edge detection) | medium | large | engine, only if the hull outline turns out not to be enough |

Only two engine changes are recommended (5 and later 9). Everything else is a shader or GDScript in an optional
package, so existing projects and builds without the package do not change at all.

## 3. Decision (Noa, 2026-12-26): engine only

Everything above that is a shader or a GDScript (toon material, outline hull, face shadow, matcaps, eyes through
hair, step animator, sky, water, grass, effect presets) can be written by the game developer with what the engine
already has (custom `light()`, stencil modes, depth texture, instance uniforms, `SpringBoneSimulator3D`,
`AnimationMixer.advance()`). It is **not** built into Godot-Noa and there is no Toon Kit package. Only what a
developer cannot do without changing the engine is built.

Engine items, in order:

1. **Neutral tonemapper** (done, this PR): `Environment.TONE_MAPPER_NEUTRAL`, all three renderers.
2. **Normal input for post-process shaders** (open, only if wanted): custom post-process effects see colour and depth
   only, so a screen-space edge detection cannot use normals. Needs the normal-roughness buffer of Forward+ to be
   handed to the effect. The inverted hull outline (a material) does not need it.
3. Not needed: smoothed-normal import option (an import script can write it; it also works with skinned meshes
   because it is stored in tangent space), screen-space width for `BaseMaterial3D.grow` (one shader line for
   developers).

## 4. Neutral tonemapper

`Environment.tonemap_mode = TONE_MAPPER_NEUTRAL` (value 5, appended after AgX so saved scenes keep their mode).

Curve: the brightest colour channel is the "peak". Peak at or below 80 % of the output range: the colour is not
changed at all. Above it, the peak goes through an exponential shoulder that ends at the output maximum, and the
other channels are scaled by the same factor, so ratios (hue and saturation) stay. Only the amount that was
compressed away is faded toward white, a little (`desaturation = 0.15`), so very bright colours do not look neon.
There is no white point (`tonemap_white` is hidden and ignored), exposure and HDR output work as for the other
tonemappers (the range is the window's output maximum).

Files: `tonemap.glsl` (Forward+), `tonemap_mobile.glsl` (Mobile, specialisation constant 18, the Adreno marker bit
moved to 19), `drivers/gles3/shaders/tonemap_inc.glsl` (Compatibility), `environment_storage.cpp` (parameters),
enum in `rendering_server_enums.h` and `environment.h`, class reference.

Test: `tests/tonemap_neutral` (flat colours at brightness 0.25 to 8 without lighting; prints hue error and
saturation ratio of the result against the input, measured in linear light). Software Vulkan (lavapipe), 6 colours:

| Tonemapper | Hue error at 1.0 | Hue error at 4.0 | Saturation kept at 1.0 / 4.0 |
|---|---|---|---|
| Linear | below 1 degree | up to 43 degrees (clips per channel) | 100 % / 55 % |
| Filmic | up to 12 | up to 43 | 86 % / 40 % |
| ACES | up to 14 | up to 137 | 71 % / 10 % |
| AgX | up to 8 | up to 11 | 73 % / 40 % |
| **Neutral** | **below 1** | **below 1** | **99 % / 70 %** |

Forward+ and Mobile (with `use_hdr_2d`) give the same numbers (difference 0.001). Without `use_hdr_2d` the Mobile
renderer clips scene values at 1.0 before any tonemapper, so the shoulder only shows with HDR 2D (documented
behaviour of Mobile, not of this change). Compatibility is not built in the cloud: not run yet, the code is the same
function with the parameters from the uniform buffer.
