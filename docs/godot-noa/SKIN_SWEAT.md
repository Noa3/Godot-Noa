# Sweat on skin (`SkinSweat`)

Sweat as an **optional layer** in the skin material: off unless enabled, with no cost and no trace in the export when unused. It provides fine beads, larger drops that grow, detach and run downwards (also when the head moves or tilts), a wet trail that dries again, eyebrows, wrinkles and beards that hold drops back, and a cheaper version for Mobile and Compatibility.

## Why a map and a simulation

A pure shader can only draw drops as a function of place and time. If a drop is to run, the head to tilt, and a drop to hang at the eyebrow and let go later, it needs a **state**. So there are two parts:

1. **Simulation** (CPU, a few hundred particles) in the skin's **UV space**. The state therefore sticks to the surface and follows the head.
2. **Sweat map**: an RGBA8 texture in the same UV that the simulation writes and the shaders (raster in all three renderers and the path tracer) read with **one** lookup:

| Channel | Content |
|---|---|
| R, G | Normal (x, y) of the liquid surface; 0.5 = smooth. Beads and drops are domes (contact angle about 60 degrees). |
| B | Time of the last wetting, in units of `time_window` seconds |
| A | Wetness 0..1 at time B |

The shader computes `wet = A * exp(-(sweat_time - B * time_window) / dry_time)`. **Drying therefore costs nothing** in the simulation (no loop over the map), only an exponential in the shader. From `wet` follow roughness (to 0.04), albedo (up to 18 % darker, wet skin is darker), a clear-coat share for the sharp gloss, and from R, G the normal.

## Simulation

- **Gravity** = world "down", rotated into object space each step, projected onto the tangent plane of the triangle under the drop and converted through the UV derivatives (Tu, Tv per triangle) into a direction in UV space. Drops therefore run downhill when the head turns or tilts, and stand still on horizontal skin.
- **Beads** grow with the sweat rate (region map: forehead, nose, upper lip strong, cheeks medium) and detach as **drops** from a radius (about 1.1 mm, larger at friction spots).
- **Drops** run when `mass * slope force` exceeds the friction of the place (base friction plus friction map). They swallow the beads on their way, lose some mass as a trail, meander slightly, merge on contact and stop when they get too small.
- **Friction map** (eyebrows, beard, wrinkles): a drop that hits it stops, collects beads and other drops, and runs on only when its weight beats the friction (stick and slip).
- Fixed time step (1/30 s), deterministic result (seed).

## Cost and switches

- Off (default): `SkinMaterial` stays as it is. `SkinMaterial.sweat_enabled` swaps the shader for a variant with the sweat block (two shaders per class, as already done for the presets), so a material without sweat has no branch and no texture in its shader. The simulation is its own node (`SkinSweat`) that exists only if you add it.
- Memory: one map per head, 2048 x 2048 RGBA8 = 16 MB (4096 x 4096 for close-ups = 64 MB). Updated per frame only where something moves (bead growth less often); in the engine as a C++ loop over the particles, not GDScript.
- **Mobile and Compatibility**: the same map, one lookup, no derivatives: this is already the cheap version. In addition, beads below a size can be left out and the map run at lower resolution (1024).

### Speed (cloud, software Vulkan, face crop, 9 s of simulation)

The simulation runs in the physics process (0.4 to 0.7 ms per step). Drawing the water caps runs on a worker thread (WorkerThreadPool) with a copy of beads and drops; the main thread only uploads the finished map. Beads are merged through a cell grid and collected by drops (formerly pairwise). The output map is kept, and only the previously wet texels and the new trail texels are reset. After upload the frame releases the buffer, otherwise the next build would copy 16 to 64 MB.

| Map | Build (worker) | Upload (main thread) | Simulation per step |
|---|---|---|---|
| 1024 | 12 ms | 1.2 ms | 0.4 ms |
| 2048 | 27 ms | 6 ms | 0.7 ms |
| 4096 | 57 ms | 29 ms | 0.7 ms |

Before (everything on the main thread): 1024: 34 ms, 2048: 65 + 6 ms, 4096: 139 + 30 ms. A whole head at 4096, 10 s precomputed: 34 s, now 7.5 s. Main-thread cost in operation: 2048 about 7 ms per update (20 Hz), 4096 about 30 ms (a lower update rate is worthwhile there). `get_statistics()` also returns `avg_step_ms`, `avg_compose_ms`, `avg_upload_ms`.

Streaks: beads and glands are no longer placed where the UV2 layout is stretched (ratio of the texel axes above 2.6; at 1.8 the forehead with its wrinkles stayed almost empty), because they would appear as short strokes there.

### Seams between UV2 islands

The head's UV2 layout consists of several islands (cylinder, nose, crown, ears). Where a drop reaches the edge of an island, the simulation looks up the edge on the other side (same position in 3D, different in UV; found through welded vertices when the mesh is built), puts the drop at the same place on that edge, carries over the 3D direction and the remaining distance, and it runs on. Mass and size stay the same (size in mm; the map converts per texel). If there is no continuation (edge of the skin or a skipped triangle), the drop disappears as before. `get_statistics()["seam_crossings"]` counts the crossings. Limit: a large drop on a seam is cut off there at the island edge (the cap is drawn on one side only). Test: `tests/skin_sweat_seam` (wall with and without a cut, the same wetness below the cut).

## Path tracing

The hit shader reads the same map: roughness = mix(roughness, 0.04, wet), albedo * (1 - 0.18 * wet), normal from R, G, plus the value `sweat_time`. It needs nothing more, which is why the simulator writes the finished map instead of computing it in the shader from helper functions.

## UV requirement for the content (head)

The simulation needs a **unique UV** on the head: every skin point has exactly one place in the map. An albedo UV that folds mirrored head halves into an atlas (left and right on top of each other) would give both halves of the face the same drops, and gravity would be mirrored wrongly on one side. What is needed is a second UV set (`UV2` in the glb) without overlap for head and neck, with roughly the same texel density over the face (0.1 mm per texel at 2048² would be plenty for the forehead) and as few seams as possible (drops that run over a seam stay stuck at it). Also helpful: a friction map from eyebrows, beard and hairline (from the strand density that the content script already knows) and wrinkles from the normal map.

## Prototype (`tests/skin_sweat`)

An 80 mm crop of a sphere (radius 100 mm, isotropic UV) with a skin shader, an eyebrow band (high friction, hairy albedo) and three wrinkles. At 5 s the crop tilts by 70 degrees and the drops then run in the new direction. Call: `godot --path tests/skin_sweat -- --seconds=14 --fps=20 --size=1024 --amount=0.6 --out=/tmp/sweat/a --stills=3,4.9,9,13.5` (writes frames and stills; the clip is made with ffmpeg). `--amount` is the sweat amount 0..1.

## Engine integration (module `material_types`)

- `SkinSweat` (Node, C++, `skin_sweat.cpp`): the same simulation as the prototype. Target `target` (MeshInstance3D, surface `surface`), layout = UV2 (no overlap), optional maps `rate_texture` (how much sweat) and `friction_texture` (where drops stick), `amount`, `density`, `drop_radius_mm`, `dry_time`, `random_seed`, `map_size` (1024/2048/4096). Runs in the physics process and uploads the map about 20 times per second. Gravity is the world down direction rotated into object space: tilting the head changes the path. `simulate(s)` computes at once, `reset()` starts dry with the same seed (runs repeat exactly).
- `SkinMaterial.sweat_enabled`: a second shader of the same class (`#define SKIN_SWEAT`), so there is no extra cost without sweat. It reads the map in UV2, builds the tangent frame from the UV2 derivatives, sets normal (60 % of the water dome), roughness and clear-coat; the darkening at the rim is small and vanishes when a bead gets smaller than a pixel. Highlights come from the real lights and the environment (no own glow as in the prototype).
- Behaviour: few drops at once (upper limit by area and `amount`), a bead is released only with some probability, stick-slip changes through noise on the friction, an irregular path, soft wide trails (in the gloss only).
- Test: `tests/skin_sweat_node` (sphere crop with UV2 = UV, fixed seed). `SWEATNODE` lines: beads/drops after 4 and 10 s, wet share, `shader_variant=true picture_changed=true`, `repeat ... same=true` (the same number after `reset()`).

## Open

- A "thin film between the drops": the trail is already a film; whether a base wetness on the face is added is decided by the picture.
- Refraction in the drops (skin slightly magnified underneath) and light passing through large drops: later, needs depth access.
- Foreign bodies such as hairs that guide drops (beard): the friction map is enough for a first step.
- Mobile/Compatibility: the shader uses only a texture, derivatives and standard outputs; still unchecked on a PC.
- Path tracing: reading the map in a hit shader (the path-tracing code knows the format: RG normal, B time, A wetness).
