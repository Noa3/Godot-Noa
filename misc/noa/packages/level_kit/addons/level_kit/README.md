# Level Kit

Build levels directly in the editor, like Unity's ProBuilder: walls, doors, stairs and arches as **editable polygon meshes**, without Blender. The finished result is an ordinary mesh with lightmap UVs and collision. The game needs **nothing** from this package.

GDScript only, runs in every build of GodotN. Own code. Freely licensed projects with a similar goal (Cyclops Level Builder, godot-ply, CSG Blockout, all MIT) were only looked at for their features; nothing was taken from them.

## Install

1. In the package manager pick **Level Kit** (folder `res://addons/level_kit`).
2. Under Project > Project Settings > Plugins turn on **Level Kit**.
3. Project > Tools > **Level Kit** > *New Box* (or Stairs, Arch, Doorway, ...) puts a `LevelBlock3D` into the scene.

## What it can do

**Shapes** (`LevelShapes`): Box, Plane, Ramp, Stairs (number of steps), Arch (round arch with segments), Doorway, Cylinder and Prism (number of sides), and `extrude_outline` for any outline of your own. The origin is at the middle of the floor.

**Editing** (`LevelOps`; everything stays closed if the mesh was closed):

| Function | Effect |
| --- | --- |
| `extrude(m, faces, offset)` | Pull faces out or push them in; side walls are created. Connected faces move as one block. |
| `inset(m, faces, amount)` | Shrink a face inwards, leaving a ring between. With `extrude` this makes windows and niches. |
| `loop_cut(m, a, b, t)` | Cut around a row of quads, at fraction `t` of the edge. Neighbours that are not quads get the point too, so there are no holes. |
| `bevel_edge(m, a, b, width)` / `bevel_edges` | Chamfer an edge, also at corners with more than three faces. |
| `subdivide(m, faces)` | Split a face into one quad per corner. |
| `weld(m, distance)` | Merge points, remove faces that collapsed. |
| `flip_faces`, `delete_faces`, `translate_vertices` | Flip a face, delete it, move points. |

**Texture per face** (`LevelUV`): offset, repeats per metre (negative mirrors), rotation, fit to the face (`fit`), copy from another face. Two modes: aligned to the world axes (walls stand upright, floors run along X and Z) or to the longest edge of the face. The coordinates come from the plane of the face itself, so a neighbouring point does not drag them along.

**Materials and smoothing**: every face has a material slot (`materials` on the block) and a smoothing group (0 = flat, the same number = smooth, as for the rounding of the arch and for the cylinder).

**Collision** (`LevelBuild.Collision`): none, trimesh or convex hull.

## Using it in the 3D editor

Select a block: the **Level Kit** panel appears on the right. Real editing happens in one of three modes; in object mode the block can be moved like any node.

| Key | Mode |
| --- | --- |
| `0` | Object (block as a node) |
| `1` | Points |
| `2` | Edges |
| `3` | Faces |

- **Select**: click selects, Shift+click toggles, a dragged rectangle selects many (Shift adds). *All*, *None*, *Invert* and *Grow* are in the panel. When the mode changes the selection is kept as far as possible (a face becomes its points, points become the face they fully enclose).
- **Move**: three handles (X, Y, Z of the block) at the middle of the selection, snapping in steps through *Snap*; or numbers under *Move by*.
- **Edit**: *Extrude* (faces, `Amount` in metres, negative pushes in, optionally each face on its own), *Inset*, *Bevel* (edges), *Loop Cut* (edge, `Cut at` as a fraction), *Subdivide*, *Delete* (also the Delete key), *Flip*, *Weld Vertices*.
- **Surface** (face mode): material slot, offset, repeats per metre, rotation, direction (world axes or edge), smoothing group, *Fit*, *Reset*, *Copy* (material and texture of the last selected face onto the others).
- **Block**: *Make Mesh Unique* (after Ctrl+D copies would otherwise share their mesh data), *Bake Block*.

Every step is its own entry in the editor's undo history, including dragging a handle.

## Baking: the finished level

`LevelBlock3D` saves its mesh with the scene, the game rebuilds nothing. Only the collision is created on load. For a finished level: Project > Tools > Level Kit > **Bake Selected Blocks** or **Bake All Blocks in Scene**. Every block becomes

- a `MeshInstance3D` with the same name, place and materials and **lightmap UVs (UV2)**,
- a `StaticBody3D` with a `CollisionShape3D` if the block had collision,

without a script. Child nodes of your own move along. Baking can be undone with Ctrl+Z. On export the package warns if a scene still contains editable blocks (they run, but pull the package's scripts into the game).

## In code

```gdscript
var wall := LevelShapes.box(Vector3(6, 3, 0.4))
var front := 0                                    # face 0 is the front (+Z)
LevelOps.inset(wall, [front], 0.5)
LevelOps.extrude(wall, [front], Vector3(0, 0, -0.2))   # niche
var block := LevelBlock3D.new()
block.level_mesh = wall
add_child(block)
```

## Modelling from a script

`LevelModel` is a thin chain on top of `LevelShapes` and `LevelOps` (the same mesh the editor panel edits, no second way
to model) for scripts and coding agents, which cannot click in the viewport. It adds picking faces and edges by what they
are, and a check that says whether the result is a clean closed solid.

```gdscript
var wall := LevelModel.box(Vector3(6, 3, 0.4))
wall.niche(0.5, 0.2, wall.front())                 # a recess in the front
var tower := LevelModel.prism(Vector3(2, 6, 2), 8)
tower.inset(0.25, tower.top()).extrude_out(0.5)    # no faces given: the faces the last call made
var level := wall.append(tower, Vector3(4, 0, 0)).clean()
print(level.report())                              # "OK: ... 2 shell(s), ..., watertight" or the list of problems
add_child(level.to_block())                        # an editable LevelBlock3D; or level.to_array_mesh()
```

- **Faces are the last argument and optional**; left out, an operation works on `last_faces` (the moved faces of an
  extrude, the inner faces of an inset). Pick faces with `top()`, `bottom()`, `front()` (+Z), `back()`, `left()`, `right()`,
  `faces_facing(dir)`, `faces_at_height(y)`, `face_near(point)`, `largest_face()`; edges with `sharp_edges(angle)` and
  `edges_of(faces)`. `faces_text()` lists every face with its normal, middle and area.
- **Operations**: `extrude`, `extrude_out`, `inset`, `niche`, `subdivide`, `loop_cut`, `bevel`, `weld`, `flip`, `delete`,
  `material`, `smooth`, `append` (a second model as another piece), `move`, `scale`, `rotate_y`, `ground`, `clean`.
  There are no booleans: pieces stay separate shells.
- **The check** (`LevelCheck.check(mesh)`, or `model.check()`) returns numbers: `ok`, `watertight`, `open_edges`,
  `non_manifold_edges`, `inconsistent_edges` (a flipped face), `volume` (negative when inside out), `shells`, `aabb`,
  `degenerate_faces`, `non_planar_faces`, `duplicate_vertices`, `unused_vertices`, `materials`, and `issues` as short sentences.
  `check(false)` for a model that is meant to be open, such as a plane.

From the command line, without a scene:

```
godotn --path <project> -s res://addons/level_kit/level_model_cli.gd -- --model=res://my_model.gd [--out=/tmp/model] [--json] [--faces] [--open]
```

`my_model.gd` has a `build()` that returns a `LevelModel` (see `demo/model_example.gd`). It prints the check (one JSON line
with `--json`, the face list with `--faces`) and writes `front.png`, `right.png`, `top.png`, `iso.png` and `sheet.png` (all four
with the edges drawn and a 1 m grid) to `--out` when there is a renderer; under `--headless` there is no picture and it says so.
Exit code 0: clean, 1: the check found problems, 2: the script could not be used. `tools/godot-noa/test_level_model.sh <binary>`
tests all of it.

## Demo and tests

`demo/level_demo.tscn` builds a small hall from blocks only (arch, door, stairs, ramp, column, pillar with cut and bevel, platform with a niche). The key **B** bakes everything into ordinary nodes.

```bash
godot --headless --path misc/noa/packages/level_kit -s tests/run.gd
```

The checks recompute the volumes of the shapes and after every edit, and verify that every mesh stays closed, that the triangles of concave faces wind the right way, that the UVs are not mirrored and that the baked node has no script.

## Limits

- Faces must be flat; curves are made from many small faces.
- Bevelling several edges that share a corner happens one after the other: an edge that the first step used up is skipped.
- The number of points, edges and faces is not limited, but very large blocks (tens of thousands of faces) are rebuilt completely on every change.
- The handles move along the block's axes, not the world's. Rotating and scaling selections does not exist yet.
- While face, edge or point mode is on, a click into empty space only deselects. To select another node switch to object mode (key `0`) or click it in the scene tree.
- Selections come from the 3D view only and hidden parts are not culled: points and edges on the back side can be clicked as well.
