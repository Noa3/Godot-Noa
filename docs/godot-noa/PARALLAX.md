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
