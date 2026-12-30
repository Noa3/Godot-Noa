# Material types: cloth, iridescence, skin, hair, eyes

Module `material_types` (can be disabled with `module_material_types_enabled=no`; dropped from slim builds when the project uses none of the classes). Existing projects do not change: something changes only if you assign one of these materials.

## What Godot has and what is missing (checked against the source, 4.9-dev)

| Material | Godot standard (`BaseMaterial3D`) | Here |
|---|---|---|
| Cloth, velvet, satin | only `rim` (a rim light). No sheen model. | `SheenMaterial` (Charlie distribution) |
| Iridescence (car paint, soap bubble) | nothing | `IridescentMaterial` (thin-film interference, approximated) |
| Skin | Subsurface scattering (`subsurf_scatter`, skin mode), transmittance, rim. No pore pack, no reddish folds. | `SkinMaterial` (uses the same scattering, plus pores, fuzz, ambient occlusion with skin colour, mask) |
| Hair | Anisotropy (`anisotropy`) | `HairMaterial` (root-to-tip colour, flow direction, cards with alpha cut, translucency) |
| Eyes | nothing | `EyeMaterial` (iris under the cornea with parallax, pupil, sclera, veins) |

## Design

All five are `ShaderMaterial`s with a built-in shader (base class `ShaderPresetMaterial`). The shader belongs to the class: it is not shown and not saved with the scene (a scene holds only the settings, 92 bytes for a skin material in the test), so a later improvement of the shader acts in all scenes. Because they are `ShaderMaterial`s, `set_shader_parameter()`, animation and `next_pass` work as usual. To change the shader, copy the code into your own ShaderMaterial (the code is in `modules/material_types/material_types.cpp`).

## The materials

- **SheenMaterial**: Lambert diffuse plus a sheen term from the Charlie distribution with Neubelt visibility (Filament's cloth model, publicly documented). Own `light()` function: the sheen comes from the scene's lights (directional, omni, spot); ambient light lights the cloth like a rough surface.
- **IridescentMaterial**: path difference in the film for red, green, blue (650/532/450 nm) from thickness, refractive index and view angle; the result tints the reflection (the film acts like a coloured metal). A texture can vary the thickness. An approximation for the look, not a measurement.
- **SkinMaterial**: scattering in skin mode with mask, translucency of thin places (Forward+), a second normal image for pores, AO with red tint, fuzz at the rim. Scattering only in Forward+.
- **HairMaterial**: for hair made of cards. Colour from root to tip along V, strand texture (alpha cuts the strands), flow texture for the direction of the highlight, translucency, double-sided. One highlight per light (the built-in anisotropy), not two as in the full hair model. Compatibility has no anisotropy.
- **EyeMaterial**: a mesh with the iris as a disc around `iris_center` with `iris_radius` in UV. The iris lies `iris_depth` below the surface and shifts with the view angle (parallax); the tangent space comes from the screen derivatives, so the mesh needs no tangents. Iris colours, ray pattern, dark rim, pupil (animatable), sclera with veins, wet gloss. Textures replace the computed parts.

## Test

`tests/material_types` (`--only=<name>`, `--plain`, `--rot`, `--param=name=value`, `--save`). In the cloud (software Vulkan, 960×540):

- All five shaders compile without errors in Forward+, Mobile and Compatibility.
- Save and load: the `.tres` contains no shader code (92 bytes), the setting is kept, two instances share one shader.
- Eye parallax: at 35° rotation the pupil visibly moves with `iris_depth` 0.045 compared with 0 (by about 10 pixels).

The skin shader initially did not compile in Mobile (`light_compute`, translucency); translucency is therefore enabled only in Forward+ (`#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS` works in shader resources).

## Limits

- Only software Vulkan checked. Frame time, appearance with real textures (skin, hair, iris) and with ambient light and reflections are to be checked on a PC. The test images show spheres and cards without artist textures.
- Skin: no two-lobe gloss (oil), no curvature-dependent scattering. The scattering is the engine's (screen space, needs Forward+).
- Hair: no Marschner model, no shadow depth maps for strands, no simulation. Rendering hair as lines (strands) needs more than a material.
- Eye: no caustic on the iris, no pupil deformation; the UV layout must fit the mesh.
- Sheen and iridescence act on lights (sheen) and on reflection (iridescence) as described, not on path tracing (untested).

## Light through thin parts in centimetres: `TranslucentMaterial` and skin thickness

Needs PR 322 `exact_thickness` for the centimetre values (on in new projects).

Finding: Godot's transmittance "depth" is the thickness at which the light is completely gone, divided by about 8 (light = `exp(-(8.25 * thickness / depth)^2)`). Setting "depth 0.5" leaves no light after 6 cm, and with the old shadow offset (5 cm) every thin part reads as at least 5 cm thick. That is why translucency often looked "broken".

- `SkinMaterial`: the parameter `transmittance_depth` is now `light_distance_cm` (default 0.6): the distance in centimetres after which the transmitted light has fallen to 37 %. Ears (about 0.5 cm) glow, cheeks (several cm) do not.
- `TranslucentMaterial` (new): wax, leaf, marble, snow. The `preset` property fills colour, roughness, scattering and light distance; it is not saved, the values are. Distances: skin 0.6 cm, wax 1.5, leaf 1.0 (works with a double-sided quad), marble 0.85, snow 4.0. Skin and marble follow the diffusion lengths from Jensen et al. 2001 (about 0.4 cm and 0.85 cm for red); the others are estimated (artistic).
- Light: needs a light with shadows (the thickness comes from the shadow map), Forward+ only. `sss_strength` scales scattering and translucency together (that is how the engine computes it).
- Inspector hint (editor): for materials with transmittance (SkinMaterial, TranslucentMaterial, StandardMaterial3D with transmittance) a yellow line appears if no visible light casts shadows in the edited scene, and a second if `exact_thickness` is off.
- **If `exact_thickness` is off** (projects created before PR 322): the light's shadow offset (5 cm) counts as thickness. Parts thinner than about 5 cm then look about 5 cm thick, and presets with a light distance under about 2 cm (leaf, marble, skin) show little or nothing; only snow (4 cm) still shines through. Fix: enable the setting (Project Settings, Rendering, Environment, Subsurface Scattering, Exact Thickness; this changes the look of other materials with transmittance) or reduce the light's transmittance offset. The inspector hint says so.
- **Leaf = backlight, not shadow map:** a leaf's thickness is fixed, so the preset does not measure it from the shadow map but sets `BACKLIGHT` (light from behind, parameters `backlight_color` and `backlight_strength`, scattering `sss_strength` = 0). This looks the same at any distance, also works in Mobile and Compatibility, and other objects still shade the leaf. Measured (map grows with distance, default cascades, transmitted light): shadow map 0.3612 at 2 m and 8 m, 0.0000 at 30 m and 80 m; backlight 0.2142 at 2, 8, 30 and 80 m (Mobile 0.2162, Compatibility 0.2180, constant everywhere). Compatibility does not convert colour uniforms (`source_color`) to linear and converts only `ALBEDO` and `EMISSION` itself, so the shader converts `backlight_color` itself there. With a shadow-casting directional light, Compatibility is brighter than Forward+ even for a plain `StandardMaterial3D` (centre of the surface, green channel 0.81 against 0.71); that comes from the engine, not the material (shadow lights are added as an extra pass in Compatibility; the numbers fit an addition in sRGB space, not verified). Test switches: `--noshadow=1` turns off shadow, `--setcolor=1` sets `backlight_color` to grey 0.5, `--std=1` uses a `StandardMaterial3D`, `--front=1` lights from the front.
  If you want transmittance for a leaf, set `sss_strength` > 0 and `backlight_strength` = 0 (the restriction below then applies). Test: `--scene=distance --mode=backlight|transmittance --dist=<m>`.
- **A sharp shadow map is needed (for transmittance):** the thickness comes from the shadow map. With centimetre parts and distant cascades (coarse map, larger shadow offset) a leaf stays dark; test: leaf with cascades (default) 0.0007 transmitted, with a sharp map (small shadow distance) 0.36. Work close to the camera or with a small "Max Distance" on the light.
- Measured (PR 322 plus this class, slab, light behind, relative to the thin slab, formula in brackets): marble 0.5/1/2 cm: 0.72/0.27/0.005 (0.71/0.25/0.004); leaf 0.78/0.39/0.016 (0.78/0.37/0.018); wax 0.97/0.77/0.20 (0.89/0.64/0.17); snow 0.99/0.96/0.87 (0.98/0.94/0.78). Wax and snow lie slightly above the formula because image values clip at 1.0.
- Test: `tests/translucent_presets` (`--scene=slab --preset=wax --thick_cm=1.5`, `--scene=gallery --out=x.png`).
