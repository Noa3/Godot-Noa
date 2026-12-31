# Volumetric light and fog: god rays and plan

Goal: rays of light and fog that can be added to a scene, in 3D and later in 2D, with simple controls. Everything can be switched off, a game without these effects does not contain their code, and existing projects look the same.

Sources: public publications and documentation on screen-space light shafts (radial blur towards the sun, contributions in GPU Gems 3, chapter 13) and on froxel fog (Wronski 2014, Hillaire 2015). No Unity or Unreal code.

## What Godot has today (checked against the code, 4.9-dev)

| Building block | State |
|---|---|
| `Environment.volumetric_fog_*` | Froxel fog (voxels in the view frustum), Forward+ only. Lights that cast shadows produce light shafts in the fog. Coarse (the resolution is in the froxel count), can flicker when moving, `temporal_reproject` is a compromise between flicker and ghosting. |
| `FogVolume` | Local fog areas (box, ellipsoid, cone, cylinder, global) with their own material, Forward+ only. |
| Mobile, Compatibility | No volumetric fog, no FogVolumes. Only the simple depth fog (`fog_*`). |
| 2D | Nothing comparable. `Light2D` with `PointLight2D`/`DirectionalLight2D` and `LightOccluder2D` for shadows. |

## Plan

1. **God rays from the sun in screen space** (this PR, `PostProcessGodRays`, module `post_process`): runs in Forward+ and Mobile, needs neither volumetric fog nor shadow maps.
2. Compatibility renderer (web, weak hardware): the same rays as a raster variant, because there are no compositor effects there.
3. Light cones of single spot and omni lights (headlight, lantern) with shadows, as far as it goes without froxels.
4. Better volumetric fog in Forward+: sharper rays, less flicker, sensible presets per quality level.
5. Easy to use: ready-made presets (morning mist, dusty room, forest) and local fog areas that are easy to place.
6. 2D: light shafts and fog that react to `Light2D` and occluders (to be agreed with the thread "2D at Unity level").

Coordination with other areas: effects that post-process the image belong in `post_process` (here); atmosphere, clouds, cloud shadows and weather live in the modules `atmosphere` and `weather` (the rays should later match the cloud shadows); quality levels and templates are done by the graphics thread.

## Stage 1: `PostProcessGodRays`

An effect in the `PostProcessProfile` like vignette or film grain, so it works through a `PostProcessVolume3D` (global or an area with blending, priority, weight).

Flow (two compute passes, before tonemapping):

1. **Rays** (half the image size): for every pixel the shader walks across the screen towards the sun (`samples` steps, `reach` is the fraction of the way, every pixel starts slightly offset, without flicker over time). At each step it counts how much sky is visible (depth buffer: nothing drawn = sky), weighted by how close the direction is to the sun (`spread` in degrees). Whatever stands between the pixel and the sun takes the light away from the pixel and so casts a ray. Outside the image, sky is assumed.
2. **Apply** (full size): the result is scaled up with a bilinear filter, tinted with `tint` and the colour of the sun, faded with the distance to the pixel (`fade_distance`: a pixel right in front of the camera has hardly any air in front of it) and added to the image.

By default the sun is the brightest visible `DirectionalLight3D` in the world of the camera (cached; a search without a result is repeated only every 60 frames). Its colour tints the rays, its energy up to 1 fades them (evening, night). Alternatively set `use_directional_light = false` and set `sun_direction` yourself. When the camera turns to the side, the rays fade out (at 90° to the sun they are gone).

Off while no volume with the effect reaches the camera or `intensity`/`strength` is 0 (then no pass runs). With `module_post_process_enabled=no` everything is gone from the build.

```gdscript
var rays := PostProcessGodRays.new()
rays.strength = 0.5
var profile := PostProcessProfile.new()
profile.add_override(rays)
var volume := PostProcessVolume3D.new()
volume.profile = profile
add_child(volume)
```

Test: `tests/god_rays` (sun low in front of the camera, pillars, floor). Arguments after `--`: `--rays=<strength>`, `--elevation=`, `--azimuth=`, `--yaw=`, `--spread=`, `--reach=`, `--samples=`, `--fade=`, `--manual`, `--night`, `--scale=`, `--time=<n>` (prints the frame time), `--out=`.

### Limits

- It is an image effect: it does not light fog in the air and does not know the shapes of clouds. For rays through a window into a dusty room, `volumetric_fog` with a light that casts shadows (Forward+) is the right way.
- The sun has to be in front of the camera. Looking away shows no rays.
- Things in the image that exist only in the colour image (glass, particles) block nothing: only the depth buffer counts.
- Only one ray origin (one sun). More lights come with stage 3.
- Orthogonal cameras: the effect assumes a perspective camera.
- Compatibility renderer: not yet (stage 2).
- Clouds: the rays only see whether there is sky, not how bright it is. Rays through gaps in the clouds will follow with the cloud topic.

### Measurements (cloud, software Vulkan lavapipe, 960×540)

Forward+ and Mobile give almost the same image (mean difference 2 of 255); the manual sun vector shows the same as the light (difference 1). With energy 0 the rays disappear. Frame times on software Vulkan say little; measure them on the PC (`--time=300`, with and without `--rays`, also with `--samples=24` and `--scale=0.5`).
