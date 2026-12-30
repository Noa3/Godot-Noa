# Fog zones (`FogZone3D`)

Part of the "volumetric light and fog" plan (stage 5: easy to use, chosen ahead of finer froxel fog because it works in all renderers).

## What it is for

Fog you can simply place: morning mist over a meadow, dust in a room, haze in a forest, swamp fog. Godot's own fog (`FogVolume` plus `Environment.volumetric_fog_*`) exists only in Forward+, and it tints the whole scene when switched on. A fog zone is a single node that looks the same in Forward+, Mobile and Compatibility and needs no volumetric fog in the environment.

## The node

`FogZone3D` (module `fog_zones`): a box or ellipsoid of size `size`, anywhere, with `preset` for a good start. Choosing a preset copies its values into the properties; the properties are what is saved, and they can be changed freely afterwards.

| Preset | Look |
|---|---|
| Morning Mist | cool, bright, dense near the ground (strong `height_falloff`) |
| Dusty Room | thin, warm, fine dust, glows in sunlight |
| Forest Haze | greenish, medium falloff |
| Swamp | thick, dark green, near the ground, hardly any sun glow |

Other settings: `density` (per metre), `color`, `height_falloff`, `edge_softness`, noise (`noise_amount`, `noise_scale`, `noise_speed`, `wind`), light (`ambient`, `sun_glow`, `anisotropy`), `max_opacity`, `steps`.

```gdscript
var zone := FogZone3D.new()
zone.size = Vector3(40, 6, 40)
zone.preset = FogZone3D.PRESET_MORNING_MIST
add_child(zone)
```

## How it is drawn

As for `LightBeam3D`: the back faces of a unit shape (box from −0.5 to 0.5, or sphere of radius 1) are drawn without depth test, each pixel computes the part of its view ray that lies in the shape (closed-form, also from inside), cuts it at the scene depth buffer and marches `steps` steps. Per step, density counts (soft edge, height falloff, noise in world coordinates that drifts with the wind). Opacity is `1 − exp(−density·path)`, limited by `max_opacity`. The colour is `color · (ambient + sunlight · phase)`: looking towards the sun, the fog glows (Henyey-Greenstein with `anisotropy`). The sun is the brightest visible `DirectionalLight3D` in the world; the search is cached and, without a hit, repeats only every 60 frames. With `sun_glow = 0` it is skipped.

Cost depends on the screen area the zone covers, not on the number of lights.

## Light and shadow in the fog

`receive_light` (default on): the sun and up to `max_lamps` (0 to 4, default 3) omni and spot lights that reach the zone shine in the fog, with the light's colour, energy, range, attenuation and spot cone (`light_glow` scales them). The lights are searched in the tree (those nearest the centre of the zone) and refreshed every 60 frames, their values every frame. Light colours (lamps and sun) are converted from sRGB to linear as the renderer does for surfaces: an orange light stays orange. The fog `color` is still used unchanged, so existing zones look the same.

`receive_shadows` (default on): for each fog step and each light, a shadow ray runs from the point to the light (`shadow_steps` steps; for the sun `shadow_distance` metres long, for a lamp up to the lamp). The ray is projected onto the screen and checked against the depth buffer: if a point of the ray lies up to `shadow_thickness` metres behind a visible surface, the light is blocked. Steps are evenly spaced, and the thickness is at least 1.3 step lengths so thin pillars do not slip through. Walls, pillars and window frames thus cut visible light shafts into the fog, also for coloured lamps. It needs no renderer change and works the same in Forward+, Mobile and Compatibility.

With `use_shadow_maps` (default on; Forward+ and Mobile) the fog reads the lights' **real shadow maps** instead (functions in `SHADOW_LOOKUP.md`): shadows are right also for things outside the image, the camera can turn, and it costs one read per light and fog step instead of `shadow_steps`. Compatibility lacks the functions and always uses the ray through the image (described above).

Cost (ray through the image): fog steps × (1 + lamps) × `shadow_steps` depth reads per pixel (default 24 × 4 × 12 at the maximum). If that is too expensive: lower `shadow_steps`, `steps` or `max_lamps`, or switch `receive_shadows` off (then light without shadows). With both switches off, fog has its own colour as before.

## Limits

- In Compatibility, shadows come from the camera image (see above): what is not in the image casts no shadow into the fog, and a very close thin object can wrongly darken fog behind it (`shadow_thickness`). In Forward+ and Mobile the real shadow maps are read (hard shadows; the sun only within the light's shadow distance).
- Glass and particles are not in the depth buffer: the zone is drawn over them.
- Several zones are layered one over the other, the farther one first (normal sorting of transparent objects by their centre).
- Compatibility computes colours slightly differently: the floor looks brighter there, the fog the same.

## Test

`tests/fog_zones` (also `--scene=hall` = a hall with three windows and a low sun outside, `--light=0|1`, `--shadows=0|1`, `--lamp=0|1|2` = coloured omni/spot lamp, `--shadow_steps=`, `--thick=`, `--dist=`): pillars, a low sun, one zone. Arguments after `--`: `--preset=0..4` (0 = no zone), `--shape=box|sphere`, `--camera=front|inside|side`, `--sun=`, `--density=`, `--scale=`, `--time=<n>`, `--out=`. In the cloud test (software Vulkan and software GL, 960×540): all four presets, Forward+, Mobile and Compatibility, camera in front, inside and at the side, ellipsoid. Frame times will come from a PC.
