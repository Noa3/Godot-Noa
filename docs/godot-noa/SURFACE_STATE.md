# SurfaceStateMap: one shared state map for tracks, footprints, rain and wetness

Design: ground events as "state per texel + one small compute pass per event + a pure shading step". All code is our own.

## What exists today (read 2026-12-27)

| System | Where | What it knows | Gap |
| --- | --- | --- | --- |
| `SurfaceWeather` | modules/weather | two global scalars (wetness, snow), puddles and snow from world-space noise, ripples; overlay material | no memory of place: nothing can be pressed in, nothing stays wet where it was driven over |
| `DecalTrail3D`, `DecalRibbon3D`, `DecalPuddles3D` | misc/noa/packages/decal_kit (GDScript) | footprints/tyre tracks as decals or ribbon meshes, puddles as decals that follow the weather scalar | budget-limited decal pool, tracks do not deform or wet the surface, no overlap logic |
| `BBTerrain`, `BBTerrainData`, `BBTerrainFoliage` | modules/terrain (branches claude/terrain-*) | height and splat data, foliage instances | no runtime state; foliage cannot be trampled |
| `wind_kit` | branch claude/pkg-wind-kit | wind field for grass; it has no snow (snow is in `SurfaceWeather`) | none for this task, but plant stand should feed back into it |

Four places want the same facts ("is the ground here wet / pressed in / snowed over / trampled"), so there is one map.

## The map

`SurfaceStateMap` (Node, new module `surface_state`): a window of `size` x `size` texels (default 1024) at `cell_size`
metres (default 0.04 m, 41 m window), scrolling with a target (toroidal: texels are re-used, only the strip that enters
the window is cleared). Memory is fixed: two RGBA16F textures, 16 MB at the default.

| Texture | R | G | B | A |
| --- | --- | --- | --- | --- |
| A | displacement (m, negative = pressed in) | moisture (0..1, soaks the surface) | standing water depth (m) | snow depth (m) |
| B | compaction / mud (0..1) | mud wetness (0..1) | plant stand (1 upright, 0 flat) | disturbance age (for fading and drying) |

## Events (compute shaders, one dispatch on the dirty rectangle only)

- `stamp`: a footprint, a tyre piece, an impact. Shape (texture or analytic), depth, width, compaction, mud. A tyre is
  a chain of stamps, one per half texel of travel. Soft ground (snow, mud) gets deeper than hard ground; the base
  surface type comes from the material's own state value, not from the physics layer.
- `wet`: add moisture in a rect; `rain(rate, dt)`: add moisture everywhere, then fill standing water where the surface is
  low (using displacement and a coarse height from the base map) and let it run into low spots a few cells per step.
- `dry(dt)`, `melt(dt)`, `snowfall(rate, dt)`: slow time steps, run at 2 to 10 Hz on tiles that changed.
- `trample`: plant stand goes down where a body passes and recovers over time.

A frame's events are queued and run in one compute list. Cost target: stamp under 0.1 ms, rain step under 1 ms for the
whole window, on a mid-range GPU. Dirty tracking in 32 x 32 texel tiles so a quiet scene dispatches nothing.

## Reading it (no bake)

Both textures and the window origin are global shader parameters. A shader include `surface_state.gdshaderinc`
offers `apply_surface_state(vec3 world_pos, inout vec3 albedo, inout float roughness, inout vec3 normal, ...)`:
darken and lower roughness by moisture, mirror-like water where depth > 0, pressed-in normal from a 4-tap stencil of
the displacement, snow cover and its footprints, mud colour. Materials that include it get everything; the base
textures (such as the surfaces from this package) stay untouched, so no extra memory and no re-bake.

Hooks for the existing systems:
1. `SurfaceWeather`: when a map exists, its overlay reads local moisture, water and snow from the map and uses the old noise only for fine detail; the scalar wetness and snow become rates that the map integrates.
2. `BBTerrain` shader and `BBTerrainFoliage`: terrain samples the include; foliage bends/flattens by plant stand.
3. `decal_kit`: `DecalTrail3D` calls `SurfaceStateMap.stamp` when a map is present for kinds footprint/tyre/drag; everything else (bullet holes, blood, scorch) stays decals. `DecalPuddles3D` is replaced by standing water when a map is present.
4. `wind_kit`: grass reads plant stand as an extra bend multiplier.

## Renderer support

Forward+ and Mobile: compute on the main RenderingDevice. Compatibility and web: no compute; stamps and wet run on the
CPU into a small Image (window 256, cell 0.16 m) uploaded per dirty tile; rain/melt steps are reduced to the scalar
overlay as today. Same API, a `backend` property reports which is in use.

## Build order (each its own stacked PR)

1. Module `surface_state`: map, scrolling, `stamp`, `wet`, `rain`, `dry`, include, sample material, tests on lavapipe (tracks drawn into the map, read back, dirty-tile counts, determinism).
2. `SurfaceWeather` and terrain hooks.
3. `decal_kit` adapter and foliage/wind hooks.
4. Snow accumulation and melt, saving the map with the save system.

## Decisions I take unless told otherwise
- New module, not part of `weather`: weather stays the global driver, the map is the memory.
- Window map, not per-mesh textures: one map serves terrain, props and decals; cost does not depend on object count.
- Shading in the material include, not baked: no bake memory, no pop when the window scrolls.

## Stage 1 (this module): what is in

Module `modules/surface_state`, class `SurfaceStateMap` (see its class reference). Nothing else in the engine depends on it.
Without the node, terrain, weather, decals, foliage and wind behave exactly as before; the module is left out of an
export that does not use the class (`can_disable_if_unused`).

- Two windows around the target: coarse (1024 cells of 4 cm) and fine (512 cells of 1 cm, 5 m), both scrolling in steps of 16 cells. The fine one is there because a boot print is only 3 x 8 cells at 4 cm: the picture
  `surface_state_boot_tyre.jpg` (fine left, coarse only right) shows the tread and the heel only on the fine level.
- Events: `stamp` (ellipse, rectangle, boot with separate heel and tread bars), `stamp_line` (tyre, herringbone tread that stays continuous along the track), `wet`, `rain`, `advance`. Tread finer than two cells of a level is left out of that level, so the coarse level shows no aliasing.
- Time step on the GPU (4 Hz; 8 times less often on quiet ground): rain soaks the ground, soaked ground gets standing water, water runs into low places (mass is conserved), puddles evaporate, ground dries, loose ground fills its prints, plants stand up, mud dries.
- Reading: `SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")`, then `sample_surface_state`, `apply_surface_state` (wet darkening, mud, water) and `surface_state_normal` (pressed-in normal) in any spatial shader. Without a map `weight` is 0.
- Events are plain dictionaries with a `seq` counter: `record_events = true`, `get_recorded_events()`, `apply_event()`. A game can send them and replay them in order.
- Backends: compute shaders on Forward+ and Mobile; the same operations run on the CPU (window up to 256 cells, same extent in metres for the coarse level) when the renderer has no compute (Compatibility). The CPU path is checked against the GPU path in the test.
- Precision: RGBA16F stores displacement to 0.02 mm at 2 mm depth and 0.3 mm at 30 cm (test `unit`).

## Stage 2a: SurfaceWeather reads the map

`SurfaceWeather` (module `weather`) finds a `SurfaceStateMap` in the same scene by the group `surface_state_map` (set while the map is in the tree, not saved into scenes). Only then its overlay uses a second shader, built from the first one by inserting the map code at marked places; without a map (or with `use_surface_state = false`) the original shader runs and nothing changes. Taking the map out of the scene switches back.

- The weather's `wetness` stays the floor; the map adds local wetness (rain, `wet()` events), standing water (puddles where rain collected, besides the noise puddles of the weather), mud (brown, glossy), trampled ground (slightly darker) and the pressed-in normal of prints. Snow: the map's snow depth and compaction (a trodden path in snow shows the ground). The map's snow channel is filled by stage 4 (see below). Snow that is left on the ground is its depth minus the depth of the print: the ground shows where a print is deeper than the snow was.
- `SurfaceWeather.rain` (0 to 1) is handed to the map. 0 never overrides a rain set on the map directly.
- With a map in the scene the overlay stays on the meshes in dry weather (prints show in dry weather too). The overlay is a blended layer: dry prints show as darker, slightly shaped dents. Full relief needs the material to read the map itself (shader include).
- Needs the module `surface_state` in the build (`#ifdef MODULE_SURFACE_STATE_ENABLED`); without it `SurfaceWeather` is the same as before. This PR is based on the stage 1 branch because the shader reads the globals registered there.

## Natural prints (stage 2a follow-up)

- Boot: one sole outline (narrow waist, wider heel and ball, rounded ends) instead of two ellipses; the arch is pressed in less than the heel (stepped), the heel a little deeper. Tread bars sit inside a solid border.
- `roughness` option (0.5 for boots and lines, 0 for plain shapes): the edge crumbles (noise of the world position), the rim varies in height, the depth wanders by about +-25 % along a track. Only world-position noise is used, so the GPU and CPU backends and a replay agree.
- `stamp_line` fades in and out (`fade`, default 0.4 of the length, at most 0.3 m, so many short lines make no beads).
- The include blends the fine and coarse level at the edge of the fine window; the normal function now adds the print's slope to the material's own normal and flattens small bumps inside trodden ground.
- Picture: `prints_dirt_dry_wet.jpg`, `prints_sand_dry_wet.jpg` (PR 571 dirt and sand, dry and wet, wide and near). The wet scene shows darker, glossier ground and mud in the prints; standing water in the prints needs longer rain than the test gives.

## Standing water and soaking (water branch)

- Moisture runs from 0 to 2: 0..1 is the wet surface, 1..2 is soil soaking full. New property `infiltration` (m/s, default 0.0004): standing water soaks in, trodden ground (compaction) lets 70 % less through, and soil that is full takes in nothing. So puddles in prints and tracks last, and soaked ground dries slowly (minutes after the rain, about an hour in the test).
- `evaporation` default is 0.00004 m/s (it was 0.0002), so a few millimetres of water last minutes.
- Standing water is drawn flat and mirror-like whatever lies under it (the include flattens the normal).
- Wetness is not even: noise of the position, and `apply_surface_state(s, albedo, roughness, height01)` makes hollows wetter than tops when the material gives its height (0 low, 1 high). Soaked ground is wet everywhere.
- Look of the water (follow-up): the include's water is the wet ground below it, darker with depth, roughness 0.03; materials set `SPECULAR = mix(0.5, 1.0, surface_state_water(s))` to get a real reflection (the test scene has a sky). Water thinner than about 6 mm reads as a wet film, so the walls and rim of a print stay above the water line; the flat normal fades in over a few millimetres. Ground within about 8 cm of standing water is wetter (`SurfaceState.halo`).
- Pictures (v3 is the current one): `prints_dirt_dry_wet_v3.jpg`, `prints_sand_dry_wet_v3.jpg`, earlier `prints_dirt_dry_wet_v2.jpg`, `prints_sand_dry_wet_v2.jpg`: after 45 s of rain at 0.5, the prints and tyre tracks hold water, the flat ground does not.

## Stage 3: decal_kit and wind_kit

- `DecalTrail3D` (decal_kit): with a map in the scene and flat ground inside its window, footprints (boot stamp, `flatten`, tread) and track pieces (`stamp_line`) go into the map instead of decals: real depth, mud, water, no decal budget. Outside the window, on walls and slopes, with `use_surface_state = false`, in builds without the module, and for ribbon trails, nothing changes. Test: `misc/noa/packages/decal_kit/tests/state.gd` (needs the module build; the existing `tests/run.gd` still passes with the stock engine).
- `wind_grass_trampled.gdshader` (wind_kit): like `wind_grass.gdshader`, plus blades lie down where the map's plant stand is low (each towards its own direction) and look paler. Prints and tracks set `flatten` (the trail hook does by default); plants stand up again with the map's `regrow`. Needs the include saved with `save_shader_include`. Test: `-- grass <out> <wind_kit dir>`.
- Lane of trampled grass (follow-up): the map keeps the direction plants lie in (channel B.a, radians; it replaces the "age" channel, which nothing used). A stamp with `flatten` lays plants down over a wider area than the print (half bent at the edge, fully flat inside) towards the stamp's yaw, i.e. the walking direction. The shader scatters each blade a little around that direction and crushes lying plants shorter (`crush`), so the ground shows in the lane. Picture: `trampled_grass_v2.jpg` (eye height at an angle, and from above).
- `DecalPuddles3D` (decal_kit 1.2.6): with a map in the scene, each puddle inside the map's window is as full as the standing water the map holds at its spot (water >= 0.8 mm shows, 6 mm is full), asked with `request_samples` twice a second; puddles outside the window and builds without the module keep following the weather. For ground that does not read the map itself. Test: `misc/noa/packages/decal_kit/tests/puddles_state.gd`.
- Not done: foliage of the terrain module (stage 2b, below).

## Reading the map at points

`request_samples(points)` answers what the ground is like at up to 1024 world points without reading whole textures: on the GPU each point is one cell, copied next to the others into a small texture that the device hands back a frame or two later (`samples_ready(points, data)`, five floats per point: covered, displacement, moisture, water, snow); the CPU backend reads its arrays. One request at a time. It sees what was handed to the device so far (a long catch-up still queued is not in it, `flush()` hands over everything). Use it for puddles, footstep sounds or gameplay that needs to know the ground. Test: `-- unit` (`sample_tests`).

## Stage 4: snow, temperature, saving

Snow lives in the A.a channel (metres of depth). All of it is part of the step shader, so it costs nothing extra, and with the new settings at their defaults (`snowfall` 0) nothing changes.

- `snowfall` (0..1) times `snow_rate` (default 0.00005 m/s = 18 cm per hour) is the depth that settles per second. It settles where the air is cold (`temperature` below 2 degrees, fading in from 0), not on ground under water (rain on wet ground melts it), and trodden snow takes 30 % less.
- Above 0 degrees snow melts by `melt_rate` (default 0.000003 m/s per degree), trodden snow 40 % slower. A quarter of the melted depth becomes standing water, which wets the ground, fills hollows and then runs, soaks in and evaporates as usual.
- New snow softens prints in it: 30 % of their depth per centimetre of fresh snow.
- `SurfaceWeather.snowfall` and `SurfaceWeather.temperature` pass the two values to the map (zero never overrides a value you set on the map yourself; the temperature follows the weather only after you have set it once). `SurfaceWeather.snow` stays the static noise cover of the overlay.
- Precision: a half float keeps 11 bits, so a step of 0.0025 mm would round away once the snow is a few millimetres deep. The shader rounds the snow depth up or down to the two neighbouring half floats with the chance that keeps the average right, so slow snowfall keeps building (test: 0.01 m after 1000 s at 0.01 mm/s, GPU and CPU).
- Picture: `snow_sequence.jpg` (trodden snow, 1 cm more snow softening the prints, melting, thaw). Test mode `-- snow <dir>`.

### Saving
- `request_state_bytes()` starts a save and returns at once. On the GPU the four textures are read back by the device a few frames later (`texture_get_data_async`), then packed with zstd on a worker thread, and `state_bytes_ready(bytes)` is emitted. Nothing waits and no frame stalls (measured: the call takes under a millisecond, the bytes arrive 6 to 8 frames later). The CPU backend copies its arrays (a few milliseconds) and packs on a worker thread too.
- `restore_state_bytes(bytes)` puts both windows, their position, rain, snowfall, temperature and the time back. It unpacks on the calling thread (a few tens of milliseconds), so call it while loading. It refuses bytes that are not a saved state, are cut, or come from a map with other window sizes.
- Format: `SSM1`, version, per level in_use/size/cell/centre, settings, raw size, packed size, zstd of the raw RGBA16F of A and B per level. An empty window packs to a few hundred bytes; a full map to a few MB.
- Only the two windows are in the bytes. A world that must remember what lies outside them saves the recorded events instead and replays them with `apply_event`.

### A catch-up never piles up in one frame
`advance()` only queues time steps. At most `catch_up_steps` of them (default 64, counted per window; the CPU backend an eighth) go to the GPU per frame, in order together with the prints queued between them; the rest stays queued and `get_pending_steps()` says how many are left. A weak GPU (found on an AMD iGPU: 1000 steps queued in one frame meant a driver timeout and a lost device) therefore never gets more than one slice, and a long catch-up (a time skip, a replay of events, a loaded save) is done over the next frames while the map is a little behind. `flush()` and reading the state back finish everything before they return, in slices with a wait for the GPU in between. `request_state_bytes()` waits for the queue to be empty before it saves, and `restore_state_bytes()` drops what was still queued (it belonged to the state that is replaced).

### Recorded events stay short
`record_events` keeps plain events (with `seq` and the map time `t`). While recording, the advance of every frame is merged into the previous event and a setting set twice in a row keeps the last value. `compact_recorded_events()` (also run by itself when the list is a quarter over `max_events`, default 20000) drops prints, lines and wet spots older than `event_lifetime` (default 1800 s: by then the ground has filled them, dried, or the plants stood up) and keeps the time that passed and the last rain, snowfall and temperature as leading events; over the limit the oldest prints go first. A long session therefore cannot grow the list without limit. A replay of old time runs in steps of half a second, so it costs one step per half second of game time (a 30 minute replay is about 3600 steps on both levels). What the compaction forgets: prints in compacted ground older than the lifetime stay in the byte dump but not in the replay.

## Stage 2b: terrain and foliage read the map

`BBTerrain` and `BBTerrainFoliage` (module terrain) look for a `SurfaceStateMap` in the group `surface_state_map` and, while one is enabled in the tree, switch to a second shader built from the normal one (marker comments `//@state_declarations`, `//@state_apply`, `//@state_normal`, `//@state_vertex`, the same way `SurfaceWeather` does it). They follow nodes entering and leaving the tree, so adding or removing the map takes effect at once. Without a map, in the editor, with `use_surface_state = false` on the node, or in a build without the surface_state module, the original shader runs and the picture is identical (the code is behind `MODULE_SURFACE_STATE_ENABLED`; the include is only compiled when the module is there).

- Terrain: prints, tracks, mud and compaction darken and roughen the ground and push the normal (`surface_state_normal`), wet ground gets darker, standing water mirrors the sky and is shinier (`SPECULAR` up to 0.9), and snow covers flat ground by its depth (3 mm to 3 cm fade, steep slopes stay bare, trodden snow is thinner and greyer). `state_snow_color` is a uniform of the terrain material.
- Damp ground is a little glossier than before: the wet roughness factor is 0.4 (was 0.5) and the terrain's `SPECULAR` rises from 0.5 to 0.62 with wetness (standing water stays 0.9). `-- showcase` renders the scene under a physical sky so that the shine has something to mirror.
- Foliage: the vertex shader bends each plant by the map's plant stand and lean direction at its root (`trample_lie_angle` 1.45 rad, `trample_crush` 0.75), with a small random scatter per plant. The wind sway keeps running on top.
- Test: `-- terrain <dir>` in `modules/surface_state/tests/project` (needs modules terrain, surface_state and weather in the build). It checks that an empty map, `use_surface_state = false` on both nodes, and removing the map all give the very same picture as no map, and that prints/lane, plants alone, rain and snow change it. Pictures `terrain_*.png`.
- Not done: a snow cover on the foliage (plants stay as they are), and terrain layers with their own roughness under wet ground use the same wetness curve as the rest.

## Tests

Build a template with the module (`scons target=template_debug disable_path_overrides=no module_surface_state_enabled=yes ...`), then in `modules/surface_state/tests/project`:

    godot --rendering-driver vulkan --path . -- unit            # checks, prints ok/FAIL lines
    godot --rendering-driver vulkan --path . -- picture /tmp/o  # boot prints and tyre tracks, fine and coarse
    godot --rendering-driver vulkan --path . -- weather /tmp/o  # SurfaceWeather with and without a map (also needs module weather)
    godot --rendering-driver vulkan --path . -- snow /tmp/o     # snow builds up, prints soften, thaw (also needs module weather)
    godot --rendering-driver vulkan --path . -- terrain /tmp/o  # BBTerrain and BBTerrainFoliage with a map (also needs module terrain)
    godot --rendering-driver vulkan --path . -- showcase /tmp/o # the same under a real sky, with hollows that collect rain (pictures showcase_*.png)

On lavapipe (no GPU): `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a godot ...`.

## Not in stage 1 (next stages)

Snow on foliage, dirty tiles for the time step (it runs over the whole window now, at 4 Hz, 1.3 M cells); a compute-less test of the CPU backend under a real Compatibility renderer (it is only exercised here with `prefer_gpu = false` on Vulkan).
