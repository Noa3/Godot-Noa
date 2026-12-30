# Weather on surfaces (`SurfaceWeather`)

A node that makes all meshes below it wet or snowy: darker, glossy surfaces, reflective puddles with rain rings, and snow that lies on upward-facing surfaces.

## Use

1. Add a `SurfaceWeather` node as a child of the node that holds the level (or set `target` to another node).
2. Set `wetness` and `snow` (0 to 1), or call `transition_to(wetness, snow, seconds)` in game.
3. Optional: set `clouds` to the sky's `CloudLayer` (see `CLOUDS.md`); `wetness` and `snow` then raise its `weather_boost` and the sky closes up.
4. Put meshes that must stay dry (interiors) in the group `weather_exempt`.

## How it works

The node sets `material_overlay` (a second, translucent layer) on every mesh. The meshes' own materials stay unchanged and can be anything. If a mesh already has an overlay of its own (for example a `SurfaceLayerMaterial`), that mesh gets a private copy of the developer's `next_pass` chain with the weather as the last layer, so moss and snow show together. The developer's own material is never modified. Meshes outside `target` that share the same overlay material stay dry. When the weather ends (or the mesh leaves `target`) the mesh gets its original overlay back. If the developer changes the original while the weather runs (colour, parameters, shader), the copy follows (checked once per frame, only while copies exist; if the structure of the chain changes the copy is rebuilt). The weather uses `render_priority` 1 so it lies above the developer's layers. The mask for snow and puddles comes from the world position and surface direction, so no textures or UVs are needed.

- Works in Forward+, Mobile and Compatibility.
- When `wetness` and `snow` are 0 the overlay is taken off the meshes: a dry level costs nothing (the picture is pixel-identical to a level without the node).
- Runs in game only, not in the editor, so nothing is saved into the scene.
- Otherwise the cost is one extra pass per mesh. On weak GPUs use the overlay only for important meshes (set `target` to a smaller node).

## Removing the module

`modules/weather`. With `module_weather_enabled=no` it is not in the build. A slim export leaves it out by itself when the project does not use the node.

## Test

`tests/weather`, arguments `--wet=`, `--snow=`, `--off`, `--fade`, `--reparent`, `--shared`, `--out=`. Checked with software Vulkan and software OpenGL (Forward+, Mobile, Compatibility): dry, wet 0.3 and 0.8, snow 0.4 to 1.0, wet with snow, transition with `transition_to`. `--reparent` removes the node with `remove_child` and adds it again: afterwards all 8 meshes carry the overlay again. `--shared` checks two meshes with the same overlay material, only one inside `target`: the other mesh and the shared material stay unchanged (`next_pass` empty), the copy follows a colour change of the original, and after the weather the mesh has the original back. Not checked: MultiMesh grass.

## Cost

Measured on the author's PC (RTX 3080, three renderers, scene with 1500 meshes): about +0.3 to +0.5 ms while wetness or snow is above 0. In dry weather the overlay is removed and the picture is pixel-identical to one without the node, so it costs nothing.

## Limits

- No rain or snowfall (particles, sound); that is a separate building block.
- The overlay does not know the material's normal map: snow and water follow the mesh shape, not the surface structure.
- Snow has no thickness (no displacement of the geometry).
- The overlay casts no shadows.
- **Path tracing:** with the default `rendering/pathtracing/max_transparency_layers = 4`, wetness and snow are missing completely, because path tracing knows only the first material of a mesh and skips the raster overlay (`material_overlay` and `next_pass` are affected). Workaround: `max_transparency_layers = 0`; they then appear as in raster (measured on an RTX 3080: difference to the dry picture 30.6 for wetness and 63.7 for snow, no difference with budget 4).
