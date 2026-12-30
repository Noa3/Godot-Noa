# Reflection probe: filtering of the coarser levels

Trigger: at roughness 1.0 the probe on a real GPU (RTX 3080) delivers only the ceiling's brightness over the whole floor (0.105 for ceiling 0.1), while in software (lavapipe) about 10 % more from the side walls arrives (0.191). See [REFLECTION_PROBE_ROUGHNESS.md](REFLECTION_PROBE_ROUGHNESS.md).

## How the probe filters (source code)

- `UPDATE_ALWAYS`: one compute pass, `octmap_filter.glsl` (fast filter after Activision, 8 samples, 32 with `rendering/reflections/sky_reflections/fast_filter_high_quality`). It reads the reduced octmap (160 × 160, 5 mips) and writes atlas mips 1 to 6. The coefficient table has only levels up to 5 (`min(mip_level, 5)`), and in the non-high-quality variant a "hack" is added: `sample_level += mip/5`.
- `UPDATE_ONCE`: one pass `octmap_roughness.glsl` per level with GGX importance sampling, `sample_count = min(ggx_samples, 64)`.
- Lookup (`reflection_process`): `lod = sqrt(roughness) * 6`; level m is filtered with alpha (m/6)², read at `sqrt(r)·6`, so the level's alpha equals the material roughness r. Forward+ first blends `ref_vec` towards the normal with weight roughness⁴.
- Both paths, format (RGBA16F or RGB10_A2), raster or compute variant and device are sources of differences. The raster path is taken only if the render buffers cannot be storage images or the octmap format is unsupported; the cloud and the PC both take the compute path (by source code).

## Measurement: `tests/probe_filter`

A probe in the middle of a closed room without box projection, six walls with known, different brightness (+x 0.5, −x 1.0, +y 0.1, −y 0.3, +z 0.7, −z 0.2), eight slanted metal surfaces (camera far away, each surface looks in a different direction). Reference: importance sampling with GGX alpha equal to roughness around R = N = V, weight N·L, R first blended with roughness⁴ towards the normal, engine and reference normalised to the room with all walls 1.0. Output: error (mean deviation) per roughness and in total; with `--raw` the raw values of the first surface (it looks straight up, so it gets the ceiling).

Cloud (software Vulkan, Forward+, error against this reference):

| Mode | Roughness 0.3 / 0.6 / 0.8 / 1.0 | total |
|---|---|---|
| `--mode=always` (fast filter) | 0.081 / 0.078 / 0.073 / 0.044 | 0.069 (run with other roughness values: 0.063) |
| `--mode=always` with `fast_filter_high_quality` | | 0.037 |
| `--mode=once` (importance sampling) | 0.073 / 0.038 / 0.026 / 0.053 | 0.047 (0.046) |
| Mobile, `--mode=always` | | 0.074 |

Raw values of the first surface (room, roughness 0.5 / 0.8 / 0.9 to 1.0): always 0.672 / 0.337 / 0.168, once 0.651 / 0.309 / 0.150 (at 1.0 0.147). From roughness 0.9 the values are constant, because levels 5 and 6 are already equally flat at that spot.

Result in the cloud: in software the probe filters as wide as intended (middle of the room: ceiling plus back wall 83 % by Monte Carlo, measured about 90 %); neither the fast filter nor importance sampling is strongly too narrow there.

PC (RTX 3080, Forward+, roughness 0.5 / 0.8 / 0.9 / 1.0): `always` error 0.0753 / 0.0726 / 0.0600 / 0.0442, total 0.0630; `once` 0.0512 / 0.0244 / 0.0403 / 0.0525, total 0.0421. Raw values room `always` 0.6724 / 0.3372 / 0.1683 / 0.1683, `once` 0.6514 / 0.3095 / 0.1500 / 0.1470, white 1.000 / 0.5271 / 0.2664 / 0.2664. This is the same as in the cloud to the fourth digit: **the probe's filtering is not too narrow on the GPU**, and the coarsest level is the same on both devices. This is why the engine is not changed by this work.

The discrepancy from `tests/probe_roughness` (PC 0.093 to 0.105, cloud 0.191 at roughness 1.0) had a different cause than the filter: **box projection divided by 0 at roughness 1.0 and produced NaN**. PC measurement for this (`always`, raw values x = −4.5 to 4.0): roughness 0.9 gives 0.815 0.440 0.271 0.105 0.093 0.091 0.086, 0.995 gives 0.483 0.388 0.215 0.091 0.091 0.093 0.089, 1.0 gives 0.093 everywhere; `once` and `--nobox` show the same pattern, `--frames=120` changes nothing. Up to 0.995 the PC agrees with the cloud; only exactly 1.0 differs. The explanation and the fix are in [BOX_PROJECTION_AXIS.md](BOX_PROJECTION_AXIS.md) (PR 406). The filter levels themselves are the same on both devices. PC result after the fix (PR 406, Forward+): roughness 1.0 gives 0.494 / 0.219 / 0.096 / 0.144, `axis_aligned max_diff` 0.0007 ok, roughness 0.3 and 0.6 unchanged, total error 0.0938 (Mobile 0.1154).

The measurements with `tests/probe_roughness` at roughness 1.0 in [REFLECTION_PROBE_ROUGHNESS.md](REFLECTION_PROBE_ROUGHNESS.md) are therefore meaningful only up to 0.995; this does not hold for the value at exactly 1.0 until PR 406 is in.
