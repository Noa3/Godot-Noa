# Image quality toward photorealism: what Unreal, Unity and Frostbite have

Goal: find out which graphics techniques the large engines have introduced in recent years, what of that Godot (this fork, 4.9-dev) already does, and what is worth adopting. Sources are public documentation, talks and papers only. No Unreal or Unity code is looked at or copied; the techniques are rebuilt from the published ideas. Everything new can be switched off and changes existing projects only if the developer turns it on.

## Summary

- At its core Godot already has much of what Unity HDRP and Frostbite had in the mid-2010s (PBR, area lights, multi-scatter, SDFGI, volumetric fog, SSR, SSAO, SSIL, TAA, subsurface). The big gaps are **shadows at a distance**, **atmosphere and clouds**, **material types** (cloth, hair, eye), **water/terrain**, **very detailed geometry** (BBMesh) and **real global illumination** (path tracing, later BBLight). The last two are handled in their own work items.
- "Distance Shadows" in Unreal means *distance field shadows*: they take over exactly where the cascaded shadow maps end. In Godot, the sun shadow ends hard at `directional_shadow_max_distance` (default 100 m) and fades out. Beyond it there is no shadow, not even for mountains or skyscrapers.
- The first building block, **far shadows through the SDFGI distance field**, is built (see below).
- To be honest: photorealism comes half from content (scanned materials, a lot of geometry, good lighting work), not only from engine features. Nanite and Lumen look so good in the Unreal demos partly because Quixel scans lie underneath.

## How the three engines developed

Only the steps that visibly changed the picture. "(checked)" marks what was read in the public documentation; the rest comes from knowledge of talks and release notes.

**Unreal Engine**
- UE4 (from 2014): physically based shading, reflection captures, volumetric fog (around 4.16), later Sky Atmosphere (4.26, Hillaire).
- **Distance field shadows** and distance-field AO (UE4): distance fields are generated from meshes, and soft shadows and AO are traced through them. Directional lights use them *from the end of the cascaded shadow maps*, so that distant objects do not stay without shadows (checked, Epic documentation [Using Distance Field Shadows](https://dev.epicgames.com/documentation/unreal-engine/using-distance-field-shadows-in-unreal-engine)).
- UE5 (from 2022): **Nanite** (virtualised geometry, BBMesh here), **Lumen** (dynamic GI and reflections, BBLight here, later), **Virtual Shadow Maps** (very high-resolution shadows through virtual textures, [documentation](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine?lang=en-US)), afterwards Substrate (a new material system) and MegaLights (many shadow-casting lights).

**Unity (HDRP)**
- from 2018/2019: HDRP with physical light units, contact shadows, PCSS, volumetric fog, subsurface scattering.
- later: volumetric clouds and cloud layer, water system, adaptive probe volumes (GI), path tracer, lens flares, IES profiles, planar reflections (checked, [HDRP feature list](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@17.3/manual/HDRP-Features.html)).
- Material types: Lit, Layered Lit, StackLit, Hair, Fabric, Eye, Terrain Lit, plus iridescence and anisotropy (checked, same page).
- Shadow refinement: micro shadows, **shadow map caching** and staggered cascade updates (checked, same page). This saves time and so pays for better shadows.

**Frostbite (EA/DICE)**
- 2014: move to PBR and physical units, talk "Moving Frostbite to PBR" (Lagarde, de Rousiers).
- 2015: unified volumetric rendering (froxel fog; Godot also has this at its core today). Photogrammetry pipeline (Star Wars Battlefront).
- 2016: physical sky with atmosphere and clouds ([EA page](https://www.ea.com/news/physically-based-sky-atmosphere-and-cloud-rendering), [slides](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/s2016_pbs_frostbite_sky_clouds.pdf)).
- 2020: Hillaire's "Scalable and Production Ready Sky and Atmosphere" ([paper](https://diglib.eg.org/handle/10.1111/cgf14050)), afterwards also in Unreal.
- Stochastic screen-space reflections (Stachowiak, 2015) are the predecessor of SSR in many engines, Godot's too.

## What Godot (this fork, 4.9-dev) already has and what is missing

Checked against the source code and the documentation files of this repository, not from memory.

| Area | Already there | Missing |
|---|---|---|
| Shadows | 1 to 4 cascades, PCF and PCSS-like softness (`light_angular_distance`), contact shadows (screen space, **directional lights only**), shadow atlas for omni/spot | **shadows beyond `directional_shadow_max_distance`**, contact shadows for point/spot, shadow caching for static lights, virtual shadow maps |
| Lighting | area lights (LTC), SDFGI, VoxelGI, LightmapGI, reflection probes, multi-scatter, specular occlusion, bent normals, multi-bounce AO, SSAO, SSIL, SSR | real dynamic GI/reflections (path tracing and BBLight in progress), IES profiles, animated light functions, planar reflections |
| Sky/atmosphere | `PhysicalSkyMaterial` (Rayleigh/Mie), volumetric fog, FogVolume, simple "aerial perspective" in fog | multiple scattering with LUTs, atmosphere on geometry, volumetric clouds and cloud shadows |
| Materials | clearcoat, anisotropy, rim, backlight, subsurface (screen space), refraction, height mapping | sheen (cloth), iridescence/thin film, hair, eye and skin shaders, layered materials |
| Camera/post | glow, auto exposure, DoF (bokeh), AgX/ACES/Filmic, physical camera, TAA, FSR2, SMAA, compositor effects | motion blur, lens effects (vignette, chromatic aberration, film grain, flare, dirt), local exposure, histogram exposure |
| World | decals, GridMap, terrain only as an add-on | water, terrain with layer blending, vegetation tools (wind, impostors) |
| Geometry | mesh LOD, BBMesh (cluster LOD) | Nanite-like streaming geometry in full form |

## Ranking by visible gain, cost and effort

Gain: ★ small to ★★★★★ very large. Costs are GPU time per frame. "Weak GPU" means: the feature also runs on iGPUs and phones, in a low level if necessary.

| # | Building block | Model | Gain | GPU cost | Effort | Weak GPUs | Note |
|---|---|---|---|---|---|---|---|
| 1 | **Far shadows through the SDFGI distance field** | Unreal distance field shadows | ★★★ in open worlds | low, only for pixels beyond the shadow distance | small | no, Forward+ and SDFGI needed | **built** |
| 2 | **Atmosphere with multiple scattering** (LUT sky, aerial perspective on geometry, time of day, sun disc) | Frostbite 2016/2020, Unreal Sky Atmosphere | ★★★★ outdoors | very low (small LUTs) | medium | **yes**, the Mobile renderer is also possible | next candidate |
| 3 | **Material types**: sheen (cloth), iridescence, later hair/eye/skin | Unity HDRP, Filament | ★★★ for figures and cloth | low | medium | yes | easy to split, one type at a time |
| 4 | **Camera/lens look**: motion blur (the velocity buffer already exists), vignette, chromatic aberration, film grain, flare, local exposure | all three | ★★★ for a "photo/film" impression | low | small to medium | yes | belongs to post-processing |
| 5 | **Volumetric clouds** and cloud shadows | Frostbite 2016, HDRP, Unreal | ★★★★ outdoors | medium to high (ray marching, half resolution, temporal) | medium to large | only as flat cloud layers | after atmosphere |
| 6 | **Contact shadows for point and spot lights**, capsule shadows for figures | HDRP, Unreal | ★★ | low to medium | medium | partly | |
| 7 | **Shadow map caching** and staggered cascade updates | HDRP | ★ directly, but saves time for higher resolution | saves time | medium | yes, helps exactly there | |
| 8 | **Mesh distance fields** (global SDF from meshes at import, also for AO and reflections) | Unreal | ★★★★ as a basis for BBLight | medium | large | no | bridge to BBLight; far shadows become independent of SDFGI |
| 9 | **Water** (waves, foam, underwater, caustics) | HDRP, Unreal Water | ★★★★ in outdoor scenes | medium | large | in a simple form | own module |
| 10 | **Terrain and vegetation** (layer blending, wind, impostors) | HDRP Terrain, Unreal Landscape | ★★★★ in outdoor scenes | medium | very large | yes | own module, afterwards |
| 11 | **Planar reflections** | HDRP | ★★ for mirrors/floors | medium | medium | limited | |
| 12 | **IES profiles, animated light functions** | HDRP, Unreal | ★★ in architectural scenes | very low | small | yes | |
| 13 | **Virtual shadow maps** | Unreal 5 | ★★★★ (sharp shadows everywhere) | high | very large | no | makes sense only once BBMesh runs |
| 14 | **Hardware ray tracing** for shadows, AO, reflections | all | ★★★★★ | high | in the path tracing work | only RTX/RDNA2+ | path tracing |
| 15 | **Tonemapper additions** (ACES 2, Khronos Neutral) | HDRP, Unreal | ★ | zero | small | yes | |

Order of implementation: 1 (done) → 2 → 3 → 5, with 4 in parallel through post-processing. Then 8 and 6/7 together with BBLight.

## Building block 1: far shadows through the SDFGI distance field

For SDFGI, Godot already builds a distance field of the scene (128³ cells per cascade). The far shadows use this field instead of creating a second one.

**How it works:** for every pixel beyond the distance at which the shadow map fades out, a ray runs toward the sun (sphere tracing, at most 40 steps). In each step the distance to the nearest object is read from the distance field of the finest suitable cascade. If the ray hits an object, the pixel is in shadow. If it grazes one, the ratio "distance to the object to distance travelled" gives a soft edge (penumbra). The shadow fades in over exactly the range in which the shadow map fades out, so there is no jump.

**Switching on:** project setting `rendering/lights_and_shadows/sdf_far_shadows/enabled` (default: off, existing projects look unchanged). SDFGI must be on in the `Environment`. In addition: `max_distance` (default 1000 m) and `softness` (minimum size of the sun in degrees, default 2).

**Important for a good result:**
- Set the sun's `directional_shadow_max_distance` smaller (e.g. 60 to 100 m) so that the shadow maps concentrate their resolution on the near range.
- SDFGI must cover the distance: the default (4 cascades, smallest cell 0.2 m) reaches only about 200 m. For mountains and skyscrapers set more cascades (6 to 7) and a larger smallest cell (e.g. 0.5 m).
- Only objects that SDFGI sees cast shadows (large static geometry). The field is coarse (cells up to several metres in the distance), so the shadows are soft and imprecise in detail. This is the same in Unreal and intended.

**Limits (honestly):**
- Forward+ only and only with SDFGI. On Mobile, Compatibility and without SDFGI nothing happens. This is no solution for weak GPUs; building blocks 2 and 7 are better for them.
- Directional lights only.
- Not in volumetric fog and not for objects that SDFGI does not see.
- Binding the distance field textures in the scene shader is new (8 textures); with the setting off, none of it is read.

**Refinements after the PC test (RTX 3080):**
- *Rectangular edge where the field ends:* the ray no longer starts near the field edge (2 cells of distance required), and in the outermost cascade the shadow fades out gently over 20 % of the field width. The darker inner area is gone; the transition is soft.
- *Towers shadow themselves, shadow starts beside the foot:* the ray now starts only three quarters of a cell along the normal above the surface (before: 1.5 cells along light and normal), and the field does not count as an obstacle where it merely describes the pixel's own surface (plane perpendicular to the normal). Pixels facing away from the sun get "no far shadow" at once. The shadow now begins right at the foot. The dark patches on the towers are real shadows of other towers (the same in the comparison shot with a large shadow distance).
- *Thin dark lines at the horizon:* they came from single samples of the field that were too small (outliers of one cell), not from cascade edges. A ray now counts as blocked only if two consecutive samples are small. Remainder: on the software driver about one faint pixel (87 % brightness) at one spot; not assessable on a GPU.
- *The two smallest towers cast hardly any shadow:* this is the resolution of the field. In the top view (camera 420 m high) the ground lies in the coarsest cascades with 8 to 16 m cells; a tower a few metres wide is smaller than a cell there. Near the ground (fine cascades) the same towers cast shadows. Remedies: a smaller smallest cell, more cascades or, later, mesh distance fields (no. 8).

**Cost:** measured on an RTX 3080 (960x540, 6 cascades, test scene) before the refinements: 1.47 ms off, 4.02 ms on, so about +2.5 ms. The refined version has not been re-measured (the cloud VM has no real graphics chip; times there vary by a factor of 2 and are unusable). The ray runs only for pixels beyond the shadow distance and only for pixels facing the sun. A variant with fewer steps (28 instead of 40, larger step size) was tried and rejected: it brings the lines at the horizon back. Possible later savings: computing at half resolution with depth-aware upscaling (a larger rebuild), or fewer steps when the camera is close to the ground.

**Files:** `servers/rendering/renderer_rd/shaders/forward_clustered/` (`scene_forward_clustered_inc.glsl`: function `sdfgi_far_shadow`; `scene_forward_clustered.glsl`: hook-in after the cascade fade-out), `render_forward_clustered.cpp/.h` (flag, parameters, texture binding 39), `rendering_server.cpp` (project settings), test project `tests/sdf_far_shadows`.

## Test

Built and run in the cloud VM with software Vulkan (lavapipe, no real graphics chip). Test project: `tests/sdf_far_shadows` (a flat plane 4 km in size, five towers at 120 to 450 m distance, sun with a 40 m shadow distance, SDFGI with 6 cascades and 0.5 m smallest cell).

```
cd tests/sdf_far_shadows
godot --rendering-driver vulkan --rendering-method forward_plus -- --far=on --out=on.png
godot --rendering-driver vulkan --rendering-method forward_plus -- --far=off --out=off.png
```

More arguments: `--cam=high` (view from above), `--softness=<degrees>`, `--nosdfgi`, `--frames=<n>`. (With a template build the call needs `disable_path_overrides=no`; with the editor build `--path` is enough.)

Result:
- The shaders compile on lavapipe without errors, all variants.
- **On:** the towers cast their shadows far beyond the 40 m, also onto other towers. **Off:** no shadow beyond, as before. Comparison pictures: `/mnt/project-files/fernschatten/`.
- With SDFGI off, the setting does not change the picture (pixel for pixel the same).
- **Edge quality is still moderate:** in the distance the SDFGI cells are 8 to 16 m (6 cascades, smallest cell 0.5 m), so the shadow edges show steps and are soft. The edge width is set to at least two cells. A finer result: a smaller smallest cell or mesh distance fields (ranking no. 8).
- Not tested: a real GPU (RTX 5090, RTX 3080, iGPU), frame time measurement, multiview (VR), interplay with lightmaps (the shadow applies there only in standard and overlay mode).
