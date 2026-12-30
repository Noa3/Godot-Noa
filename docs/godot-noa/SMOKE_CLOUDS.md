# Smoke clouds (`SmokeCloud3D`)

A volumetric smoke cloud, for example for a smoke grenade, with its own colour that partly shows the light of muzzle flashes and the surroundings. Stage 1 is the cloud itself. Stage 2 (not built) is holes from shots and explosions at fine resolution.

## Why not a particle system

A smoke grenade is a volume: you see nothing through it, it fills a space and stops at walls. With particles you need very many (cost, gaps between billboards) and they know nothing of walls. This cloud is a coarse 3D density grid drawn by a raymarching shader, like `FogZone3D` and `LightBeam3D`.

## The node

`SmokeCloud3D` (module `smoke_clouds`): place it where the smoke comes out and call `start()` (or use `auto_start`). Main properties: `volume` (m³; 150 is a sphere of 3.3 m radius), `emit_time` (until full size), `size` (box around the node that the cloud cannot leave), `color`, `density`, `lifetime`/`fade_time`, `collision_mask` (which physics layers stop the smoke, 0 = no walls), look (`erosion`, `noise_*`, `wind`), light (`ambient`, `sun_glow`, `light_glow`, `max_lamps`, `receive_shadows`, `self_shadow_*`), quality (`cell_size`, `steps`). Methods: `start()`, `fade_out()`, `clear()`, `add_hole(position, radius)`, `get_density_at(position)` (for game rules such as line of sight), signal `finished`.

```gdscript
var smoke := SmokeCloud3D.new()
smoke.color = Color(0.85, 0.2, 0.18)   # red smoke
smoke.volume = 200.0
add_child(smoke)
smoke.global_position = grenade.global_position
# A shot or explosion removes smoke; it flows back within refill_time:
smoke.add_hole(impact_point, 1.2)
```

## How it works

- **Grid.** At start a grid is built around the node (cell size `cell_size`, at most about 120000 cells).
- **Spreading.** The smoke fills cells in the order of their path length to the source (fast marching, a Euclidean distance on the grid) until the volume is used up. The path is measured around walls and goes through doorways, not through the wall next to it. The cloud grows over `emit_time` (fast at first, then slower); the front layer is filled softly.
- **Walls.** Cells and faces are queried from physics when needed (point inside a body, ray between two cell centres), so thin walls and closed doors count. Every 0.5 s the query is repeated (doors, moving things) and the order recomputed (about 4 ms for a 5000-cell cloud in the cloud test; the queries dominate). Cells inside a wall show the density of their neighbours so the smoke reaches the surface.
- **Drawing.** Back faces of a box, ray march up to the scene depth buffer (floor, walls and objects stand correctly in front or inside; a camera inside the smoke works). Only the box around the occupied part of the grid (recomputed on every upload) is drawn and marched, not the whole grid: the steps go into smoke, not into empty air.
- **Structure.** Three scales of billows (large, medium, fine) roll slowly against each other (`wind`, `noise_speed`) and are bent by a slow warp. They eat into thin edges (`erosion`) and leave the inside irregularly thick (`billows`). The cloud's edge is filled softly and noisy: no smooth sphere.
- **Edge.** The outline is not a smooth dome (`edge_roughness`): a coarse offset along the direction from the centre outwards gives lumps of different sizes, and thin, upward-pulled wisps break away at the outer edge. A thin layer creeps outwards along the ground (`base_spread`, only when there is ground below the cloud), and the smoke fades softly close to surfaces so no hard line appears. The edge is computed only where it can reach (one probe first).
- **Light on surfaces.** `surface_shadow`: for surfaces inside the box (floor, walls) the smoke between the surface and the sun or lamps is measured and the surface below is darkened (a black layer under the smoke, weight per light = its brightness there, ambient light stays). So the cloud casts a shadow on the floor, and a lamp behind the cloud lights the floor less. The shadow ends softly at the edge of the drawn box.
- **Sampling.** The start offset per pixel comes from a small blue-noise texture (64 x 64, computed in code at start): the earlier checkerboard/dot pattern is gone, leaving a fine grain at few steps. The finest noise level and the wisps are used only when the step is short enough (more `steps` = more detail).
- **Light.** Lamps (omni/spot, the strongest and nearest, at most 4), the strongest sun, ambient light from the environment (colour and strength; with the sky as source, the blended sky blue, half desaturated), the smoke colour as tint. All colours are converted from sRGB to linear (this had bleached the flash colour to cream). Direct light is soft-clipped at 1 without changing the hue: a very strong orange flash stays orange.
- **Scattering.** Forward scattering (`anisotropy`, default 0.6) with a small back-scattering share: a light behind the smoke makes thin spots and edges glow, the sides are darker. The side of a billow facing the light is brighter than the far side; the far, dense parts turn bluish (`shade_color`) and get little light (some light still passes through, multiple scattering). Ambient light is weakened by the smoke above and outside: the depth of the cloud and the hollow of a hole are darker. The lamp list also knows lights that are switched off in range and is rebuilt immediately for every new light in the tree: a muzzle flash that exists for only one frame, or is switched on, lights the smoke in that frame (test `--appear=1`).
- **Shadows.** The smoke shades itself (`self_shadow_steps` samples towards the light through the grid, 0 = off; the samples are denser near the point and only slightly offset, otherwise a hatching pattern appears): the side away from the light is darker. In Forward+ and Mobile the lights' shadow maps also cut shadows into the smoke (`receive_shadows`, functions in `SHADOW_LOOKUP.md`).

## Renderers

Forward+ and Mobile are the same. Compatibility: the shader compensates for the sRGB interpretation of the unshaded output and then looks like Forward+ (the scene itself has a different tonemapper there). It runs, but without the lights' shadow maps (walls do not shade the light in the smoke); self-shadowing exists there too. Built on the shadow functions of `SHADOW_LOOKUP.md`; without them the engine part is missing.

## Cost

To be measured on a PC. Grid: once per cloud up to 120000 bytes as a 3D texture, re-uploaded only while the cloud grows or a hole refills. CPU: one pass over all cells per physics step (only number comparisons, no calculation), and every 0.5 s the order. GPU: `steps` samples per pixel in the box, plus `self_shadow_steps` texture reads per lamp and sun. The smoke stops at 99 % opacity, so a camera in the middle of dense smoke is cheaper than one at the edge. Several clouds cost more: each draws its box. `max_lamps`, `self_shadow_steps`, `steps` and `cell_size` are the knobs. The surface shadow costs only pixels whose surface lies in the box (six samples per light). `tests/smoke_clouds/measure_steps.sh` measures 32, 48 and 64 steps with and without the newer edge effects (`--rough=0 --spread=0 --surf=0` is the old state).

## Limits (stage 1)

- The surface shadow applies only to surfaces inside the drawn box around the cloud and ends softly there: a long shadow from a low sun does not reach beyond. It is an approximation (six samples per light), not a shadow map.
- Cells are coarse (0.4 m): holes from shots are spheres of that size; fine tunnels would come in stage 2.
- The cloud's box is fixed (world axes; rotation and scale of the node do not count); the cloud does not move with the node.
- The smoke does not rise or sink and does not wind around obstacles; its shape is "nearest cells first".
- Only the light of up to 4 lamps acts at once; lights outside their range do not count.
- Transparent objects (glass, particles) are not in the depth buffer: the smoke is drawn over them.

## Test

`tests/smoke_clouds`: a room (24 × 6 × 16 m) with a partition and doorway, a table and a crate, the cloud left of the wall. Arguments after `--`: `--seconds=`, `--volume=`, `--color=gray|red|green`, `--flash=none|in|out|both` (a short muzzle flash inside or outside the smoke), `--appear=1` (the light appears only in the last frame), `--sun=`, `--lamp=1`, `--camera=front|top|inside|door`, `--walls=0|1`, `--self=`, `--shadows=0|1`, `--hole`, `--scene=room|day`, `--sun_dir=x,y,z` (daylight, sun direction), `--steps=`, `--density=`, `--erosion=`, `--probe`, `--scale=`, `--time=`, `--out=`. In the cloud test (software Vulkan, 960 × 540): Forward+ and Mobile are the same, Compatibility runs, Vulkan validation (`--gpu-validation`) shows no shader errors. Frame times will come from a PC.
