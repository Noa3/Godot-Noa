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
- **Limit found:** the renderers take at most `MAX_LIGHTMAPS = 8` visible LightmapGI nodes. With 20 visible nodes the
  rest of the rooms are drawn without baked light (screenshot test `red=1 shot=...`: 12 of 20 rooms dark), and the draw
  call count rises because those meshes fall into a second sort key. A level must be baked in at most 8 LightmapGI
  nodes that can be seen at once; the texture array inside one node has no such limit.
- Merging meshes per room and material cuts calls 2.6x and CPU about 40 % in the unique case, but costs culling and
  shadow granularity (see STATIC_SHADOW_CACHE.md: merged static objects measured worse for shadows).
