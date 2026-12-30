# Atmosphere with multiple scattering (`AtmosphereSkyMaterial`)

A physically based sky: air (Rayleigh), haze (Mie) and ozone, with multiple scattering. Blue at noon, orange in the evening, a dark blue band at dusk. The model follows Hillaire (2020, public paper). No code from another engine is included.

## Use

1. `Environment` > Background `Sky`.
2. Set `Sky.sky_material` to `AtmosphereSkyMaterial`.
3. The sun is the first `DirectionalLight3D` of the scene. Rotate it and the sky changes.

Optional:

- `apply_to_light(light, base_energy)` colours the sunlight the way the atmosphere leaves it at the current sun height (warm in the evening, black below the horizon). Then set `use_light_color = false` so the sky does not use the coloured light twice.
- Distant objects: turn on fog with "Aerial Perspective" in the `Environment`. The fog reads the sky colour; there is no second fog mode.
- Clouds: set `clouds` to a `CloudLayer` (see `CLOUDS.md`); without a layer the shader is unchanged.
- `get_sky_color` and `get_sun_transmittance` return the same values on the CPU, for example for tools or a time-of-day control.

## Behaviour

- Existing projects do not change: nothing is active until the material is assigned to a `Sky`.
- Works in Forward+, Mobile and Compatibility. The Compatibility renderer treats the colour of a sky shader as sRGB, and the material encodes it accordingly. All three renderers show the same picture.
- Cost: one loop with `view_samples` steps (default 24) per sky pixel, plus two small tables (128×32 and 32×32) computed on the CPU. The tables are recomputed only when planet or medium values change, not when the sun rotates. Measured on the author's PC (RTX 3080) against `ProceduralSkyMaterial`: +0.35 ms with a still sun, +0.7 ms with a moving sun.
- Path tracing reads the sky radiance and so uses the same sky automatically. The sun disc and the directional light must not count twice; for the sun disc the `DirectionalLight3D.sky_mode` setting applies as with other skies.

## Removing the module

The code is in `modules/atmosphere`. With `module_atmosphere_enabled=no` it is not in the build. Without the module the class does not exist; other skies keep working.

## Test

Test project `tests/atmosphere`. Arguments: `--sun=<degrees>`, `--pitch=`, `--yaw=`, `--scene` (towers, fog, shadows, `apply_to_light`), `--old` (`PhysicalSkyMaterial`), `--proc` (`ProceduralSkyMaterial`), `--linear`, `--out=`.

Checked with software Vulkan (lavapipe) and software OpenGL: noon, sun at 4° and −4°, a scene with aerial perspective, Forward+, Mobile and Compatibility. Not checked: a real GPU, frame time, a night-sky texture, a large `observer_altitude`.

## Known limits

- No planet seen from outside. Clouds exist as `CloudLayer` (see `CLOUDS.md`).
- In the Compatibility renderer the sky is filtered only in the radiance map, as with any sky shader; very fine colour gradients can look slightly stepped there.
