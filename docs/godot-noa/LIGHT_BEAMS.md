# Light beams for spot and omni lights (`LightBeam3D`)

Part of the "volumetric light and fog" plan (see GOD_RAYS.md, stage 3). Goal: a visible light cone for headlights, flashlights and stage lights, and a soft glow around lamps, in all three renderers, usable with one click.

## What Godot has today

Froxel fog (`Environment.volumetric_fog_*`) shows spot-light cones with shadows, but only in Forward+ and only while the fog is on (it then tints the whole scene). Mobile and Compatibility have nothing like it.

## The node

`LightBeam3D` (module `light_beams`) is added as a child of a `SpotLight3D` (cone) or `OmniLight3D` (glow sphere). By default it follows the light: colour, energy, range and angle come from the light, and the beam disappears when the light is hidden or set to energy 0. The light colour is converted from sRGB to linear (as for surfaces) so the cone has the same colour as the light spot on the ground; the beam's own `color` is left unchanged. Without a parent light, its own values apply (`range`, `angle`, `color`, `strength`).

```gdscript
var spot := SpotLight3D.new()
spot.spot_range = 14.0
spot.spot_angle = 24.0
add_child(spot)
spot.add_child(LightBeam3D.new())
```

Settings: `strength`, `color`, `range`, `angle` (0 = from the light), `edge_softness`, `falloff`, `core_size` (sphere), `dust`, `dust_scale`, `dust_speed`, `anisotropy` (brighter when looking into the light), `near_fade` (no glare when the camera is inside the beam), `steps` (quality).

## How it is drawn

A unit shape (cone with its tip at the origin, length 1, radius 1 at the end, or a sphere of radius 1) is stretched to the real size. Back faces are drawn, without depth test, additively. Each pixel computes in the shader the part of its view ray that lies in the shape (closed-form solution for cone and sphere, so also correct from inside), cuts it at the scene depth buffer (a floor or wall ends the ray; what lies behind is not drawn) and marches `steps` steps through it. Per step, density (soft edge, falling off with length), scattering (Henyey-Greenstein with `anisotropy`) and dust (noise in world coordinates that slowly rises) count. The result is added to the image.

Cost depends on the screen area the shape covers (not on the number of lights): a cone filling half the screen costs `steps` texture reads per covered pixel.

## Renderers

Forward+, Mobile and Compatibility (in the cloud test it looks the same in all three). The depth buffer is read with `hint_depth_texture`; the conversion distinguishes Compatibility via `CURRENT_RENDERER`.

## Limits

- Shadows in the beam (`receive_shadows`, default on) exist only in Forward+ and Mobile: there the beam reads the light's shadow map (functions in `SHADOW_LOOKUP.md`), and an object in the cone cuts a dark shaft into it. The light needs `shadow_enabled`. Compatibility cannot read the shadow map and draws the beam without shadows; hard shadows, no blur.
- Transparent objects (glass, particles) are not in the depth buffer: the beam is drawn over them.
- Several beams add up (no sorting needed).

## Test

`tests/light_beams`: a dark hall with a spot (cone), a lamp (sphere) and a pillar. Arguments after `--`: `--nobeam`, `--camera=front|side|inside|under`, `--dust=`, `--strength=`, `--steps=`, `--shadows=0|1`, `--plate` (a plate in the cone), `--off`, `--scale=`, `--time=<n>`, `--out=`. In the cloud test (software Vulkan, 960×540): Forward+, Mobile and Compatibility show the cone the same; outside view, inside view and view from below are correct; a hidden light takes its beam with it. Frame times will come from a PC.
