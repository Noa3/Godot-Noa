# Keeping the look of Unity projects

What decides how a Unity scene looks, and what the import does with it today. Status: **mapped** (taken over),
**approximated** (taken over with a known difference), **missing** (not taken over; the scene looks different).
"Today" means the code in `modules/unity_import`; nothing here was compared pixel by pixel against Unity yet. That needs
the same scene opened in both, which only the PC can do.

| What | Status | Notes / plan |
|---|---|---|
| Transforms, hierarchy, prefabs with overrides | mapped | Z is mirrored (Unity left-handed). Added/removed components and objects in prefab instances are missing. |
| Color space (Gamma / Linear) | approximated | Godot renders linear. Colors are copied as stored. Projects set to Gamma look different (read `m_ColorSpace` from ProjectSettings, then convert colors or warn: planned). |
| Standard / URP Lit / HDRP Lit materials | approximated | Base color+map, metallic, smoothness (roughness = 1 - smoothness), normal, emission, occlusion, cutout/transparent, cull, tiling. Smoothness packed in the metallic map alpha, HDRP mask map (R metallic, G occlusion, A smoothness), detail maps, parallax, clear coat, subsurface: missing. |
| Custom `.shader` / Shader Graph | missing | Replaced by a StandardMaterial3D, counted in the report. A Shader Graph -> Godot visual shader/shader translator is the biggest item here. |
| Sprites (SpriteRenderer), sprite sheets, pivots | mapped / approximated | A file with 2D components and no meshes becomes a Node2D tree (1 unit = 100 px, y down, z rotation negated). The sprite is an `AtlasTexture` of the sheet entry from the `.meta` (rect y flipped, pivot to offset, 100 / pixels-per-unit scale), flip, color and enabled are kept. Sliced/tiled draw mode becomes a `NinePatchRect` (border from the `.meta`, size from the renderer). Sprite materials, masks and `SpriteSheet` resources (slices stay in the `.meta`) are not converted. Files that mix meshes and 2D components stay 3D and the 2D parts are reported. |
| Sorting layers and order | mapped | `ProjectSettings/TagManager.asset` becomes `rendering/2d/sorting/layers` at project import; `m_SortingLayerID` / `m_SortingOrder` become `sorting_layer` / `order_in_layer` (order is clamped to ±511; without a TagManager only `z_index` is set). Sorting groups are not converted. |
| Tilemap, Grid, TilemapRenderer, TilemapCollider2D | mapped / approximated | One `TileMapLayer` per Tilemap, one TileSet source per used sprite, cell (x, y) to (x, -y-1). Flips and 90 degree rotations become transpose/flip flags, tint becomes alternative tiles. Animated tiles (`m_AnimatedTiles`) get a source with the frames in a generated strip and the tile animation speed. The tile asset collider type picks the physics layer: Grid is the full cell, Sprite uses the physics shape from the `.meta` or the traced alpha outline. A Composite collider sets `physics_quadrant_size` 32. Rule tiles keep the sprites chosen at save time (the rules are not attached yet); hex/isometric grids, other matrices and Tile objects to instantiate are not converted. |
| Rigidbody2D / Collider2D / camera in 2D scenes | mapped | Physics comes from the physics converter, the orthographic Camera becomes a `Camera2D` with the zoom for the project's viewport height; AudioSource becomes `AudioStreamPlayer2D`. Particles, lights and UI canvases in 2D scenes are not converted yet. |
| Light: type, color, intensity, range, spot angle, shadows on/off | mapped / approximated | Intensity is copied 1:1; Unity (built-in/URP) is unitless, Godot energy is similar but falloff differs (range cutoff vs. attenuation curve): approximated. HDRP physical units (lumen/lux): missing. |
| Light: shadow bias, normal bias, strength, resolution, cookies, culling mask | missing | Bias and strength are cheap to add; cookies need a texture. |
| Light mode (Realtime/Mixed/Baked), Indirect Multiplier | mapped / approximated | Baked becomes `BAKE_STATIC`, Mixed (Baked Indirect) `BAKE_DYNAMIC` (indirect baked, direct light and shadows stay real-time), Realtime keeps the default `BAKE_DYNAMIC` and only becomes `BAKE_DISABLED` when the scene gets a LightmapGI node (so SDFGI still sees it otherwise); Indirect Multiplier becomes `light_indirect_energy`. A Baked light still lights dynamic objects directly in Godot (reported); Shadowmask/Subtractive mixed mode behaves as Baked Indirect (reported). |
| Contribute GI, Receive GI, Scale In Lightmap | mapped / approximated | Contribute GI off gives `GI_MODE_DYNAMIC`, on gives `GI_MODE_STATIC`. Scale In Lightmap becomes 1x/2x/4x/8x; below 1 and "Receive GI = Light Probes" on static objects are reported. |
| Lighting Settings (bounces, indirect intensity, samples, resolution, max size) | approximated | A `LightmapGI` node is added only when the scene has Mixed/Baked lights or a LightingData asset and baked GI is on; no bake is started. Bounces, bounce boost, texel scale (resolution / 40), max size map; samples select the quality; Indirect Intensity is multiplied into every light's indirect energy; direct/environment samples, AO, final gather, shadowmask/subtractive and realtime GI are reported. Field names follow Unity's text format from documentation and are not yet checked against a real project. |
| Light probe groups | mapped | Each probe position becomes a `LightmapProbe` node (Z flipped). Baked Unity lightmaps and probe data (`LightingData.asset`, `Lightmap-*.exr`) are not read; a scene looks flatter until it is baked again. |
| Reflection probes | missing | Straightforward to map to ReflectionProbe (size, intensity, box projection); not done yet. |
| Skybox, ambient (RenderSettings) | approximated | Ambient color becomes a procedural sky and ambient color; the skybox material, ambient gradient/probe, fog and reflection source are missing. |
| Fog, post-processing (Volume profiles, built-in Post-Processing v3 profiles) | missing | Tonemapping, bloom, vignette, color grading, SSAO, DOF have Godot environment counterparts, vignette, chromatic aberration, film grain and motion blur the post_process module. Plan: read the Volume profile `.asset` and write an Environment/CameraAttributes. |
| Tonemapping | missing | Unity URP/HDRP default is None/neutral/ACES per volume; Godot defaults to Linear. Map `Tonemapping` override to `Environment.tonemap_mode`. |
| Camera: FOV, clip planes, orthographic | mapped | Physical camera, HDR, MSAA, culling mask: missing. |
| Quality settings (shadow distance, cascades, MSAA, anisotropic) | missing | Not read. |
| Particles, trails, lines, splines | in other PRs | #302/#344/#352. |
| Animation: clips (`.anim`) and Animator controllers | mapped / approximated (2D scenes only) | Clips become `Animation`s in an `AnimationPlayer`: position/rotation/scale curves, sprite swaps (discrete texture track), active/enabled/flip/color curves, loop flag, events as method calls. A controller becomes an `AnimationTree` with a state machine: states, transitions with exit time (switch at end), conditions as advance expressions on the Animator's node (scripts set the variables; the parameter list is kept in the meta `unity_animator_parameters`), Any State copied to every state, sub machines flattened, 1D/2D blend trees as blend spaces. Not converted: layers beyond the first, state speed, exact exit times below 1, override controllers, clips inside model files, curves of script fields, transform animation of 3D scenes, skeletons and humanoid. |
| UI (Canvas, UGUI, TextMeshPro) | missing | |
| Audio sources, mixers | mapped / #201 | |
| Terrain | missing | |

## Size and speed

Large projects (thousands of textures, ~33,000 `.asset` files):
- The scene importer works per file and keeps only the current scene in memory; reports are counters stored on disk (`.godot/unity_import_stats.jsonl`) so an interrupted import resumes.
- `.asset` files (ScriptableObjects, tiles) are not imported yet. They must be streamed (header first, no full tree for each) and mapped on demand; tiles -> TileSet is the first target.
- `.meta` files are read once per asset and cached; the GUID table is built by a directory walk (cost: one file open per asset).

## Where to see the gaps in a real project
`unity_import_report.md` after the import: counts per component, shader, importer setting, script and warning. With the project
setting `unity_import/report/summary_only` it contains no asset names.
