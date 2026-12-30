# Huge worlds without jitter (module `large_world`)

Godot calculates positions with 32-bit floating-point numbers. These numbers become coarse far from the zero point. Then meshes wobble when the camera moves, slow bodies stand still, and shots miss. The module `large_world` solves this without the developer needing a special Godot version.

## From what world size do you need it?

Measured in the 32-bit build (numbers from the measurements below; distance from the scene's zero point, not size of the map):

| Distance from the zero point | Step size | Consequence |
|---|---|---|
| up to 2 km | under 0.25 mm | nothing visible, `FloatingOrigin` not needed |
| 2 to 10 km | up to 1 mm | meshes and camera begin to jitter on close inspection (edges, thin lines) |
| 10 to 100 km | 1 to 8 mm | visible jitter, slow movement stutters (0.2 m/s: at 10 km only 352 instead of 400 mm in 2 s), shots become imprecise |
| over 100 km | over 8 mm | slow bodies (0.2 m/s) no longer move at all, the picture jumps in steps of several pixels |

Rule of thumb: if everything the player can reach lies within 5 km of the zero point, nothing is needed. If the map reaches further than 10 km (space, huge open worlds, flight simulators), or it is small and very precise (an insect world with millimetre values), turn on `FloatingOrigin`; normally it costs nothing as long as no shift happens. The project checker should point out scenes with nodes further than 8 km from the zero point without a `FloatingOrigin` (check `large_world_origin`, see `PROJECT_CHECKER.md`).

## Using it

1. Create a `FloatingOrigin` node as a child of the node that holds the world (or set `world_root`). The camera or player must lie below it. With `target` you can choose another node; otherwise the active camera is used.
2. Done. When the target moves further than `shift_threshold` (default 1024 m, per axis) from the zero point, the whole world is pushed back by whole cells. The player notices nothing, and the shift loses no precision (the cell size is a power of two).
3. Nodes that should stay put (for example a sky that follows the camera) go into the group `floating_origin_ignore`.
4. Positions that a script stores for longer (waypoints, markers) should either be stored as a `WorldPosition`, or you listen to the signal `origin_shifted(shift, cells)` and add `shift`.

If you only want the height not to be shifted (a game on the ground, floor at `y = 0`), turn off `shift_vertical`.

## WorldPosition: an exact position for everything that is not a node

`WorldPosition` has `space_id`, `cell` (`Vector3i`) and `offset` (`Vector3` within the cell). The cell size is in the project setting `large_world/cell_size` (default 1024, rounded to a power of two, needs a restart). The position is equally precise everywhere (under 0.1 mm), up to about 2 billion cells, i.e. billions of kilometres. Everything also works in the normal single-precision build.

- `FloatingOrigin.to_world_position(local)` and `to_local(world_position)` convert between a node position and a `WorldPosition`.
- `relative_to(other)` returns the exact distance as a `Vector3` (computed in 64 bit); `moved_by(delta)`, `lerp_to`, `distance_to` are exact over any distance.
- `to_bytes()` / `from_bytes()` writes 29 bytes in a fixed format (first byte = version) for network and save games.
- Equality: `is_equal()` / `is_equal_approx()` (not `==`, which compares the objects).
- Different `space_id`s cannot be measured: error message, result zero. This is the place for the nested spaces with their own scale (see below).

### Multiplayer

Every player has their own zero point. Only `WorldPosition` values (or the three fields `space_id`, `cell`, `offset`) go over the network, never world `Vector3`s. The receiver converts to local coordinates with its own `FloatingOrigin`. A server with widely scattered players cannot be near the zero point for all of them: the recommendation there is the build type `precision=double` (the server only; clients stay single), or alternatively a separate physics world with its own `FloatingOrigin` per area.

## Measurements (cloud, software Vulkan, GodotPhysics)

`tests/large_world/measure_precision.gd` (calculation precision and physics) and `render_jitter.gd` (picture).

**Calculation precision** (camera and object as a 32-bit transform, as the renderer combines them; column 3 is the largest error when moving the camera in 1 mm steps):

| Distance from zero point | Smallest step | Largest error (camera in 1 mm steps) | Picture error at 2 m, 1080p (pixels) |
|---|---|---|---|
| 0 m | 0.0 mm | 0.00 mm | 0.0 |
| 1000 m | 0.061 mm | 0.03 mm | 0.0 |
| 10000 m | 0.977 mm | 0.48 mm | 0.2 |
| 100000 m | 7.812 mm | 3.81 mm | 1.3 |
| 1000000 m | 62.5 mm | 31.00 mm | 10.9 |
| 10000000 m | 1000.0 mm | 39.00 mm | 13.7 |

At 10,000 km the camera can no longer move in steps below 1 m at all; the error in the table is only a random value there.

**Physics** (GodotPhysics, one body at 0.2 m/s for 2 seconds; expected 400 mm):

| Distance from zero point | Body moves by |
|---|---|
| 0 m | 400.0 mm |
| 1 km | 402.8 mm |
| 10 km | 351.6 mm (stutters: steps too small for the number) |
| 100 km | **0.0 mm (stands still)** |
| 1000 km | 0.0 mm |
| 10,000 km | 0.0 mm |

An oblique ray (raycast) hit the point exactly up to 10,000 km in this test because start and target were exactly representable numbers there. So the problem is not the ray calculation but that bodies and targets can only stand exactly on the number boundaries.

**Picture** (`render_jitter.gd`, Forward+, 640x400, field of view 5 degrees, camera moved in 0.5 mm steps, edge of a bar at 2 m; zero point = result at 0 km):

![Edge of the bar while moving the camera, without and with FloatingOrigin](images/large-worlds-jitter.png)

Without `FloatingOrigin`, the edge jumps at 100 km in steps of 18 pixels (every 8 mm) and stands completely still at 1000 km. With `FloatingOrigin`, the line at 10 km, 100 km, 1000 km and 10,000 km equals the one at 0 km (to within one pixel).

## Shots over long distances: ProjectileTracer3D

`ProjectileTracer3D` (RefCounted) flies a projectile through the physics world in segments. Each segment (at most `max_segment_length`, default 50 m, and `max_step_time`, default 0.1 s) is a ray from the last to the next position, so even a projectile at 3000 m/s cannot skip over a thin wall (tested with a 5 cm plate). Gravity and air drag (`drag_linear`, `drag_quadratic`) are computed with Runge-Kutta 4. Position, velocity and time are in 64 bit and in absolute world coordinates: with `origin` (the `FloatingOrigin`) the projectile stays correct even if the world is shifted in mid-flight (tested). `trace(space, position, velocity)` handles a shot immediately; for visible bullets use `start()` and `advance(space, delta)` every physics frame. The result contains `position` (local), `world_position` (exact), `collider`, `normal`, `time`, `distance`. `exclude` leaves out the shooter; to shoot through after a hit, add the body and call `advance` again.

## Multiplayer: WorldAnchor3D

Add `WorldAnchor3D` as a child of every replicated object and enter `space_id`, `cell`, `offset` in the `MultiplayerSynchronizer`. The side with authority writes the exact position; all others place the object at the right spot with their own `FloatingOrigin` (tested with two worlds with different zero points). `mode` is `AUTO`: authority sends, the others receive. For prediction and interpolation, `world_position` provides the `WorldPosition`; the netcode computes with it.

## Double precision (`precision=double`)

Godot already has its own build type for this: `scons precision=double` (editor and export templates must both be built this way, GDExtensions too). Then `Vector3`, `Transform3D`, physics and rays are 64 bit, and the renderer calculates camera-relative. Measured in the cloud build of the fork (Forward+, lavapipe, GodotPhysics):

- The fork builds with `precision=double` without errors (checked with the modules of this test, not with all fork modules).
- `render_jitter.gd` without `FloatingOrigin`: the edge moves as evenly at 10 km, 100 km, 1000 km and 10,000 km as at 0 km. The slow body (0.2 m/s) moves by the expected 400 mm everywhere.
- `shift_test.gd`, `projectile_test.gd`, `spaces_test.gd` run without errors in both build types.
- `WorldPosition` is the same in both build types: the offset is always rounded to 32 bits, the byte format is the same; a server with `precision=double` and clients with single can send each other positions.

Overhead, Jolt in double precision, all modules and the picture tests in double have since been measured: see `PRECISION.md` (speed +4 to +15 %, memory of vector data ×2, Jolt and GodotPhysics with double clean up to 1000 km). Not measured: frame time on a real GPU.

Recommendation: for clients `FloatingOrigin` is enough (normal templates, no extra cost). The double build pays off for the server of a game in which players are far apart (one zero point cannot be near for all), and for games that need very large distances without subspaces. The two can be mixed.

## Nested spaces: WorldSpace3D

For space games and very small worlds there is `WorldSpace3D`: a space inside another space with its own unit, for example solar system (space 0, 1 unit = 1 m), planet (space 1), spaceship (space 2), interior (space 3), insect world (space 4, `unit_scale = 0.001`: 1 unit = 1 mm of the interior). In every space the numbers stay small and normal (a door is 2 units high), however large or small the space is from outside.

Every space has `space_id`, `parent_space_id`, `origin_in_parent` (a `WorldPosition` in the parent space) and `unit_scale` (units of the parent space per unit of this space). While the nodes are in the tree, a registry knows all spaces. `WorldSpace3D.convert_position(position, to_space)` converts a `WorldPosition` across any number of levels into another connected space (in 64 bit; tested: a point in the interior that is 1.5e11 m from the sun origin stays accurate to 1 mm in the round trip, and two points 1 mm apart stay 1 mm apart); `convert_vector` and `get_relative_scale` convert lengths and directions. A `FloatingOrigin` with the matching `space_id` keeps the player near zero in their space.

## Drawing distant spaces: WorldSpaceLayer3D

`WorldSpaceLayer3D` (a `CanvasLayer`) draws another space behind the normal 3D picture: a planet 30,000 km away, a miniature world seen from a giant's point of view. The other space gets its own 3D world (its own `World3D` in a `SubViewport`); nodes you hang below the layer move there at start. A camera of its own follows the main camera: its position is converted into the other space every frame with `WorldSpace3D.convert_position` (in 64 bit, with the absolute location from the `FloatingOrigin`, otherwise via `source_space_id`). In the distant space the numbers therefore stay small, and the picture does not change when the zero point is shifted. Near objects always occlude the distant space.

Setup: put a `WorldSpace3D` for the distant space into the scene, add a `WorldSpaceLayer3D` with `space_id` (layer negative, default -10), content as children, and set the background to "Canvas" in the main picture's environment. Several layers are drawn by their layer number, the farthest space first. The distant space is only a picture; it has no physics contact with the near world.

Measured (cloud, lavapipe, Forward+ and Mobile, `tests/large_world/render_layer.gd`): a planet of 6400 km radius at 30,000 km distance has the expected size (10,160 pixels, expectation about 9700), becomes 2.4 times larger when flying 10,000 km closer (expected 2.25), stays exactly the same after shifting the zero point by 9766 cells, is fully occluded by a near body (0 pixels bleed-through) and disappears with `enabled = false`.

What is still missing: loading and unloading content around the player (see `WorldStreamer3D` below), distance fog/atmosphere transition between layer and main picture, and lighting of the distant space by a sun of the near space (today the distant space has its own lights). In the editor the layer is not rendered (children stay in the scene there).

## Loading around the player: WorldStreamer3D

`WorldStreamer3D` divides the world into cubes (`cell_size`) and loads the cells around one or more observers in the background, nearest first (`max_concurrent_loads`, `max_instances_per_frame` against stutter). Cells within `load_distance` are loaded and unloaded only beyond `unload_distance` (so cells at the border do not flicker). With `proxy_distance` greater than `load_distance`, cells farther away get a cheap stand-in (level 1) and are replaced by the full cell as you come closer. A cell scene has its origin at the minimum corner of the cell and is inserted under the parent node (or `container`), so the `FloatingOrigin` moves it along at every shift; the streamer computes the placement in 64 bit through `WorldPosition`.

Where the content comes from is given by a `CellSource`: **path scheme** (`res://world/cell_{x}_{y}_{z}.tscn`, `ResourceLoader` in the background, needs no package) or **address scheme** (`world/cell_{x}_{z}_{level}`), which at runtime uses the singleton `ContentPacks` if the project has the module `content_packs` (otherwise a clear error message, nothing is loaded). A cell without a file stays empty. The interface to `ContentPacks` is only `has_address`, `load_asset` (signal `completed`, `succeeded()`, `result`, `cancel()`) and `release`; neither module depends on the other. Recommendation for content packs: one group per area, not per cell.

Observers: the active camera (`camera_observer`), nodes with `track_node(key, node)`, or positions with `set_observer(key, world_position)`. **Multiplayer:** the server calls `set_observer(peer_id, world_position)` for every player (the `WorldPosition` comes for example from `WorldAnchor3D`); the union of all surroundings stays loaded; `remove_observer` on leaving. A client has only its own camera. Signals: `cell_loaded`, `cell_unloaded`, `cell_load_failed`.

Measured (cloud, headless, `tests/large_world/stream_test.gd`, 0 errors): 16 cells in a radius of 150 m with 100 m cells, hysteresis, union of two observers, stand-in and upgrade, after a zero-point shift every cell lies within 1 cm of its absolute location and no cell is loaded twice, address scheme through a mock `ContentPacks` (16 requests, 16 releases). Not measured: load time of large cells, interplay with the real `ContentPacks`, physics and navigation data when adding a cell (the cell content brings them itself).

## What happens on a shift

- All `Node3D`s under the root (except in the ignore group) are moved by `-cells * cell size`, the root itself is not. `top_level` nodes are moved individually. Bodies, areas, lights, meshes and navigation regions come along; velocities stay, areas emit no signal (tested).
- If physics interpolation is on, it is reset for the shifted nodes (otherwise the objects would fly across the map for one frame).
- `Camera3D` and `AudioStreamPlayer3D` reset their velocity tracking for the Doppler effect on reset (a small engine change, which also applies to normal teleports): otherwise there would be one frame of huge velocity.
- Particles in world coordinates (`local_coords` off) are taken along: `GPUParticles3D.apply_world_shift(offset)` and `CPUParticles3D.apply_world_shift(offset)` (called automatically by the `FloatingOrigin`). For GPU particles, the process shader shifts all particles including the trail slots (new interface `RenderingServer.particles_shift_world`, tested in Forward+/Mobile on Vulkan; the Compatibility variant also tested with software GL); if a system stands still (pause, `speed_scale` 0), a separate shift pass without simulation runs.
- A running `NavigationAgent3D` gets its target corrected by the shift (tested: `tests/large_world/nav_shift_test.gd`, the agent reaches its target as without a shift).
- Without physics interpolation, the previous values of the instances stay unchanged: camera and objects are shifted together, so the motion vectors for TAA should be right (check on a PC).
- The optional global shader parameter (`shader_parameter`, a `vec3`) holds the zero point modulo `shader_wrap_size`, so that patterns by world position (clouds, water, noise) do not jump.
- The shift runs in the physics tick (priority 1000, after the nodes that move the player).
- Nodes that remember world positions in variables (trails, tyre tracks) join the group `floating_origin_listener` and define `apply_world_shift(shift)`; the `FloatingOrigin` calls it after every shift (Spline Kit and Decal Kit do this).
- The parameter `shader_parameter` is created at start (or taken from the project's shader globals). `SurfaceLayerMaterial` uses it through `world_origin_parameter` (noise, world texture and height limits would otherwise jump at every shift); test `tests/large_world/render_surface_shift.gd`: with the parameter 0 pixels of difference after the shift, without it 96,797.
- `FogZone3D` and `SmokeCloud3D` join the group `floating_origin_listener` and keep their noise at the same place after the shift (uniform `noise_origin`; before, the pattern jumped: fog zone 4335, smoke cloud 24,954 pixels difference after one cell). For the smoke cloud the grid (`grid_origin`, `grid_center`) and the mesh also move along. Test `tests/large_world/render_zones_shift.gd`: 0 pixels difference in Forward+, Mobile and Compatibility. The noise is reshuffled once after 262,144 m of total shift (so the numbers in the shader stay small).
- `WorldSpaceLayer3D` is also checked in Compatibility: the same test `render_layer.gd` (12 checks: layer world, occlusion by near objects, size, flying toward the planet, shift) runs identically in Forward+, Mobile and Compatibility. For ranges over 4 km with depth range splitting see `CAMERA_RANGE.md`.
- Not yet handled: `BBWater` (wave phase and pattern by `v_world`), `BBTerrain` (noise by world position) and `BBTerrainFoliage` (wind by world position), where they are not in master yet. When integrating, use the same pattern as `FogZone3D`: the node joins `floating_origin_listener`, remembers `noise_origin -= offset` in `apply_world_shift(offset)` and passes it as a uniform to the shader, which adds it to the world position (or reads the `shader_parameter` of the `FloatingOrigin` as a `global uniform`).

## Limits

- A shift wakes sleeping bodies and can stutter for one frame in very large scenes (many static bodies).
- SDFGI, volumetric fog with temporal smoothing and reflection probes redraw once after shifting. Not measured (no GPU in the cloud).
- Code that holds world positions in `Vector3` for longer than one tick must evaluate `origin_shifted` or use `WorldPosition`.
- Not measured: behaviour of the fork's shaders with world positions far from the zero point if they do not use the `shader_parameter` (state: only `SurfaceLayerMaterial` uses world positions in the shader; the atmosphere computes with directions and height from script values).

## Picture tests on shifting

`tests/large_world/render_shift.gd` draws a scene at 1.5 km, shifts the world by one cell and compares the pictures before and after (Forward+, lavapipe, pixels with a deviation over 8/255):

| Case | without the particle interface | with |
|---|---|---|
| GPU particles in world coordinates (frozen) | all particles and their shadows gone (3830 pixels different) | 0 pixels of particles, only shadow edges offset by one texel width (312 pixels) |
| GPU particles with trails (ribbon) | – | trails at the right place, only shadow edges |
| CPU particles | – | at the right place |
| Running particles with trails | – | deviation after the shift as large as without a shift (due to the motion) |
| Volumetric fog with omni light | – | no flash (0 pixels over the threshold, noise as at rest) |
| TAA | – | no ghosting; edges need about 40 frames until the picture equals the one before again (difference under 0.2 of 255 on average) |

Shadow edges shift by one texel because the shadow map is aligned to the world position; this is normal and independent of the particles.

## Testing

```
godot --headless --path tests/large_world -s shift_test.gd         # functional test, exit code 0 = good
godot --headless --path tests/large_world -s projectile_test.gd     # shot and WorldAnchor3D
godot --headless --path tests/large_world -s spaces_test.gd         # nested spaces
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_layer.gd   # distant space as a layer, exit code 0 = good
godot --headless --path tests/large_world -s stream_test.gd         # loading and unloading cells
godot --headless --path tests/large_world -s measure_precision.gd  # measurement tables
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_jitter.gd -- [--origin] --distances=0,1e4,1e5,1e6
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_shift.gd -- --case=particles|trails|cpu|fog|taa [--noshift] [--live]
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_zones_shift.gd   # fog zone and smoke cloud, exit code 0 = good
```

## Removing the module

`scons module_large_world_enabled=no`. Without the nodes `FloatingOrigin` and `WorldPosition` in the project, an export leaves the module out by itself. Existing projects do not change; only the two small Doppler changes in `camera_3d.cpp` and `audio_stream_player_3d.cpp` remain.
