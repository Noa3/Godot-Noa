# Height maps (parallax) in BaseMaterial3D

Ideas taken from the surface detail article in the krupitskas GPU Etudes review (no code copied). Test project: `tests/parallax_derivatives`.

## Step 1: derivatives of the offset UV

**Finding.** The height map code of `BaseMaterial3D` moves `base_uv` per pixel and then reads every texture (albedo, normal, roughness, ...) with `texture(..., base_uv)`. The hardware takes the mip level from the screen space derivatives of that moved UV. Wherever the offset jumps (the edge of a raised brick, any step in the height map) the derivative jumps with it, and the pixel on the step gets a wrong mip level: ragged edges and one pixel wide seams that shimmer when the camera moves. The reads inside the search loop (`deep parallax`) have a second problem: the loop runs a different number of times in the pixels of one 2x2 quad, and derivatives are not defined in such control flow.

**Measurement** (`tests/parallax_derivatives`, cloud, software Vulkan, Forward+, plane with a brick height map at 72 degrees from the normal, height scale 6, deep parallax 8 to 32 layers, checker albedo with 32 or 64 texel squares). The stock material is compared with a reference that renders the same shader at 4 x 4 samples per pixel and averages:

| Checker | Pixels with error > 0.3, stock | with the fix | Pixels with error > 0.5, stock | with the fix |
|---|---|---|---|---|
| 32 texels | 3714 | 2384 | 467 | 250 |
| 64 texels | 3131 | 2094 | 558 | 348 |

The remaining error is aliasing at one sample per pixel, which the fix cannot remove. The crops in the thread show the ragged dots along the checker edges in the stock picture and clean edges with the fix. A real GPU may treat the loop derivatives differently from the software rasterizer, but the jump at the steps comes from the offset itself and is the same everywhere.

**Fix.** Project setting `rendering/textures/height_map/explicit_derivatives`, default **off** (existing projects look the same), **on** for new projects, restart needed. With it, a material that has a height map takes `dFdx/dFdy` of the UV once, before the offset, and every `texture()` read of the generated shader (the loop reads included) becomes `textureGrad()` with those derivatives. The alpha antialiasing width `fwidth(base_uv)` uses them too. The rewrite is done on the generated shader text, only for materials that have a height map, so all other materials get the same shader as before, with no extra cost and no extra variant. Works in Forward+, Mobile and Compatibility (`textureGrad` is part of GLSL ES 3.0).

**Check.** Setting on: the real material matches a hand written `textureGrad` copy of the shader to 0.0000 in Forward+, Mobile and Compatibility; setting off: matches the hand written copy of the old code to 0.00001.

Run: `godot --path tests/parallax_derivatives --rendering-method forward_plus -- --check=6 --out=/tmp/pd` (option `--check=<log2 of the checker square in texels>`, `--tilt=<degrees>`, `--scale=<height scale>`, `--deep=0|1`), with the setting under `[rendering]` in `project.godot`.

## Step 2: self-shadowing of a height map (per material, sun only)

`BaseMaterial3D.heightmap_self_shadow` (default **off**), `heightmap_self_shadow_steps` (1 to 32, default 8) and `heightmap_self_shadow_strength` (0 to 1, default 1), next to the height map properties. Only visible once the switch is on.

**What it does.** After the parallax search has found the surface that is drawn, a ray goes from that point towards the first directional light through the height map, one texture read per step, rising from the surface depth to the top of the relief. Where the height map is higher than the ray, the light is darkened, softly: the shadow grows with the height the blocker reaches over the ray, relative to its distance (a penumbra that widens away from the surface). Only that one light is darkened (its diffuse and specular); ambient light, probes and all other lights stay as they are. The sun direction is taken in tangent space with the same basis as the parallax code, so it follows `heightmap_flip_tangent` and `heightmap_flip_binormal`. A light below the horizon of the surface, or no directional light at all, gives no shadow.

**How it reaches the light (new shader built-ins).** A fragment shader cannot see the lights, so there are two new built-ins for spatial shaders, usable in any `ShaderMaterial` too:

- `SUN_DIRECTION` (`vec3`, read only): direction of the first directional light in view space, pointing to the light; zero if there is none.
- `SUN_SHADOW` (`float`, default 1): a factor that multiplies the shadow of that one light. The fragment shader writes it, the light loop reads it.

"First directional light" is light 0 of the directional light array in Forward+ and Mobile. In Compatibility it is light 0 of the base pass if there is a directional light without shadows, else the shadowed light of the pass that is being drawn (every shadow casting directional light has a pass of its own there). The path tracer and the ray tracer define `SUN_DIRECTION` as zero and ignore `SUN_SHADOW`, because they light with real rays. Both built-ins are only compiled in when a shader uses them (`SUN_DIRECTION_USED`, `SUN_SHADOW_USED`), so no existing shader changes, and the generated code of a height mapped material only contains the march when the switch is on (its own material key bit, so a material without it shares the old shader).

**Measurement** (`tests/parallax_self_shadow`, cloud, software Vulkan; height map of 8 ridges and grooves seen from straight above, sun from +X at 50 degrees, scale 6, 8 steps, luminance over one stripe period in 16 bins, ridge = bins 0 to 7, groove = bins 8 to 15, the foot of the next ridge is on the right):

| | ridge top | groove, sunlit part | groove, shadowed foot of the next ridge |
|---|---|---|---|
| Forward+ off | 0.906 | 0.906 | 0.906 |
| Forward+ on | 0.906 | 0.906 to 0.895 | 0.73, 0.42, then 0.333 (= ambient only) |
| Mobile on | 0.906 | 0.906 to 0.895 | 0.73, 0.42, then 0.333 |

With energy 0.7 (no saturation): Forward+ 0.682 -> 0.333, Mobile and Compatibility 0.678 -> 0.333, same shape in all three, also in Compatibility with a shadow casting sun (0.941 -> 0.333 in the fully shadowed part, its own pass). Sun from -X mirrors the picture. No sun, a point light, stripes along the sun direction: no difference to off (0.00000). Strength 0.5 and 4 steps: shadow half as dark and a little coarser. With `rendering/textures/height_map/explicit_derivatives` on, all three renderers still give the same result.

Run: `godot --path tests/parallax_self_shadow --rendering-method forward_plus -- [--elev=50] [--steps=8] [--strength=1] [--scale=6] [--sun=-1] [--tilt=0] [--bricks] [--stripes-v] [--nosun] [--point] [--shadow] [--energy=1.5] [--out=/tmp/pss]`; it writes `_off.png` and `_on.png`.

**Cost.** Not measurable in the cloud (no GPU). Per pixel of a material with the switch on: one read to find the start depth plus `steps` reads, in a loop with a fixed count. Materials that leave it off pay nothing, and shaders that do not use `SUN_*` compile as before.

**Limits.** Sun only (first directional light), no self-shadow for point or spot lights. The shadow is cast inside the relief only, not onto other objects and not from them (the light's own shadow map does that). The relief height in the shadow uses the same scale as the parallax (`heightmap_scale`), with the light ray slope divided by the light's height above the surface (limited to a 0.2 minimum), so at a low sun the shadows get long and need more steps.
