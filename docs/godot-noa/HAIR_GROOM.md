# HairGroom: hair from Alembic and USD files

Module `hair_groom` (can be disabled with `module_hair_groom_enabled=no`; dropped from slim builds when the project does not use the class). Nothing changes for existing projects: it adds one resource class and an importer for `.abc` and `.usda` files.

Real hair is made in a hair tool (Blender, Maya, Houdini, XGen, Ornatrix) as strands, and leaves it as Alembic or USD curves. Godot had no way in for either. `HairGroom` reads them and builds the thin-ribbon mesh that `StrandHairMaterial` shades.

## Quick start

1. Export the hair curves from the tool as Alembic (`.abc`) or USD (`.usda`) and put the file in the project. The editor imports it as a `HairGroom` resource (import options: scale, up axis, units, thinning, points per strand).
2. In a script:

```gdscript
var groom: HairGroom = load("res://hair/head.abc")   # or HairGroom.load_from_file(path) for files that are not imported
var hair := MeshInstance3D.new()
hair.mesh = groom.build_ribbon_mesh({"width": 0.0003})
var mat := StrandHairMaterial.new()
mat.set_shader_parameter("strand_width", 0.0003)       # the width the mesh was built with
mat.set_shader_parameter("occlusion_strength", 1.0)   # use the baked depth in COLOR.a
mat.set_shader_parameter("min_width_pixels", 1.0)
hair.material_override = mat
add_child(hair)
```

Hair in the file is in the space of the head it was made on. Put the `MeshInstance3D` where the head is (under the head bone with a `BoneAttachment3D` for a character).

## Formats

| | Read | Not read |
|---|---|---|
| Alembic `.abc` | Ogawa layout (every tool since Alembic 1.5): Curves objects (`P`, `nVertices`, `width`), Xform objects (translate, scale, rotate, rotateX/Y/Z, matrix; the whole object tree) | the old HDF5 layout (re-export or `abcconvert`), animation (the first sample is used), UVs and other attributes |
| USD `.usda` (text) | `BasisCurves` (`curveVertexCounts`, `points`, `widths`; time samples: the first one), the transforms above them (`xformOp:transform`, `translate`, `scale`, `rotateXYZ` and the other orders, `rotateX/Y/Z`, `orient`, `!invert!`), `upAxis`, `metersPerUnit`, `active = false`, `class` prims skipped | binary `.usdc` and `.usdz` (convert: `usdcat in.usdc -o out.usda`), references, payloads, variants, instancing |

The control points of a curve are used as the strand's points. That is exact for Catmull-Rom and linear curves, which is what Blender, Maya and Houdini write; for B-spline and Bezier curves the strand is a little rougher than the curve. A strand must run from the root to the tip, as every groom tool writes it.

Alembic has no up axis: the file is taken as y up (Blender's Alembic export is). USD files are turned from z up to y up when they say `upAxis = "Z"`. The `up_axis` option overrides both. USD units (`metersPerUnit`) are applied unless `apply_units` is off.

The Alembic reader is written for this project from the public description of the format and the reader sources of the Alembic project (BSD-3-Clause, Copyright Sony Pictures Imageworks, Inc. and Industrial Light & Magic, a division of Lucasfilm Entertainment Company Ltd., https://github.com/alembic/alembic). It does not use any of its code.

## The mesh

`build_ribbon_mesh()` makes one flat ribbon per strand (two triangles per segment) and fills what `StrandHairMaterial` reads:

- `TANGENT`: the strand direction, root to tip. `NORMAL`: the side of the ribbon that faces away from the head (from the `center` option, by default the mean of the roots); it is carried along the strand, so it turns smoothly.
- `UV2.x`: +1 on the side in the direction of `cross(tangent, normal)`, -1 on the other (for the material's minimum width in pixels).
- `UV.x`: a random number per strand (`strand_variation`), `UV.y`: 0 at the root to 1 at the tip.
- `COLOR`: white, and in `COLOR.a` how open the hair is at that vertex: 1 at the surface, 0.1 at the deepest points. It comes from the density of the strands themselves: the groom is put in a grid of 3 mm cells (every cell holds the strand length in it), a short ray is followed from each point away from the head center, and the sum is the optical depth; 0.1 to the power of depth over the 95th percentile of all depths is the value. The material darkens the inside of the hair with it when `occlusion_strength` is above 0. Strand shadows are far finer than any shadow map, so this is the way to get contact shadow inside the hair; real shadows from the sun still come from the normal shadow maps (`shadow_leak` lets part of the light through). It is a density heuristic, not a light simulation: a strand counts itself, and "away from the center" is a bad ray for hair that hangs far from the head.
- Width: the `width` option, else the widths of the file, else `0.00028` (the material's default). A fixed width gets a taper to `tip_width_scale` (0.1); widths from a file are kept as they are. Tell the material the width with `strand_width`, `HairGroom.get_average_width()` gives the mean of a file's.

A groom of 20000 strands with 20 points each builds in about 0.6 s on one core of the cloud machine, including the occlusion bake. A real head has 100000 to 150000 strands; for a game character use `get_thinned()` and `get_resampled()` (or the import options `max_strands` and `points_per_strand`) to bring it down, and make the remaining strands wider. Levels of detail are the next section; hair cards with a texture and simulation are separate steps.

## HairGroom3D: levels of detail

`HairGroom3D` is the node for a character: set `groom`, put it where the head is, done. It builds the meshes itself (once when ready and after a setting changed, at the end of the frame; for 100000 strands that takes a few seconds, so call `rebuild()` at a loading screen or thin the groom) and uses a `StrandHairMaterial` with the right width when no `material` is set.

- Level 0 is the full groom. Level `i` keeps `lod_strand_ratio^i` of the strands (default 0.3, 3 levels), spread evenly over the head by the position of their roots (`HairGroom.get_strand_selection()`), and is shown from `lod_distance * 2^(i-1)` to `lod_distance * 2^i` meters (default 3 m), the last without an end. Visibility ranges do the switching, so the engine's own culling applies; `lod_fade_margin` above 0 fades between levels.
- A level is wider by the ratio of strands left out, at most 4 times, so the hair keeps about the same coverage. All levels share the occlusion baked for the whole groom and the strand numbers (`UV.x`) of the full groom, so a strand looks the same in every level. With 12000 strands the levels have 12000, 3600 and 1080.
- Hair casts no shadows by default (`shadow_casting`): ribbons make coarse shadows, and the darkening inside the hair comes from the baked occlusion.
- `card_enabled` (off by default) adds a last level of cards, see below.

### Cards for far distances

Even a thinned strand level costs a lot on weak graphics. With `card_enabled` the last level of strands ends at `lod_distance * 2^levels` and flat cards take over from there. `HairGroom.build_card_mesh()` makes them, and you can use it without the node.

- The roots are put into a grid of `card_width` meters (default 0.02, starting at the lowest root, so moving the groom changes nothing). All strands whose root is in one cell and that leave in about the same direction (one of 27 sectors of the direction from root to tip; strands that spread out at the crown would average into a short stub) make one card: a strip with `points_per_card` points (8) that follows the mean of those strands. The mean of strands that spread out is shorter than the strands, so the card is stretched from its root to the mean strand length (at most 1.5 times).
- There are `layers` (3, at most 4) of cards over each other. Layer 0 is the base next to the scalp with the biggest cells; every layer above has smaller cells (a quarter less each) and a grid shifted against the layer below, so the cards cover each other's gaps; layers are `layer_gap` apart (default 4 % of `card_width`) along the card's normal. A card is 2.7 times as wide as its cell (cells with few strands: at least 80 % of that) and `tip_width_scale` (0.8) as wide at the tip. A 20000-strand groom with 0.02 m cells has about 1900 cards of 16 vertices over 3 layers.
- Cards face away from the head like the strand ribbons, and their shading normals are bent around the head (70 % toward "away from the center"), so a flat card does not light up as a flat plate. `UV` runs 0..1 across and from the root to the tip, `UV2.x` is a number per card, `UV2.y` the layer (0 base, 1 top), and `COLOR` holds the baked occlusion as gray (alpha stays 1).
- The texture comes from `HairGroom.make_card_image()`: 24 fine wavy strand lines with a gray that varies from line to line, thinner toward the tip, soft at the side edges; the alpha channel is the shape. It has mipmaps, and the mean alpha stays the same in every mip (a box filter keeps it, and alpha hash shows exactly that share), so cards do not thin out with distance. No file is needed.
- The default material is a small shader that lights a card the way `StrandHairMaterial` lights a strand: the diffuse term by the light alone, not by which way the card faces (the strand shader uses the direction of the strand, not a surface normal), with the strand shader's occlusion power, and the primary and secondary highlights of the strand shader (Marschner, same formulas, without the transmission lobe) computed from the direction of the strand the card stands for (the tangent of the card), so a band of shine moves with light and view like on the strands. `highlight_strength` (0.5) scales them, 0 turns them off. `card_color` (default: the default `hair_color` of `StrandHairMaterial`) is the hair color. Each layer is 85 % opaque, so that the stack lets some of the background through as strands do. Set `card_material` to use your own material, for example one that uses a baked texture of your hair; the vertex gray is still there if you want it.
- A made-up groom of 20000 strands seen at 1.2, 3, 6 and 12 m (strands as ribbons with `StrandHairMaterial` and baked occlusion against cards) differs by 1 to 4 % in the silhouette (cards smaller), 1 to 4 % in the area the hair covers on its own, and 1 to 8 % in mean color. `tests/hair_groom_cards` measures this and prints the pictures (needs a window or `xvfb-run` with a Vulkan driver): `godot --path tests/hair_groom_cards -- --out=/tmp/cards`. The strands let 4 to 6 % of the head through, the cards 0 to 6 %; the test fails only when cards show more of the head than strands (+5 points).
- What stays different: the highlight of a card comes from one strand direction per card (strands have their own), no single strands (the texture is the same on every card, with a random number per card in `UV2.x` for your own material), and the occlusion is the baked one only. The crown is a little more ragged than the strands. Between the last strand level and the cards you may see the switch (use `lod_fade_margin`). Measured on software Vulkan; real hardware and real grooms are for the PC.

## Simulation

`HairGroomSimulation` moves the hair with gravity, wind and collision. Make it a child of the `HairGroom3D` (or set `hair_path`). It uses the `StrandSolver` class of the module `strand_solver` at run time (there is no build dependency: without that module the node prints one warning and the hair stays at rest, and it does nothing in the editor).

- `guide_count` strands (default 1500), spread evenly over the head, are simulated, with their roots pinned to the head (so they follow the node, also when a bone moves it). Every other strand follows its three nearest guides: it takes their displacement from the rest pose (interpolated along the strand), weighted by the inverse distance of the roots. A strand keeps its own shape and moves like its neighbours, and a guide strand is followed by itself alone.
- Each physics frame the roots are set, the solver steps (`substeps`, `gravity`, `damping`, `wind` and `wind_drag`, optional `bending` with `bend_compliance`), the strands follow on worker threads and the positions of the first level go to the graphics card in one upload (only the positions: the node asks `HairGroom3D` for a vertex buffer that can be updated, `set_dynamic_mesh()`, and the mesh gets a larger bounding box for the movement).
- Collision: `collision_shapes` lists `CollisionShape3D` nodes with a `SphereShape3D` or a `CapsuleShape3D` (scaled by the node); the solver keeps the strands out of them. Other shapes are ignored. Put them on the head, neck and shoulders.
- Timing in the cloud (4 cores, no graphics card, 1500 guides of 12 points): 20000 strands 1.7 ms in the solver and 1.5 ms to follow and upload, 100000 strands 1.6 ms and 5.4 ms.

What it does not do: only level 0 moves, so the levels with fewer strands and the cards stay at rest (use a `lod_distance` large enough, or turn the node off for far characters). Normals and tangents stay at rest, so the shading and the pixel-width widening of the strand shader use the rest direction. The solver's bending resists from a straight pose, so curly hair is pulled straighter with `bending` on. Settings are the same for every strand (no per-strand stiffness yet), and strands do not collide with each other.

## Test

`tests/hair_groom` (no window needed): `godot --headless --path tests/hair_groom` (152 checks, 154 when the project was imported once with `godot --headless --import --path tests/hair_groom`, which adds the importer checks; prints `RESULT: PASS`). `make_test_data.py` makes the files in `data/` with Blender (`pip install bpy`): two grooms of 60 strands on a made-up sphere, one at the origin and one under a moved, rotated, scaled parent, each as `.abc` and `.usda`, plus `expected.json` with the world positions Blender itself computes. The test checks that both readers give those positions (largest difference below 0.0001), and then the options, hand-written USD (units, transform chain, matrix, inverse, time samples, widths per curve, inactive and class prims), bad and truncated files (no crash), thinning, resampling, the mesh (counts, unit tangents, sides, V, strand numbers, occlusion, widths, bounds, 20000 strands), and the strand selection and the `HairGroom3D` levels (counts, ranges, widths, shadows, rebuild), and the cards (cell grouping, layers, counts, positions, length, normals, UVs, occlusion gray, texture and its mipmaps, the card level of the node).

`tests/hair_groom_sim` (13 checks, no window, needs the `strand_solver` module and says `RESULT: SKIP` without it): the roots stay on the head while it moves, the strands keep their length, the hair lags behind a moving head, comes to rest, a collider sphere pushes it out, wind moves it.

Looked at in the cloud (software Vulkan): a made-up groom of 12000 strands as a ribbon mesh with `StrandHairMaterial`; with `occlusion_strength` 1 the inner hair near the scalp is clearly darker than the outer layer, with 0 it is flat. The picture is in the pull request. How it looks on real hardware and with a real groom is for the PC.

## Limits

- Only the first sample of animated files; no groom animation. Simulation: see above. Cards are made by rules (no baked texture of your groom, no card shading of their own).
- Strand colors, root UVs and clump or guide information of a file are not read.
- One mesh per groom, at most about 2 billion indices; very big grooms need thinning first.
- Only checked with files from Blender 5.3 (Alembic and USD). Files from Maya, Houdini or XGen use the same layout but were not tried.
