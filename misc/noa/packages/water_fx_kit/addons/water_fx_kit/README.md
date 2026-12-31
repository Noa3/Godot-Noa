# Water FX Kit

An optional package of GodotN: nothing is installed into a project until you pick it in the package manager. Extra effects for the `BBWater` node (module water): caustics on the floor and spray, foam and wet rock at the shore.

## Caustics: `WaterCaustics3D`

Waves focus sunlight into bright, slowly moving lines on the floor under the water. Add a `WaterCaustics3D` node as a child of the `BBWater` node, and make sure there is a `DirectionalLight3D` (the sun) in the scene. Nothing else is needed: the node follows the camera, reads the waves and the sun, and draws the light pattern on the floor under the water.

**How it works.** Every few frames a compute shader follows beams from the sun: each beam is bent at the wave surface (Snell's law), falls to the floor and adds its light to the cells it lands in. The same beams through flat water give a reference, and the map holds the ratio of the two, so a sloped floor or the grid of beams leaves no pattern of its own. Where waves squeeze the beams together the ratio rises, where they spread them it falls. Floor heights come from a coarse grid of downward physics rays. A compositor effect then multiplies the floor's lit colour by that ratio, below the water level, before the water copies the screen for its refraction, so the pattern is also seen through the water. The beams use the same normal that `BBWater` draws, including its small ripples, so the lines are as fine as the surface looks.

Caustics only move light: the floor is brighter in the lines and darker between them, and the mean brightness stays the same (the tests check that it changes by less than 6 %). `strength` 1 is the physical ratio; the pattern fades with depth and in shadow.

Because the effect multiplies the colour the scene has already lit, a dark floor shows weak lines and a floor in shadow stays dark. For objects in the way of the sun there is also a short test against the depth buffer (`occlusion`): the lines vanish where something on the screen is between the floor and the sun.

| Property | Meaning |
| --- | --- |
| `water`, `sun`, `target` | The `BBWater` node, the light and what the window follows. Empty: parent, first `DirectionalLight3D`, current camera. |
| `window_size` | Metres around the target that get caustics (default 30). Quality sets the map size, so a larger window means coarser lines: at 30 m a cell is 23 cm on Low, 16 cm on Medium, 9 cm on High and 6 cm on Ultra. |
| `quality` | Low to Ultra: map 128, 192, 320, 512 cells per side, an update every 4, 3, 2, 1 frames. |
| `strength`, `tint` | How much the floor is modulated (1 = physical, 0 = off) and the colour of the change. |
| `softness` | Widens the sun's disc. 1 is the real sun (thin, flickering lines), 3 (default) is softer. |
| `fade_depth` | Depth in metres at which the lines have faded to a third. |
| `default_floor_depth`, `ground_mask` | Depth where no ray finds a floor, and the physics layers that count as floor. |
| `occlusion`, `occlusion_reach` | Hides the lines under things the screen shows between floor and sun. |
| `attach_to_camera` | Adds the effect to the compositor of the current camera. Off: call `get_effect()` and place it yourself. |

## Shore: `WaterShore3D`

Spray, foam and bubbles where waves hit rocks, walls and the beach, and rock that stays wet for a while. Add a `WaterShore3D` node as a child of the `BBWater` node. It is off for everything that has no node.

**How it works.** Physics rays around the target (vertical rays for ground, short horizontal rays along the water level for walls) find the *sites*: points where ground meets the band the waves reach. The scan runs a few rays per frame, nearest cells first, so the cost is flat. On the graphics card each site is compared with the water: the speed with which the surface runs into the face (and, on walls, the rise of the reflected wave) is the impact, and emission grows with its square. Hard hits release

- **spray**, thrown out and up with drag, which falls back into the water and mostly vanishes, sometimes leaves foam;
- **foam**, flat patches that ride the moving surface and fade;
- **bubbles**, which rise from under the wave and burst into short foam.

All three are tracers in one fixed pool per quality level (512, 2048, 8192, 32768; sites 128 to 2048), so memory and cost are bounded and the oldest tracer is overwritten when the pool is full. Calm water releases nothing.

Wetness is separate and cheap: a few sites per frame call `SurfaceStateMap.wet()` with an amount from how long the site sat in the wave band and how hard it was hit. The map dries it by itself, so rock is dark and wet after a wave and dries again. Materials must read the map (its shader include) to show it. This part works in every renderer; the tracers need compute shaders.

| Property | Meaning |
| --- | --- |
| `water`, `target`, `surface_map` | The `BBWater`, what the scan follows (default: camera) and the `SurfaceStateMap` (default: the first in the scene, if any). |
| `quality` | Low to Ultra: tracer pool, site limit, scan radius 20 to 60 m, site spacing 1.5 to 0.6 m. |
| `splash_energy` | How hard spray is thrown. 0 switches tracers off. |
| `foam_seconds`, `band` | How long foam stays; the height around the water level where waves reach the ground. |
| `wet_ground`, `wet_radius`, `wet_rate`, `ground_mask` | Wet rock, size and speed of a wet spot, which physics layers count as ground. |
| `color` | Colour of spray and foam, dimmed by the sun's energy. |

Limits: the water is described by the Gerstner layers only, so no breaking waves or interaction with floating bodies; sites are found with physics rays, so ground needs a collision shape and moving ground is not followed (the scan repeats about every ten seconds). Spray and foam are unlit soft discs. Foam does not yet cling to the intersection of a mesh with the water, only to the sites. Not measured on a real graphics card.

## Limits of the caustics

- **Forward+ only.** The Compatibility renderer has no compute shaders and no compositor effects. The Mobile renderer keeps its colour buffer in a format that compute shaders cannot write. In both the node does nothing and `status` says why.
- Floor height comes from physics rays, so the floor needs a collision shape. A roof, boat deck or bridge in the way of the ray counts as floor; use `ground_mask` to select only the ground.
- One bounce only: no light reflected inside the water, no scattering, no lines on objects floating in the water. Only the floor window under the target gets lines.
- The occlusion test sees what is on the screen. A shadow from something outside the screen is not removed.
- The lines are added to the colour of lit surfaces, so a surface with strong emission also gets them.
- Not measured on a real graphics card yet; the tests run on a software Vulkan driver.

## Tests

In the package folder (needs a build with `BBWater`; the shore test also uses `SurfaceStateMap` when there is one):

```
godot --path . --rendering-method forward_plus --rendering-driver vulkan -s tests/run.gd
godot --path . --rendering-method forward_plus --rendering-driver vulkan -s tests/shore.gd
godot --path . --rendering-method forward_plus -s tests/quit_midway.gd
```

`run.gd` checks that the wave table equals `BBWater.get_height_at()` (largest difference 0), that flat water gives a ratio of 1 everywhere, that waves keep the mean light (about 1.02) while the peak reaches 3 times flat water, that the pattern moves, that the effect brightens only the floor under the water inside the window, and that the floor in the shadow of a platform gets far less. `shore.gd` checks that rough water throws spray, foam and bubbles at a rock and wets its surroundings in the state map, that calm water releases no tracers, that the pool and site limits hold, and that wetness still works without compute shaders. `quit_midway.gd` closes the program while the effects are running.

## Licence

See `LICENSE.md`. The package contains no third-party code or assets.
