# Optional packages

Packages for the GodotN package manager that do not ship with the editor. The developer chooses them in the package manager under **Extensions...**; the editor downloads the ZIP and checks the SHA-256 from the catalogue. Everything below is source; the ZIP and the catalogue entry are built from it.

| Package | Content |
| --- | --- |
| `decal_kit` | Decals: one call places a bullet hole, blood or a footprint by surface and weather; pool, budget, projected and cut mesh decals, on a bone, tracks, puddles, painting in the editor |
| `physics_kit` | 2D effectors and joints: Area, Point, Buoyancy, Surface and Platform Effector; Distance, Fixed, Target and Friction joints (on Godot's 2D physics) |
| `puppeteer` | Animated 2D figures like Live2D with an open `.puppet` format: layered art on meshes, sliders with key shapes shown in the Inspector, warp deformers, masks, spring physics, expressions, motions, eye blink, look at the mouse, lip sync |
| `recorder_kit` | Recording from the game: image sequences and video, offline (every frame fully rendered, audio in sync), the game view, a camera or a single node with a transparent background at any size, motion blur and antialiasing from several samples per frame, path tracing and TAA converge before each frame, start and stop by time or animation, command line |
| `spline_kit` | Curve tools on Path3D/Curve3D: lines and trails (round corners and ends, texture modes, also tyre tracks on the ground), meshes along a curve (road, fence, pipe, wall, river bed) with collision and sections |
| `aseprite_import` | Importer for Aseprite files (.aseprite, .ase) as SpriteFrames: layers composed per frame, tags as animations (forward, reverse, ping-pong), frame durations, slices with pivot and 9-slice border |
| `psd_import` | Importer for Photoshop files (.psd) as a texture: the flattened image (RGB/greyscale, 8 and 16 bit, with transparency), layers as slices (name, rectangle) |
| `test_framework` | Tests for GDScript: `TestCase` with `test_` methods, before/after, assertions, `await`, skipping, a test runner panel in the editor, command line with JUnit XML for build servers, `Playtest` for scripted runs of a real scene (input, frames, node dump as JSON, pictures, baselines, hang watchdog) |
| `meadow_kit` | A stylised meadow from one `Meadow` node: ground with a path, camera-following grass that parts around a walker, flowers, leaf-card trees, rocks, far hills, painted sky, haze, cloud/tree shadows, petals. Three quality steps, same look in Forward+, Mobile, Compatibility. GDScript and shaders only (MIT credit for the technique in `LICENSE.md`) |
| `stage_kit` | A few calls for a good-looking 3D scene made from code (Forward+, Mobile, Compatibility): look presets studio, day with clouds, dusk, space; gold, car-paint and thick-glass materials; torus knot, icosphere, lathe; instancing, glowing point clouds, terrain and water. Three demos of 15 to 37 lines, test script `tools/godot-noa/test_stage_kit.sh` |
| `vehicle_kit` | Wheel colliders: `WheelCollider3D` with spring and damper, friction curves forward and sideways, drive and brake torque, steering, ground contact with slip for tyre tracks |
| `zoom_detail` | Stepless zoom into a material: cloth from 1 m down to a single fibre, skin down to pores and cell plates. Detail bands chosen by pixel footprint, unresolved detail folded into roughness, 64-bit anchor for nanometer pixels; ZoomSurface node and demo |
| `thermal_kit` | Handle overheating: thermal status (Android 10+, Linux sensors) or, if unavailable, an estimate from frame times; rules with thresholds and delays; reactions (3D resolution, frame rate, quality level, any property, groups, custom code); simulated heat and an overlay for testing |
| `wind_kit` | One wind for grass, trees, particles and water: a wind model with gust bands, global shader parameters, ready-made grass and tree shaders, demo |
| `cloth_kit` | Cloth for flags, capes, curtains and tablecloths on Jolt's soft body: shapes, cloth types, wind (also from the Wind Kit), simple body shapes for figures, quality levels, sleeping and budget |
| `destruction_kit` | Things that break: cut a model into pieces once in the editor, bonds that tear on impact, pieces that fall off, limits for loose pieces |
| `git_support` | Git in the editor: marks on changed files in the project window, a Git dock with commit, push, pull, branches, diffs and history; GitHub, GitLab, GitGud, Codeberg, Gitea, Bitbucket and others through the installed git |
| `soft_body_kit` | Soft tissue for figures and objects: jiggle bones, soft regions on the mesh (painted in the editor, tissue types), free soft bodies (jelly, cushions, tyres), collision bodies, quality levels, sleeping and budget |
| `terrain_layers` | A ground material with up to 12 physically based layers for any mesh: rules by height, slope and noise plus painted control maps, height blending, world-space projection without UVs, anti-tiling, far colours. Procedural layers for a start without downloads; a script builds the photo arrays from twelve CC0 scans (nothing is shipped) |
| `level_kit` | Block out levels in the editor like Unity's ProBuilder: boxes, stairs, ramps, arches, doorways and cylinders as editable polygon meshes (select and drag points, edges and faces in the 3D viewport) with extrude, inset, bevel, loop cut, subdivide and weld, texture placement per face, collision and a bake into plain nodes with lightmap UVs. GDScript only, the game needs nothing from it. |
| `precipitation_kit` | Rain and snowfall in a small volume around the camera (few GPU particles, faded at the edge and in front of the eyes), wind-aware, with a model of what has fallen (wet ground, snow cover, melting), a snow line from season or temperature and a deterministic weather schedule; follows SurfaceWeather and CloudLayer when present |
| `astronomy_kit` | The real sky for any place and time, driving the sky you already have: sun position (turns the sun light), 8404 catalogue stars (fills the night sky of the sky material), the moon with true phase and tilt, the five bright planets, sunrise and twilight times; ephemeris in GDScript checked against published examples |
| `water_flow_kit` | How fast water runs: a Manning model (fall, bed roughness, amount of water, width), a `FlowPath3D` that knows speed, depth and white water at every point of a river curve, the velocity of the water at a world position for floating things, the speed for a scrolling water shader (also `spline_water`), an undershot mill wheel; no water shader of its own |
| `water_fx_kit` | Extra effects for the `BBWater` node on the graphics card: caustics, the moving bright lines that waves focus onto the floor, applied to the lit scene so shadows and floor colour are respected (Forward+ only) |
| `fluid_kit` | Liquids in 3D and 2D on the graphics card (Position Based Fluids): water, oil, blood, slime, lava, emitters, drains, colliders, buoyancy for rigid bodies, smooth 3D surface, 2D metaballs, quality levels, script fallback (CPU) |

## Structure of a package

```
misc/noa/packages/<id>/
	package.json          id, name, version, description, target folder (res://addons/<id>)
	project.godot         small test and demo project (not shipped)
	tests/                checks (not shipped)
	addons/<id>/          what ends up in the ZIP: scripts, shaders, README.md, demo
```

Packages are GDScript and shaders without a C# dependency so that they run in every build of the fork, and contain only original work or freely licensed material with attribution (CC0 with a link in the package's README). Larger textures do not go into the repository: they are fetched from their CC0 source at install time or by script, or offered as a separate download.

## Building the ZIP and catalogue

```bash
python3 tools/godot-noa/make_package.py          # builds ZIPs and catalogue entries
python3 tools/godot-noa/make_package.py --check  # checks that both match the sources
```

This writes `misc/noa/extensions/packages/<id>-<version>.zip` and the entry `misc/noa/extensions/catalog/<id>.json`, and adds it to `index.json`. The download link points to `raw.githubusercontent.com/Noa3/Godot-Noa/master/...` and therefore works only once the files are on `master`. If a package changes, raise the version in `package.json` and rebuild: a ZIP with different content at the same address would no longer match the SHA-256 for anyone who has already downloaded it.
