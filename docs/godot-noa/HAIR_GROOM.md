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

- The roots are put into a grid of `card_width` meters (default 0.02, starting at the lowest root, so moving the groom changes nothing). All strands whose root is in one cell make one card: a strip with `points_per_card` points (8) that follows the mean of those strands, and is `card_width * 2` wide at the root (cards overlap so that there are no gaps; cells with few strands get narrower cards, at least 60 %) and `tip_width_scale` (0.5) as wide at the tip. A 20000-strand groom with 0.02 m cells has about 200 cards of 16 vertices.
- Cards face away from the head like the strand ribbons. `UV` runs 0..1 across and from the root to the tip, `UV2.x` is a number per card, and `COLOR` holds the baked occlusion as gray (alpha stays 1, because the default card material uses vertex color as albedo, and a transparent card would be see-through).
- The texture comes from `HairGroom.make_card_image()`: 24 fine wavy strand lines with a gray that varies from line to line, thinner toward the tip, soft at the side edges; the alpha channel is the shape. No file is needed. The default material is a `StandardMaterial3D` (alpha hash, no culling) with that texture and `card_color` (default: the default `hair_color` of `StrandHairMaterial`). Set `card_material` to use your own, for example one that uses a baked texture of your hair; with your own material the vertex gray is still there if you want it.
- The cards look like the hair from far away, not like the strands up close: lighting is the simple standard shading, not the hair shading, and the look is made by rules, not baked from your groom. Between the last strand level and the cards you may see the switch (use `lod_fade_margin`). Not measured on real hardware yet.

## Test

`tests/hair_groom` (no window needed): `godot --headless --path tests/hair_groom` (141 checks, 143 when the project was imported once with `godot --headless --import --path tests/hair_groom`, which adds the importer checks; prints `RESULT: PASS`). `make_test_data.py` makes the files in `data/` with Blender (`pip install bpy`): two grooms of 60 strands on a made-up sphere, one at the origin and one under a moved, rotated, scaled parent, each as `.abc` and `.usda`, plus `expected.json` with the world positions Blender itself computes. The test checks that both readers give those positions (largest difference below 0.0001), and then the options, hand-written USD (units, transform chain, matrix, inverse, time samples, widths per curve, inactive and class prims), bad and truncated files (no crash), thinning, resampling, the mesh (counts, unit tangents, sides, V, strand numbers, occlusion, widths, bounds, 20000 strands), and the strand selection and the `HairGroom3D` levels (counts, ranges, widths, shadows, rebuild), and the cards (cell grouping, counts, positions, normals, UVs, occlusion gray, texture, the card level of the node).

Looked at in the cloud (software Vulkan): a made-up groom of 12000 strands as a ribbon mesh with `StrandHairMaterial`; with `occlusion_strength` 1 the inner hair near the scalp is clearly darker than the outer layer, with 0 it is flat. The picture is in the pull request. How it looks on real hardware and with a real groom is for the PC.

## Limits

- Only the first sample of animated files; no groom animation or simulation yet. Cards are made by rules (no baked texture of your groom, no card shading of their own).
- Strand colors, root UVs and clump or guide information of a file are not read.
- One mesh per groom, at most about 2 billion indices; very big grooms need thinning first.
- Only checked with files from Blender 5.3 (Alembic and USD). Files from Maya, Houdini or XGen use the same layout but were not tried.
