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

**Cost.** Per pixel of a material with the switch on: one read to find the start depth plus up to `steps` reads. The PC measurement of PR 1209 (full-screen brick wall, 1080p, GPU ms, off / 8 / 16 steps): RTX 5090 Forward+ 0.117 / 0.129 / 0.135, Mobile 0.047 / 0.071 / 0.087; AMD iGPU Forward+ 7.92 / 10.16 / 11.87, Mobile 3.85 / 5.48 / 6.79. That is cheap on a strong card and noticeable on a weak one. PC result of the follow-up (global switch and early outs, same wall and resolution, both GPUs): with the global switch off, by setting, by `set_heightmap_self_shadow_allowed(false)` or by quality level Low, the picture equals "off" exactly and the frame time is the "off" time. The early outs do not lower the worst case, a fully lit wall that fills the screen: on the AMD iGPU it stays at about +2.2 ms in Forward+ and +1.6 ms in Mobile (8 steps). They help where the march is short or not needed (far away, facing away from the sun, ridge tops), not there.

**Advice.** Leave `heightmap_self_shadow` off by default (it is), switch it on for the selected materials that fill a large part of the screen and show deep relief (walls, cliffs, floors close to the camera), and on weak GPUs keep the quality level at Low or set `rendering/textures/height_map/self_shadow_allowed` to false. 8 steps are enough, 16 looks almost the same and costs more. On a strong card (RTX 5090: +0.012 ms Forward+, +0.024 ms Mobile for 8 steps at 1080p) it can stay on for all height mapped materials. The next two sections describe the global switch and the early outs.

**Global switch.** Project setting `rendering/textures/height_map/self_shadow_allowed` (default on) and `BaseMaterial3D.set_heightmap_self_shadow_allowed(bool)` are two switches, and the effect runs only when both allow it. With the global switch off no material compiles the march: the material key bit is false, so the material shares the shader of a material that never asked for it, and the cost is exactly the cost of "off" (no uniform branch, no extra registers). Both can change at run time: the materials that use the effect rebuild their shader at the start of the next frame (asynchronous shader build applies, so there can be a short compile pause). The automatic graphics level uses the second switch: `RenderQuality` level **Low** turns the effect off for all materials (`Preset.allow_heightmap_self_shadow`), Medium and up allow it, and `LEVEL_CUSTOM` leaves it to the project setting. So `auto_level` and its step-down give weak devices the "off" cost without the game doing anything.

**Early outs and distance fade** (in the generated march, no setting, no change near the camera):

- The surface faces away from the sun (`sun_ts.z <= 0.02`, the tangent space light direction): no march. It gets no direct light from that sun anyway.
- The hit point is at the top of the height map (start depth 0): no march, nothing can shade it.
- No sun (`SUN_DIRECTION` zero): no march (was already so).
- The march length in pixels is `length(sun_step_uv) * start_depth / pixel_in_uv`. Up to 0.5 pixels: no march. The number of steps is `min(steps, ceil(march_px))`, because more steps than pixels covered add nothing, and between 0.5 and 2 pixels the shadow fades out (`smoothstep`), so grooves smaller than a pixel neither cost nor flicker. Near the camera the march covers many pixels and the picture is the same as before (test: groove foot 0.682 to 0.333, profile identical to the table above).
- Not possible: skipping pixels "already in full shadow". The material shader runs before the light loop and does not see the shadow map of the sun, so it cannot know. Only the height map's own shadow is used.

Test (`--toggle`, `--allow`, `--psetting`, `--level`, `--dist`), cloud: with the global switch off (API, project setting or level Low) the "on" picture equals the "off" picture (0.00000) in Forward+, Mobile and Compatibility; switching it off and on again at run time returns the off and on pictures exactly (0.00000, both switches). Level High keeps the effect (0.033 mean difference, same as the plain run). With the camera moved away (distance 60, 150) the shadow shrinks with the stripes and the difference to off goes to 0.0034 and 0.0004; at distance 400 (grooves below a pixel) it is 0.00000. No GPU time in the cloud; the GPU numbers come from the PC run.

**Limits.** Sun only (first directional light), no self-shadow for point or spot lights. The shadow is cast inside the relief only, not onto other objects and not from them (the light's own shadow map does that). The relief height in the shadow uses the same scale as the parallax (`heightmap_scale`), with the light ray slope divided by the light's height above the surface (limited to a 0.2 minimum), so at a low sun the shadows get long and need more steps.
