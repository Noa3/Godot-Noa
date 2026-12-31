# Writing shaders that look the same in all three renderers

Forward+, Mobile and Compatibility should show the same picture. For shaders we write ourselves (material types, packages, modules) this has gone wrong several times (hair, sheen, skin caps, sky). The cause is always the same: **Compatibility calculates in sRGB space, Forward+ and Mobile calculate linearly.** This page says what that means for a shader and how to check it.

## What Compatibility does differently (measured)

Measured with `tests/compat_srgb_probe` (one quad per construct, `unshaded`, mean in linear light; cloud, software Vulkan/GL):

| Construct in the shader | Forward+ | Mobile | Compat | Consequence |
|---|---|---|---|---|
| `uniform vec4 c : source_color` = 0.5 -> `ALBEDO` | 0.212 | 0.212 | 0.216 | same |
| `uniform vec3 c` (without `source_color`) = 0.2 -> `ALBEDO` | 0.202 | 0.198 | **0.032** | a linear number is read as sRGB |
| texture with `source_color` -> `ALBEDO` | 0.216 | 0.216 | 0.216 | same |
| texture without `source_color` (value 0.5) -> `ALBEDO` | 0.503 | 0.503 | **0.216** | as above |
| `ALBEDO = vec3(0.8) * 0.5` (scalar) | 0.402 | 0.397 | **0.133** | factor f acts like f^2.2 |
| `EMISSION = vec3(0.2) * 2.0` | 0.402 | 0.397 | **0.133** | like ALBEDO |
| `EMISSION = c.rgb` (`source_color`) | 0.212 | 0.212 | 0.216 | same |
| vertex colour `COLOR.rgb` (0.5) -> `ALBEDO` | 0.497 | 0.497 | **0.212** | number is read as sRGB |
| alpha 0.5, black over white | 0.503 | 0.503 | **0.212** | blending in sRGB space: a black layer with alpha a keeps (1-a)^2.2 |
| `hint_screen_texture` * 0.5 (white behind) | 0.503 | 0.503 | **0.216** | the screen texture holds sRGB values |
| sky shader `COLOR` | linear | linear | sRGB | see `AtmosphereSkyMaterial` (fix-up at the end) |

Rule of thumb: **in Compatibility, everything a shader writes or reads as a colour (ALBEDO, EMISSION, COLOR, screen texture, sky, alpha blending) is an sRGB value. Only the inputs of the `light()` function and built-in light colours (BACKLIGHT, RIM_TINT, SSS colours) are linear.** Plain products of two sRGB colours are right (a^2.2 * b^2.2 = (a*b)^2.2); everything else is not: scalars, sums, `mix`, thresholds, mask values.

## Rules

1. **Declare colours as `source_color`** (uniform and texture). Then `ALBEDO = tex * colour` and `EMISSION = colour` are the same everywhere.
2. **Scalar factors on ALBEDO/EMISSION** (brightness, darkening, energy, variation): convert in Compat with `pow(f, 1.0 / 2.2)`. Example: `ALBEDO *= 1.0 - dark` becomes `ALBEDO *= pow(1.0 - dark, 1.0 / 2.2)` in Compat. The same for factors above 1.
3. **Linear literals and self-computed colours** (thin film, scattered light, physically derived fog colour): encode to sRGB in Compat before `ALBEDO`/`EMISSION`/`COLOR` (`noa_encode`, below).
4. **Built-in light colours** (`BACKLIGHT`, `RIM_TINT` colour, `SSS_TRANSMITTANCE_COLOR`) are linear in all renderers. Decode a `source_color` uniform used for them in Compat first (`noa_decode`). `BACKLIGHT = ALBEDO * x` is wrong in Compat because ALBEDO is sRGB there: compute the colour from the source and decode it.
5. **Black (or very dark) alpha layers** (wetness, tyre tracks, dirt): raise alpha in Compat with `1.0 - pow(1.0 - a, 1.0 / 2.2)`; then (1-a) of the background remains as in Forward+. Coloured layers blend differently in Compat (edges); this is a renderer limit. Only opacity near 1 or black can be matched exactly.
6. **Screen texture:** whoever computes with it (water, refraction) decodes after reading and encodes before writing, or multiplies only with `source_color` colours.
7. **Masks and thresholds from texture values** (brightness of a `source_color` texture - 0.5 and so on): Compat delivers sRGB values, Forward+ linear ones. Take masks from data textures (without `source_color`), or decode in Compat before comparing.
8. **Vertex colour:** decide once which space is meant, and document it. Our ribbons read it as sRGB (as the developer enters the Color) and decode in Forward+/Mobile (`ribbon_vertex_color` in Spline Kit). Upstream (`StandardMaterial3D`, Trail3D) leaves it raw; that stays.
9. **Shaders without preprocessing:** code that a module sets directly with `RenderingServer::shader_set_code` (SurfaceLayerMaterial, the sky of AtmosphereSkyMaterial) does not go through the shader preprocessor; `#if` does not work there ("Unknown character #"). Insert the Compat line from C++ there (placeholder in the shader code, `OS::get_singleton()->get_current_rendering_method() == "gl_compatibility"`). Shaders from a `Shader` resource (ShaderMaterial, `ShaderPresetMaterial`) have `#if`.
10. **Partial opacity of coloured layers** (alpha 0 to 1 over any background) cannot be matched across the board in Compatibility because the result depends on the background (a bright layer with alpha 0.085 over a dark floor: Forward+ 0.0423, Compat 0.0214). This is a renderer limit; only black layers (rule 5) and full opacity match.
11. **Built-in variables are not visible inside your own shader functions** (`INV_VIEW_MATRIX`, `VIEW_MATRIX`, `TIME`, `VERTEX`...): pass them in as arguments, otherwise every material using the include fails with `Unknown identifier`.
12. **Always a test:** measure a construct you newly add with `tests/compat_srgb_probe` or with your own scene in the three renderers (below).

## Building blocks to copy (spatial shader)

```glsl
// linear -> value for ALBEDO / EMISSION / COLOR (unchanged in Forward+ and Mobile)
vec3 noa_encode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(vec3(1.055) * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - vec3(0.055), c * 12.92, lessThan(c, vec3(0.0031308)));
#else
	return c;
#endif
}
// source_color uniform -> linear number for BACKLIGHT, SSS_* and calculations in light() (Compat: the uniform is sRGB)
vec3 noa_decode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#else
	return c;
#endif
}
// factor (brightness, darkening) that is multiplied onto ALBEDO/EMISSION
float noa_factor(float f) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return pow(max(f, 0.0), 1.0 / 2.2);
#else
	return f;
#endif
}
// opacity of a black layer (wetness, tracks) so that the background keeps (1 - a)
float noa_dark_alpha(float a) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return 1.0 - pow(max(1.0 - a, 0.0), 1.0 / 2.2);
#else
	return a;
#endif
}
```

`CURRENT_RENDERER == RENDERER_COMPATIBILITY` is a preprocessing constant of spatial shaders. The four functions are also available as the file `tests/compat_srgb_probe/noa_srgb.gdshaderinc` (copy it into the project and include it with `#include`); `example_encoded.gdshader` and `example_dark_layer.gdshader` in the same folder show them in use and report `ok` in all three renderers (cloud: 0.0999/0.1500/0.0497 against Compat 0.1022/0.1529/0.0529; black layer alpha 0.7 keeps 0.3005 against 0.2961). The runtime constant `OUTPUT_IS_SRGB` (true in Compat) does the same, also in visual shader nodes; it does not help inside `#if`.

## Checking: tests/compat_srgb_probe

```bash
# all built-in constructs, table Forward+ / Mobile / Compat, exit code 1 on deviation
tests/compat_srgb_probe/run_all.sh bin/godot.linuxbsd.template_debug.x86_64
# own shader (file), parameters and background free
tests/compat_srgb_probe/run_all.sh bin/godot... -- --shader=my.gdshader --param=colour=0.5,0.5,0.5 --param=strength=0.4 --backdrop=0.5 --light
```

`DIFF(compat)` means: the mean of the quad deviates in Compat by more than 8 % (or 0.004) from Forward+ (`TOL=0.05` changes the threshold). `--param=name=@grey` sets a mid-grey texture, `--light` adds a directional light (for shaders with `light()`). For objects with a mesh (skin, eye) the way of the material tests remains (`tests/eye_lids`, `tests/sheen_cloth` and so on): the same scene in the three renderers, compare the numbers. Cloud numbers are software rendering and do not replace a check on a PC, but the differences between the renderers are the same there.

## To check: open branches (not changed)

These shaders are on the integration branch `claude/integration-rendering-1` (PR 474), not on master. The list is read from the code and the table above, not rendered. Lines refer to the branch.

| File and line | Finding | Effect in Compat |
|---|---|---|
| `modules/water/bb_water.cpp` 161-162 | `EMISSION = scene * transmittance * (1 - foam)`: `transmittance = exp(-seen/clarity * vec3(1, .45, .25))` is a factor | water deeper/darker and bluer than in Forward+ (factor^2.2); `noa_factor` per channel |
| `bb_water.cpp` 144-145 | `deep_color * 0.3`, `scene * 0.35` (seen from below) | as above, too dark |
| `bb_water.cpp` 159 | `col * fade` with scalar `fade` on ALBEDO | shallow-water albedo too weak |
| `bb_water.cpp` 194-195 | overlay fog `ALBEDO = fog_color`, `ALPHA = 1 - exp(-d * density)`: alpha blending | underwater fog weaker than in Forward+ (at alpha a: source (1-a)^2.2) |
| `modules/terrain/bb_terrain.cpp` 172 | `ALBEDO = albedo * macro` (scalar around 1) | macro brightness variation 2.2 times stronger |
| `modules/fog_zones/fog_zone_3d.cpp` 345-346 | `ALBEDO = scatter / raw` is a linear calculation, not an encoding | fog colour too dark/saturated; compare the encoding in `smoke_cloud_3d.cpp` 358 |
| `modules/light_beams/light_beam_3d.cpp` 309 | `ALBEDO = beam_color * sum / length` (scalar, linear calculation) | beam too dark (scalar^2.2); encode |
| `modules/smoke_clouds/smoke_cloud_3d.cpp` 358-360 | already encodes (`smoke_out`) | fine; only the alpha blending (`ALPHA = raw_alpha`) blends in sRGB space in Compat |
| `modules/terrain/bb_terrain_foliage.cpp` 68 | `ALBEDO = c.rgb` from a texture | fine if the texture is `source_color` |
