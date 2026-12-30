# Procedural textures (package `noa_textures`)

Goal: developers build textures as a graph (as in Substance Designer or Material Maker) and ship only the **recipe** with the game. The textures are generated at load time on the player's machine. This makes games very small (numbers below). The package is optional: without it, none of this is in the editor or the game.

Location in the repository: `packages/procedural-textures/` (a Godot project that is also the test project; the plug-in is in `addons/noa_textures`). To install, copy the folder `addons/noa_textures` into your project and enable the plug-in (it registers the autoloads).

## Decision: Material Maker as the base, not VisualShader

Checked against the Material Maker code (MIT, as of 2026-12-24) and this fork's VisualShader:

| | VisualShader | Material Maker |
|---|---|---|
| Data flow | Value flow: every node gets finished intermediate values | **Function inputs**: a node gets its input as a function `in(uv)` and may re-evaluate it at any position |
| Blur, warp, tiler, edge wear | not possible without buffers | works directly, resolution-independent, without an intermediate texture |
| Multiple passes (distance, multi-blur) | no concept | buffer nodes and iteration buffers, own compute runs |
| Output | one shader per mode | several channels (albedo, ORM, normal, height, emission, ...) from one graph |
| Library | in the fork | 385 ready-made nodes and example graphs from the community (`.ptex`) |

VisualShader would have to be rebuilt in its core for this (a new port kind, code per node as a function). That collides with the editor work and brings nothing Material Maker does not already have. Hence: data model and generation from Material Maker (MIT licence, notice kept), with the user interface later on the general classes of the graph editor (`ShaderGraphBlackboard`, `ShaderGraphInspector`, floating panels) so both feel like one editor. Existing `.ptex` files from Material Maker run unchanged.

## Layout

```
packages/procedural-textures/addons/noa_textures/
  plugin.gd, plugin.cfg   Editor: autoloads, export filter, inspector buttons (editor only)
  editor/                 Export plugin, inspector plugin, minifier (not in the game)
  runtime/                TextureGraph (resource), TextureGraphs (autoload, queue), cache, result
  engine/ types/ parser/  Material Maker generation (shortened, see CHANGES-FROM-MATERIAL-MAKER.md)
  nodes/                  385 nodes (.mmg); only the used ones in the export
  examples/               14 example graphs (brick, wood, lava, marble, rock, dirt, cobblestone, bark, sand, ...)
```

## Three ways, chosen by the developer per graph

1. **Bake at export** (`TextureGraph.bake_to_files(prefix)` or the "Bake to files" button in the inspector): writes normal image files (`_albedo.png`, `_orm.png`, `_normal.png`, `_height.exr`, ...). The editor imports them like any texture (VRAM compression, mipmaps). With `baked_folder` set on the graph, the game loads these files instead of generating; recipe, nodes and generator then do not enter the export. The only way for the Compatibility renderer and web.
2. **Generate at game start**: `var result := await graph.generate()` (for example on the loading screen, before or together with the shader warm-up). `result.create_material()` or `result.apply_to(material)` fills a `StandardMaterial3D`; the individual textures are in `result.textures["albedo"|"orm"|"emission"|"normal"|"height"|"sss"]`.
3. **Load during the game** through the queue: `var r := TextureGraphs.request(graph, priority)`; `await r.wait()` or `r.completed`. Higher priority first, `r.cancel()` cancels while it is not running, `TextureGraphs.paused = true` holds the queue (cutscenes). The GPU work runs on its own RenderingDevice in its own thread, mipmaps and format conversion in the worker thread pool. The main thread only creates the finished `ImageTexture` (one result per image). A running pass can no longer be cancelled on the GPU; its result is then discarded.

There is also a **cache** under `user://noa_texture_cache/` (recipe, size, seed and parameters form the key): the second start takes 2 ms instead of seconds (test: 4191 ms, then 2 ms). 16-bit height and mipmaps are preserved in it.

## Quality

- Intermediate stages are 16-bit float (RGBA16F); height stays a 16-bit texture (R16F); albedo, ORM, normal and emission become 8 bit at the end. Baking writes height as EXR (16 bit).
- Normal: output of the material node in Godot's orientation; mipmaps of the normal map are normalised.
- ORM (occlusion, roughness, metallic in one texture) saves two textures per material; `apply_to` sets the channels on the `StandardMaterial3D`.
- Seamless: albedo and normal in both directions of each example; the step across the edge must not exceed 1.5 times the largest steps in the image (and at least 0.012 across three channels), see `tests/run_tests.gd` `tiling`.
- Mipmaps: on by default.

## Numbers (lavapipe in the cloud sandbox, no GPU; a real PC will be considerably faster, unmeasured)

Ten example materials at 1024 × 1024, all channels each:

| | Size |
|---|---|
| Recipes (JSON, raw) | 95 KB (4 to 35 KB per material) |
| The same textures as PNG/EXR | 28.5 MB |
| The same textures as imported, VRAM-compressed textures (BPTC/S3TC, with mipmaps) | **27.0 MB** |

The game therefore ships about 0.35 % of that. In addition there is the one-time generator: source of engine and runtime 433 KB (about 67 KB with zstd), and per recipe the nodes it uses (after minification in the export 15 to 57 KB, zstd 4 to 11 KB). Example brick: recipe 16 KB + 11 nodes against 3.4 MB of textures.

Generation time (lavapipe, a CPU emulation of a GPU, 1024², all channels): brick 4.4 s, stone 1.9 s, wood 2.2 s, lava 3.0 s, marble 8.6 s. This says only something about the order of magnitude; a real GPU computes these runs in milliseconds to a few tenths of a second (measurement on a PC is pending).

Start-up cost of a game that includes the package but generates no texture at start: thread, rendering device, node library and generator scripts load only on the first request. The seven autoload scripts themselves still cost start time: measured on the slow cloud machine (source, no export) 0.65 s without the package and about 0.85 s with it (variation ±50 ms; in an export the scripts are precompiled, so less there; not measured). If you load only baked files, disable the plug-in before export (the autoloads then disappear) and there is no start cost.

## Existing normal maps and images of the project as input

The **Texture Input** node reads an image from the project (normal map, height map, colour, mask) into the graph. It reads the source file, not the imported texture, so import compression (VRAM) does not alter the image. Any size, also different from the graph.

- **Kind** (`kind`): 0 colour/data, 1 normal map OpenGL (Godot, Y+), 2 normal map DirectX (green flipped). Two-channel normal maps (blue missing) are detected and Z is rebuilt. If the file name does not match the kind (`_dx` read as OpenGL or vice versa), `get_hint()` shows a hint; the kind is never changed silently.
- **Internally** Material Maker stores normal maps as (1−r, g, 1−b) of an OpenGL map; the flat normal is `(0.5, 0.5, 0.0)`. Texture Input and the material output convert there and back (test: the round trip is identical to 0.003, DirectX likewise).
- **Normal → normal**: `normal_strength` (strength, then normalised), `normal_rotate` (rotates with the image; test: same as rotating the height first), `normal_blend2` (detail normal on top, reoriented normal mapping; a flat plane or opacity 0 changes nothing, tested), `normal_map_convert` (OpenGL ↔ DirectX). To make tileable: the "Make Tileable" nodes from the library, then rebuild the normal map.
- **Normal → other**: `normal2height` (height from the normal map; test: correlation 1.00 with the original height on smooth noise. It is an estimate, because a normal map only knows the slope; less exact for hard edges and non-tiling images), `normal_curvature` (curvature, edges and hollows separately; test: correlation 0.99 with the negative Laplacian of the height), `normal_to_ao` (occlusion from the height), `normal_roughness` (roughness from fine detail). Normal map from height or colour: `normal_map`.
- Example `normal_worn`: your own normal map in, worn colour over metal out (bare edges, dirt in the hollows).
- **Export**: if a graph is generated at start or in the game, its input images belong in the game; the export plugin adds them unchanged and counts them in the size line. If a game uses the image nowhere else, it is also in the package as an imported texture (Godot imports every image); in that case choose "Keep File (exported as is)" in the image's import settings to avoid the doubled size. Baked graphs ship only the results. The cache key contains the input images (SHA-256): a changed image gives a new result. The export itself is not checked in the cloud (no export templates); the editor loads the plugin without errors.

## Export

The export plugin takes only what the project's `TextureGraph` resources need: the recipes (minified), the node files they use directly or through other nodes, without the material node's export templates. Examples, editor scripts and all other nodes stay out. Graphs with `baked_folder` and existing files bring none of this. The minified files produce the same result pixel for pixel (test `minified`). A "finished shader instead of generator" (translate a recipe into GLSL passes in the editor, run only the shader in the game) is the next stage, see below.

## Licence

- Material Maker: MIT, copyright 2018-present Rodolphe Suescun and contributors. The file `addons/noa_textures/LICENSE-MATERIAL-MAKER.md` must ship with it; `COPYRIGHT.txt` lists the files.
- Node library checked (a second, more careful search for Shadertoy, Quilez, copyright, licence, links in all nodes, examples and `shader_functions.tres`). Result:
  - **With their own licence line, MIT or BSD-2, kept** (23 nodes: Quilez, Hoskins, Gunnell, fiveko, Morrone); their notices are in the nodes and in `THIRD-PARTY-NOTICES.md`, which must ship with it.
  - **Removed** (11 nodes): `skewed_bricks` (CC BY-SA 3.0, share-alike) and `skewed_uneven_bricks` (includes it), `shard_fbm`, `voronoi_triangle`, `runes`, `scratches`, `scratches2`, `splines`, `sdf3d_fbm`, `sdf3d_fbm2`, `hbao` (source named, no licence).
  - All other nodes carry no third-party notice; Material Maker's MIT statement applies to them. This is no assurance that every function was invented anew: many SDF formulas follow publicly known designs (for example Quilez's distance functions), noise functions and `rgb2hsv`/`hsv2rgb` appear in many projects. Ask a lawyer if this matters for a product.
- Images: no textures from Material Maker's website, no image nodes with embedded images in the examples (checked). Nothing from Substance, Unity or Unreal.

## Graph editor (main view "Textures")

The package brings its own editor for `.ptex` graphs (EditorPlugin `noa_textures`, main view "Textures", a `GraphEdit` of the package, no engine change). It works on the same graph the generator uses in the game: what you see in the editor is what the game generates.

- **Nodes** with a small preview each (64/128/256 px), wires coloured by port type, drag nodes, delete (Del), "Arrange" orders them in columns from the sources to the material (applied once automatically on open if nodes overlap, e.g. for recipes from Material Maker), the view fits on open.
- **Search**: space bar, "Add Node" or dragging a wire into empty space. 297 entries with categories and Material Maker aliases (`tools/build_catalog.py` builds the catalog from Material Maker's node list, MIT, plus this package's nodes). Older node versions (e.g. `blend`, `bricks`) still load but are not offered.
- **Parameters** of the selected node in the inspector: numbers, choice, size, switch, colour, gradient, curve, text, and for Texture Input the image file. Polygons, splines and pixel editors cannot be edited yet.
- **Material node** ("Material (output)") is the output; several outputs (albedo, ORM, normal, height ...) go through its inputs.
- Previews run through the generator's background queue; the editor is not blocked; if you type faster than it renders, the running preview is cancelled and restarted.
- **Shared classes**: if the editor has `GraphFloatingPanel`, `GraphInspector`, `GraphBlackboard` and `GraphSearchPopup` (fork, module `visual_shader`), inspector and node list float over the graph as in the shader graph editor (position remembered in the project), and the search is the same window. Without them the package uses the normal `EditorInspector`, a simple search window and a split window; everything works the same.
- **Test without operation**: `NOA_TEXTURES_SELFTEST="edit|<image.png>"` starts the editor, builds a graph through the editor's functions (create nodes, connect, set parameters, choose an image file), saves, reopens, checks the search and takes a picture. `NOA_TEXTURES_SELFTEST="<recipe.ptex>|<image.png>"` opens a recipe. Simpler and without hangs: `python3 packages/procedural-textures/tests/run_editor_selftest.py <test> --godot <godot>` with `edit`, `undo`, `preview`, `nodes`, `params` (or a `.ptex`). The script makes a small project with the plugin enabled, imports, starts the editor and reports clearly: exit 0 passed, 1 failed, 2 the editor did not start the test (plugin not loaded, unknown test), 3 timeout (`--timeout`, default 300 s; the editor aborts itself and says where it was). Tested with Godot 4.8 (standard) and with a fork build under lavapipe; not operated with the mouse, not on a real graphics card.
- **Undo/redo** for every change (create and delete nodes, wires, move, arrange, every parameter): "Undo"/"Redo" buttons, Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z over the editor, and the steps appear in the editor's History dock (the editor's undo manager, global history). Structural changes save the whole graph before and after (a graph is a few kilobytes), so undo is exact; moves and parameters are small steps, dragging a slider is one step. Steps of another open file are ignored.
- **Parameters in one place**: in the toolbar, "Parameters" chooses whether the selected node's parameters appear in the editor's window (floating panel or sidebar) or in the editor's inspector dock; only one of them is visible at a time. The choice is remembered in the project. The zoom buttons are in the toolbar (those of GraphEdit covered the first node).
- **Large 3D preview** ("3D Preview" in the toolbar, floating window "Material"): the finished material on a sphere, cube or tiled plane (choice, size 128–1024 px, tile count). Rotate with the mouse, zoom with the wheel. After every change it waits 0.8 s and then computes in the background through the queue with low priority; if more changes come in the meantime, only the newest state is computed. The editor never waits for it. Position and size of the window are remembered by the project. Without the shared panel classes the preview is in the sidebar.
- **Copy, cut, paste, duplicate** (Ctrl+C / X / V / D, Ctrl+A selects all, Del deletes): the selected nodes and the wires between them are copied (not the material output, which exists only once). The clipboard is JSON text, so you can also paste into another graph window. Pasted nodes get new names and are selected afterwards. Everything is undoable. While typing in a title or note field, the keys belong to the text field.
- **Groups and notes** ("Group" / Ctrl+G, "Note"): a group is a frame around the selected nodes, with title and colour; dragging the frame drags the nodes along. A note is a frame with free text. Both are Material Maker's "Comment" and are stored in the recipe file (title, text, colour, size); "Arrange" leaves them where they are.
- **Graph parameters** ("Graph Parameters"): you pick nodes and parameters (number, choice, switch, colour, size) and give them a label, for example "Rust". The game sets the value through the resource without changing the recipe: `texture_graph.parameters = { "Rust": 0.7 }` (the label, or `"node/parameter"`). A value equal to the default changes nothing; the values are part of the cache key. In the editor they appear in the inspector while no node is selected; everything is undoable and is stored in the `.ptex` (Material Maker's "Parameters" node, which is not drawn as a node in the graph). Custom inputs for outside images do not exist yet (the Texture Input node serves that).

## Shutdown and a full graphics card

- **Shutdown**: the package creates its own local `RenderingDevice` on its render thread. A local device is an `Object` without reference counting, and nobody except the package frees it. At exit the package now frees it itself, on the thread that created it (`TextureGraphs.shutdown()`). A game that simply quits needs to do nothing: the autoload calls it when it leaves the tree (`_exit_tree` of `TextureGraphs` and `mm_renderer`). If you want to wait, call `await TextureGraphs.shutdown()` before `get_tree().quit()`; a second call is harmless. Afterwards `generate_now()` and `request()` silently return `null`; finished `ImageTexture` results stay valid.
- Test: `shutdown` runs at the end of every test run. With the switch `noshutdown` (`-- nodes noshutdown`) the package leaves the device as before, to compare exit codes.
- The message "N RIDs ... were leaked" when freeing comes from generators still alive at exit; the engine cleans them up. It is harmless.
- **Full graphics card**: if the package cannot create a texture or buffer, it remembers the first error, aborts that image and returns `null`. There is then one clear error message ("the texture is skipped, the game keeps running ... out of memory") instead of one per buffer. The next image is tried normally (test `oom`).

## Limits

- **Renderer**: generating needs a RenderingDevice (Forward+ or Mobile). Compatibility and web: bake. `generate()` then returns an error if no baked files exist.
- **Same images on different graphics cards**: on the same machine and driver the result is bit-for-bit equal (test `determinism`, lavapipe). Between graphics cards it is not guaranteed: Material Maker's random functions (`rand`, `rand2`, `rand3`) use `fract(cos(...) * 43758.5)`, and `cos` is not specified bit-exactly on GPUs. Patterns with randomness (spots, cracks) can look slightly different from card to card; the structure stays the same. If you need bit-identical, bake. A measurement between an RTX 5090 and lavapipe is pending (`tests/compare_folders.py`).
- **Nodes that render nothing alone**: `fast_blur_shader` (helper node, only in `fast_blur`), `twist` and `sdf3d_bend` (need a body before and a raymarcher after; checked that way in test `contexts`). 7 nodes render only with connected inputs, 7 have no image output (material nodes). `bricks_nontileable`, `mesh_3d` and `brush_triplanar` are removed (their prerequisites are missing in the package).
- Graphs with text, SDF, mesh map, webcam or brush nodes do not load (not taken over).
- **Not there yet**: GPU compression when generating (`Image.compress` runs on the CPU and is slow, so not the default). Translating a recipe into finished shaders (smallest export). Several recipes in one pass (atlas). `.ptex` as a resource of its own through the import dialog. Graphs can also be built in Material Maker and placed in the project as `.ptex`; the inspector buttons "Preview" and "Bake to files" exist.
- Tested only with Godot 4.8 (standard build) and lavapipe in the cloud, not with the fork build, not on a real GPU, not in an exported game (the export filter is unchecked; there are no export templates in the cloud).

## Tests

Commands (in the repository folder):

    godot --path packages/procedural-textures -- nodes examples queue cache determinism tiling minified contexts normals oom

- `nodes`: renders every node once (64²) and reports what does not translate.
- `examples`: generates all examples (256²).
- `queue`: priority (2, 1, 0) and cancelling.
- `cache`: the second call comes from the cache.
- `determinism`: generate twice, image bit-identical.
- `tiling`: seam measurement across the edge.
- `contexts`: nodes that need neighbours (`twist`, `sdf3d_bend`) rendered in a chain.
- `normals`: Texture Input (OpenGL, DirectX, two-channel), strength, rotate, blend, curvature, normal→height, input images and cache key.
- `oom`: creating a texture fails after three textures (full card): one error, `null`, then it works again.
- `minified`: minified node and recipe files give the same image.
- Preview: `godot --path packages/procedural-textures res://tests/preview.tscn -- <folder> <size as power of two> [names]` renders each example as a lit sphere and wall (needs a window, `xvfb-run` works); `tests/montage.py <folder> <image.png>` assembles them into a sheet. The examples `rusted_metal` and `marble` come from `tools/build_examples.py`.
- Time of the five surfaces (warmed up, mean of 5 runs, 1024² and 2048²): `godot --path packages/procedural-textures res://tests/time_surfaces.tscn` (append names: `-- rock sand`).
- Measurement: `godot --path packages/procedural-textures res://tests/measure.tscn -- <folder> <size as power of two>` writes all examples as files and prints the time; `tests/compare_folders.py` compares two folders (two graphics cards).

## Natural surfaces and the judge

`rock`, `dirt`, `cobble`, `bark` and `sand` are built for this package (`tools/build_surfaces.py`, library nodes only) and tuned against CC0 scans from Poly Haven (cliff_side, dirt_floor, cobblestone_floor_01, bark_brown_02, coast_sand_01). Only the colour stops of the gradients (brightness percentiles) and the measured numbers come from the scans; no pixels. To be honest: `dirt`, `cobble` and `bark` come close to the scans; `rock` (layered slabs with cracks) and `sand` (light pebbles) are stylised, not scan-like. All five have the same layers as real surfaces: structure at several scales (a height field whose slope energy is equal in every octave), colour that follows height, rubble or bark pieces on top, and a normal strength that matches the measured slope.

`tools/texture_judge.py` compares a generated surface with a scan and says on which line it deviates: colour, slope, brightness and slope energy per octave, grain, layering (does brightness follow height?), rubble (skew and kurtosis of brightness). Call:

    python3 packages/procedural-textures/tools/texture_judge.py --scan FOLDER/NAME --ours FOLDER/NAME --ours-orm --ours-depth

Test without scans: `python3 packages/procedural-textures/tests/test_judge.py`. The idea of measuring a generated surface against a scan with numbers comes from Mapsynth (xirtus/mapsynth, MPL-2.0); the judge and the graphs are written from scratch, and no code or number table from there is in the repository.
