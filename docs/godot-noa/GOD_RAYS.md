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

Test: `tests/god_rays` (sun low in front of the camera, pillars, floor). Arguments after `--`: `--rays=<strength>`, `--elevation=`, `--azimuth=`, `--yaw=`, `--spread=`, `--reach=`, `--samples=`, `--fade=`, `--manual`, `--night`, `--scale=`, `--time=<n>` (prints the frame time), `--out=`, and for the shadow-map version `--shadow`, `--sdist=`, `--ssamples=`, `--down=`, `--aniso=`, `--taa`, scenes `--slats`, `--side`, `--hut` (a closed hut with a window, use `--azimuth=90 --yaw=-50`: the sun is hidden and the light falls through the window, which only the shadow-map version can show), and `--seq=<n> --turn=<deg>` (saves a sequence for a flicker measurement), `--passes=<n>` (GPU time per pass).

### Limits

- It is an image effect: it does not light fog in the air and does not know the shapes of clouds. For rays through a window into a dusty room, `volumetric_fog` with a light that casts shadows (Forward+) is the right way.
- The sun has to be in front of the camera. Looking away shows no rays.
- Things in the image that exist only in the colour image (glass, particles) block nothing: only the depth buffer counts.
- Only one ray origin (one sun). More lights come with stage 3.
- Orthogonal cameras: the effect assumes a perspective camera.
- Compatibility renderer: not yet (stage 2).
- Clouds: the rays only see whether there is sky, not how bright it is. Rays through gaps in the clouds will follow with the cloud topic.

### Cost: the shafts are blended, not composed

Both versions add the shafts to the image by **additive blending in a full-screen raster pass**: the colour image is not read and not copied, and pixels without light are not drawn. Earlier, the shafts were added by a compute pass that read the whole image and wrote a second image, which then had to be copied back, which is three full-size trips of the image through memory and dominated the cost on a GPU without its own memory (about 3.5 ms at 1080p on an AMD iGPU, however cheap the march was). Now the full-size part is one write. If other post-processing effects are active, the blend goes onto whichever image the chain is on at that point.

Every pass is marked with a GPU timestamp (`God rays: march`, `smooth`, `blend`); `tests/god_rays` prints them with `--passes=<n>` (real GPU needed).

Quality levels (`RenderQuality`, when the render_quality module is there): **Low** switches the shafts off, **Medium** uses the cheap setting (`samples` at most 24; with the shadow map `shadow_samples` at most 12 and `shadow_downscale` at least 4), **High** and **Ultra** use what is set, **Custom** changes nothing.

### Shadow-map version (`use_shadow_map`, off by default)

The picture-based rays only see sky and objects on the screen. With `use_shadow_map = true` the shafts follow the real shadow of the sun (Forward+ and Mobile):

1. **March** (reduced size, `shadow_downscale` pixels per side, default 2): for every block the shader marches from the camera to the surface in the middle of the block (in front of the sky: to `shadow_distance`, default 100 m) with `shadow_samples` (default 24) steps. Every step asks the shadow map of the sun (the same cascades, bias and fade the scene shaders use) whether the point is lit. The air dims the light behind it, so the steps are not equal in length: they are spread evenly over the *fraction of the light that is scattered* (a stratified sample of the exponential falloff of `fade_distance`), so every step has the same weight and the near part, where the shadows matter most, gets most of the steps. The sum is `1 - exp(-distance / fade_distance)` when nothing is in shadow. Every pixel starts at a different offset (a 4x4 block takes sixteen ordered offsets plus a little noise; static, so no flicker). With temporal anti-aliasing on, the offset also changes every frame and the anti-aliasing averages it away. Writes the light and the depth the ray ended at.
2. **Smooth** (reduced size): a 5x5 filter with the weights (1 2 2 2 1) per axis (a box four wide convolved with a box two wide, which has no response at the period of the 4x4 offset pattern) and with depth weights, so shafts do not bleed over edges. At reduced size this costs little.
3. **Blend** (full size, see below): the four nearest smoothed results are weighted by distance and by how close their depth is to the depth of this pixel (bilateral upsample), multiplied by a phase function of the angle between the view and the sun, tinted and added. The phase is Henyey-Greenstein (`shadow_anisotropy`, default 0.6) divided by its value toward the sun, so that `strength` keeps its meaning, mixed with 25 % of light that scatters evenly, so that shafts also show with the sun off the screen or hidden.

Data: the list of directional lights and the directional shadow atlas that the renderer uploaded for this render (`LightStorage`), bound by the module's compute pass; no engine change, no copy of the shadow maps. The shader finds the light that points at the sun by direction. Every step is one shadow lookup per pixel of the reduced image: on weak devices use `shadow_downscale = 4` and fewer samples (24 samples at quarter size are 1.5 lookups per screen pixel).

Falls back to the picture-based rays when: the setting is off, the sun is not a light that casts shadows, the scene has no directional shadow this frame, or the view is stereo (VR). With a manual `sun_direction` the light with that direction is used; without one the air is lit everywhere (haze without shafts).

Compatibility renderer and Web: not possible at a sensible cost. Compatibility has no compositor effects, and spatial shaders cannot read the shadow map of a directional light there. The web export uses the Compatibility renderer, and the module is not built without the RenderingDevice.

### Measurements on the PC (1080p, cost over "no effect")

| | AMD iGPU, Forward+ | AMD iGPU, Mobile | RTX 5090 |
|---|---|---|---|
| Screen-space rays (default) | +5.0 ms | +4.9 ms | |
| Shadow map, default (`shadow_downscale` 2, 24 steps) | +4.3 ms | +4.3 ms | about +0.04 ms |
| Shadow map, cheap (`shadow_downscale` 4, 12 steps) | +1.57 ms | +1.54 ms | about +0.02 ms |

Before the shafts were blended (composite of the whole image) the same settings cost +5.8 (screen-space), +6.0 (shadow map, default) and +3.7 ms (shadow map, cheap) on the iGPU. Per pass on the iGPU at the default shadow-map setting: march 2.81 ms, smooth 0.48 ms, blend 1.00 ms (`tests/god_rays --passes=<n>`).

Advice: on weak GPUs (integrated graphics, phones) use the shadow-map version with `shadow_downscale = 4` and `shadow_samples = 12`; it is cheaper than the screen-space rays and shows real shadows. The march is the largest part, so the steps and the downscale are the settings that matter. The `Medium` quality level sets exactly this, `Low` switches the shafts off. On a fast GPU the cost is negligible at any setting.

### Measurements (cloud, software Vulkan lavapipe, 960×540)

Forward+ and Mobile give almost the same image (mean difference 2 of 255); the manual sun vector shows the same as the light (difference 1). With energy 0 the rays disappear. Frame times on software Vulkan say little; measure them on the PC (`--time=300`, with and without `--rays`, also with `--samples=24` and `--scale=0.5`).
