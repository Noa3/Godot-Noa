# Lightmaps and draw calls: what splits the batches

Measured with `tools/godot-noa/tests/lightmap_batching` (20 rooms, 1300 static meshes, 60 props per room, synthetic
lightmap texture array so the render path is the one of a baked scene; software Vulkan, so only the draw call counts
are exact and the CPU times are a tendency). Arguments after `--`: `rooms props meshes mats lightmap=none|one|per_room|per_mesh merge=0|1 red=1 shot=path`.

## Draw calls (visible, whole level in view)

| Scene | Forward+ none | Forward+ one LightmapGI | Forward+ 20 LightmapGI | Mobile |
|---|---|---|---|---|
| kit: 8 prop meshes x 4 materials | 34 | 34 | 68 | 1300 |
| unique: 150 prop meshes x 20 materials | 991 | 991 | 1078 | 1300 |
| same, merged per room and material | | 380 | | 380 |
| kit, merged | | 80 | | 80 |
| unique, 150 meshes x 1 / 4 materials | 152 / 524 | | | |

CPU render time per frame (ms, tendency): kit Forward+ 1.3, merged 0.58; unique Forward+ 2.8, merged 1.65; Mobile 1.75 -> 0.43 (kit; unique-scene Mobile merge not measured).

## What follows

- Forward+ draws every run of identical (mesh surface, material) as one instanced call. The lightmap is not part of
  that key: slice, UV rect and lightmap index travel per instance. One LightmapGI over the whole level costs no extra
  call (34 = 34, 991 = 991). Bigger atlas pages, array layers with an index, or one lightmap per room cannot reduce calls.
- Calls = number of distinct (mesh, material) pairs. Fewer materials helps (150 meshes: 20 materials 991, 4 -> 524, 1 -> 152).
- Mobile (and Compatibility) do not instance at all: calls = objects, with or without lightmaps.
- **Limit found and fixed:** the renderers took at most 8 visible LightmapGI nodes (`MAX_LIGHTMAPS`). With 20 visible
  nodes the rest of the rooms were drawn without baked light (12 of 20 rooms dark) and the draw call count rose
  (68 instead of 34), because those meshes fall into a second sort key. A LightmapGI with many meshes counts once.
  Every visible lightmap needs two texture bindings in the scene shader (light and shadow mask) and one 64-byte entry
  in a storage buffer; the arrays were already sized for it. New project setting
  `rendering/lightmapping/lightmap_gi/max_visible_lightmaps` (8..32, default 8 like Godot 4.8, restart; new Forward+ and Mobile projects without a template and the two 3D templates set 16; the 2D template keeps 8): Forward+ and Mobile read it
  once at start and fall back to 8 when the device offers fewer than 128 textures per shader stage (Forward+ itself needs
  48). Measured with the 20-room scene (`lightmap=per_room red=1`, lightmap shown red, via an `override.cfg`): max 8 lights
  8 rooms, 16 lights 16, 32 lights all 20, in Forward+ and Mobile; CPU render time unchanged (1.2 / 1.2 / 1.15 ms
  Forward+, 1.70 / 1.67 / 1.62 ms Mobile, within noise). Not measured: a real phone. Scenes with 8 or fewer lightmaps
  render identically.
- Which nodes win above the limit: the culling thread hands the lightmaps over in an arbitrary order (it merges the
  results of several threads unordered) and the renderer took the first N, so in the 20-room scene on the PC four
  rooms in the middle of the view lost their light. Now `LightStorage::select_nearest_lightmaps` keeps all of them in
  order when they fit and otherwise the N nearest to the camera (distance to the baked bounds, 0 inside, ties by id),
  in Forward+ and Mobile. Only far parts of a level drop out. In the test (`lightmap=per_room red=1`, limit 16, camera
  over the front rooms) the 4 unlit rooms are the farthest row. The bounds come from the probe data of the bake: a
  LightmapGI baked with probes off has empty bounds and is ranked by the position of its node. Test option `bounds=1`
  (default) gives the synthetic lightmaps real bounds, `cam=room0` puts the camera inside the first room.
- The Lighting window says so when the open scene has more LightmapGI nodes than the setting allows (test:
  `mode=window pillars=0 extra_gi=20` in `tests/lightmap_bake` prints "This scene has 21 LightmapGI nodes, but only 16 ...";
  `extra_gi=9` prints nothing).
- Merging meshes per room and material cuts calls 2.6x and CPU about 40 % in the unique case, but costs culling and
  shadow granularity (see STATIC_SHADOW_CACHE.md: merged static objects measured worse for shadows).
