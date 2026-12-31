# Volumetric clouds and cloud shadows (`CloudLayer`, `CloudShadows3D`)

Clouds for the atmosphere sky (`AtmosphereSkyMaterial`): a cloud layer that the sky shader marches through and lights with the sun and the sky, plus cloud shadows on the ground. No third-party engine code is included; the methods (Perlin and Worley noise, stepwise density integration, several octaves of scattered light, half resolution) are publicly described.

## Usage

1. Set up the sky as in `ATMOSPHERE.md` (a `Sky` with `AtmosphereSkyMaterial`).
2. Set `clouds` on the material to a new `CloudLayer`. Without a layer there are no clouds and no cloud code in the shader.
3. Shadows (optional): add a `CloudShadows3D` node as a child of the sun (`DirectionalLight3D`) and set its `clouds` to the same layer.
4. Weather (optional): set `SurfaceWeather.clouds` to the same layer. `wetness` and `snow` then raise the layer's `weather_boost` (more coverage, denser, darker).

Main `CloudLayer` settings:

| Setting | Effect |
| --- | --- |
| `coverage` | Share of the sky that is covered (0 clear, 1 overcast) |
| `density`, `detail` | How dense and how frayed the clouds are |
| `base_altitude`, `thickness` | Height of the underside and thickness of the layer (km) |
| `scale`, `coverage_scale` | Size of one cloud and of the pattern of clouds and gaps (km) |
| `ambient`, `silver` | Sky light inside the clouds, bright rim in front of the sun |
| `wind_direction`, `wind_speed`, `update_interval` | Wind movement (m/s); `update_interval` = 0 freezes the clouds |
| `follow_camera` | Clouds stand in the world (parallax) instead of following the camera |
| `quality` | Low, Medium, High, Ultra (see below) |
| `weather_boost` | 0 to 1, set by the weather |

## Quality levels

| Level | Resolution | Steps (view / light) | Detail |
| --- | --- | --- | --- |
| Low | quarter of the sky pixels | 16 / 3 | no |
| Medium (default) | half | 24 / 4 | yes |
| High | half | 40 / 5 | yes |
| Ultra | full | 64 / 6 | yes |

The sky's reflection map always gets a cheap version (at most 12 steps, 2 light steps, no detail). The Compatibility renderer has no half-resolution sky pass and always renders at full resolution.

## Behaviour and cost

- Off while `clouds` is empty: the sky shader is then the same text as before (no cloud code, no extra textures).
- One-time setup on first use: a 64³ shape texture and a 256² coverage texture are generated on the CPU (about 1 to 2 seconds in a debug build; the textures are always the same) and shared.
- Wind: an idle callback moves the clouds every `update_interval` seconds (0.1 s). Every move invalidates the sky reflection map; Godot spreads the update over several frames. `TIME` is not used (it would redraw every frame). Nothing moves in the editor.
- Geometry: clouds lie in a spherical shell around the planet (like the atmosphere). Rays that hit the ground see no clouds. Distant clouds are dimmed by the air (the atmosphere's transmittance table) and fade into haze; `max_distance` limits the length.
- Below `quality` Ultra, the sky shader draws the clouds into a half-size (Low: quarter-size) buffer and composites them over the sky at full size.
- **Renderer fix:** the half- and quarter-resolution sky buffers applied the environment's brightness factor (`background_energy_multiplier`) twice. That was a bug in `sky.glsl` (also affecting custom shaders using `HALF_RES_COLOR`) and is fixed; alpha is also no longer divided by the exposure factor. Measured: half against full resolution at energy 0.5 differed by 3.9 levels before, 1.0 now.
- Cloud shadows: a `Decal` around the camera (default 600 m, 64×64 texels), recomputed on the CPU every 0.25 s when needed (wind, sun, camera): one light ray per texel to the sun through the cloud layer. Cost per frame: one decal; on the CPU 4096 rays of 8 steps each per update. The decal darkens surface colour, so sky light is dimmed slightly too; `strength` 0.7 is therefore moderate. Below about 10° sun elevation the shadow fades out.
- Path tracer: not adapted. The clouds are part of the sky and are read like any sky; the cloud-shadow decal is not drawn by the path tracer.

## Removing the module

The clouds are part of `modules/atmosphere` (`module_atmosphere_enabled=no` removes them together with the sky). A project that uses no `CloudLayer` and no `CloudShadows3D` gets nothing of the clouds: the classes appear only in the module's class list (slim export drops the module when nothing uses it).

## Test

- Unit tests: `./bin/godot... --test --test-case="*Cloud*,*AtmosphereSky*"` (7 cases: noise repeats and is evenly distributed; more `coverage` = more sky covered; light transmission lies in 0..1; wind carries the density exactly; weather boost; quality levels; the sky shader changes with `clouds` and quality).
- Test project `tests/clouds`. Arguments: `--sun=`, `--pitch=`, `--yaw=`, `--coverage=`, `--density=`, `--detail=`, `--quality=0..3`, `--boost=`, `--time=<s>` and `--windspeed=`, `--live`, `--noclouds`, `--ground`, `--shadows`, `--sphere`, `--energy=`, `--cscale=`, `--scale=`, `--check`, `--dumpcover=<file>`, `--out=`.
- Measured in the cloud (software Vulkan lavapipe and software OpenGL, 960×540):
  - Forward+, Mobile and Compatibility show the same image (mean 132.88 / 132.50 / 132.87).
  - Sky against CPU (`get_cover_in_direction`, Ultra, 660 sample points around the clouds): 94 % agreement; where there is no cloud, the image equals the sky without clouds exactly.
  - Shadows against CPU (`--check`: view from above, ground, Pearson correlation between image brightness and `get_shadow_at`): 0.99.
  - Half against full resolution: mean difference 0.5 to 1.0 levels (energy 1, 0.5 and 2).
  - Wind: after `--time=600` at 10 m/s (6 km) the image changes clearly (difference 18.8); without wind not at all (0.0); in a running game (`--live`) the clouds drift on their own.
  - Reflection: a mirror sphere shows the clouds.
- Not checked: a real GPU and frame time (software Vulkan), VR (multiview), very large `observer_altitude` (an observer above the layer sees no clouds), comparison with a space view.

## Known limits

- The observer must be below or inside the cloud layer; above it no clouds are drawn.
- The clouds are part of the sky and lie behind everything in the image; an aircraft inside the clouds does not see them in front of it.
- Sky light inside the clouds is an approximation from the atmosphere's multiple-scattering table.
- Cloud shadows show no light shafts (god rays) and apply only around the camera.
- The step jitter is a fixed pattern (no flicker, but visibly grainy at Low). There is no temporal smoothing (TAA).
