# The `.puppet` figure format (version 1)

A `.puppet` file is JSON next to the PNG pictures it names. Importing it (drag it into the project) makes a scene with a
`PuppeteerFigure`; the document and the pictures are stored inside, so a game needs nothing else.

```json
{
  "format": "puppeteer-figure", "version": 1, "name": "Pomi",
  "textures": ["pomi_atlas.png"],
  "nodes": [ ... ], "parameters": [ ... ], "bindings": [ ... ],
  "expressions": [ ... ], "motions": [ ... ], "physics": [ ... ],
  "hit_areas": [ ... ], "standard": { ... }
}
```

Units are pixels, x to the right, y down, angles in degrees. Unknown keys are ignored, so tools may add their own.
A file with a higher `version` than the package reads is refused with a message.

## nodes

A tree (each node names its `parent`, "" = top). Four kinds:

| type | keys | what it does |
| --- | --- | --- |
| `part` | `origin`, `translate`, `rotate`, `scale`, `opacity`, `name` | A group that moves, rotates (about `origin`), scales and fades everything below it. Parts are what `parts/<id>/opacity` in the Inspector switches. |
| `warp` | `rect` [x, y, w, h], `cols`, `rows`, optional `points` | A deformer: a lattice of (cols+1) x (rows+1) control points over `rect`. Everything below it is bent with the lattice (bilinear). Key shapes move the control points. |
| `curve` | `from` [x, y], `to` [x, y], `count` (3 or more) | A deformer that bends everything below it along a curve. `count` control points lie evenly on the straight line `from` to `to` at rest; key shapes (`offsets`, one pair per control point) move them. A Catmull-Rom curve runs through the points; a point below keeps its place along the line and its distance to it, measured along the curve's normal, and beyond the ends the curve goes on straight. Good for hair locks, tails and tentacles. |
| `mesh` | `vertices`, `uvs` (flat x, y lists), `indices` (triangles), `texture`, `draw_order`, `opacity`, `color`, `blend`, `masks`, `mask_only`, `occluded_by`, `occlusion` | A picture on a triangle mesh. `blend` is `normal`, `add` or `multiply`. `masks` lists mesh ids; the mesh is only drawn where these meshes are opaque. Smaller `draw_order` is drawn first. `occluded_by` lists other mesh ids: the mesh is hidden where they cover it (an inverted mask; coverage is where the occluder's picture is opaque), scaled by `occlusion` (0 to 1, default 1) which a key shape on the property `occlusion` can change with a slider (the values multiply). A mesh uses `masks` or `occluded_by`, not both. |

Any node may also carry `hidden` (true: not drawn, key shapes kept) and `source` (`path`, `name`, `layer_id`, `rect`, `missing`),
written by the PSD import to find the layer again on an update. The document has a matching `source` (`psd`, `canvas`,
`origin`). Players ignore all of these.

A mesh passes its vertices up through its parents: key-shape offsets first, then each warp and part on the way to the root.

## parameters

`{"id", "name", "group", "min", "max", "default", "repeat"}`. These are the sliders. The Inspector groups them by `group` and
uses `min`, `max` and `default` as range and revert value.

## bindings (key shapes)

A binding says what a node does for the values of one or two parameters:

```json
{"node": "head_warp", "property": "offsets", "params": ["head_angle_x"], "keys": [-30, 0, 30], "values": [A, B, C]}
{"node": "head_warp", "property": "offsets", "params": ["x", "y"], "keys": [[-30, 0, 30], [-30, 0, 30]], "values": [9 entries, x-major]}
```

Between two keys the value is blended linearly (bilinearly for two parameters); outside the first and last key it stays at
the end value. Several bindings on one node add up (`translate`, `rotate`, `offsets`, `draw_order`) or multiply (`scale`, `opacity`)
on top of the node's own value.

| property | on | value |
| --- | --- | --- |
| `translate` | part | [x, y] |
| `rotate` | part | degrees |
| `scale` | part | [sx, sy] |
| `opacity` | part, mesh | 0..1 factor |
| `offsets` | mesh, warp, curve | flat list [dx0, dy0, dx1, dy1, ...], one pair per vertex / control point |
| `draw_order` | mesh | number added to `draw_order` |

## expressions

`{"id", "fade", "entries": [{"param", "blend": "add"|"multiply"|"overwrite", "value"}]}`. An expression is mixed in over `fade`
seconds on top of the slider values; the slider values themselves are not changed.

## motions

`{"id", "loop", "duration", "fade_in", "fade_out", "curves": [{"param", "interp": "linear"|"smooth", "keys": [[time, value], ...]}]}`.
A motion drives sliders with curves and fades in and out over the sliders' own values.

## physics

`{"id", "frequency", "damping_ratio", "kick", "inputs": [{"param", "weight"}], "output": {"param", "scale"}}`. A spring follows the
(normalised) input sliders and writes its position to the output slider: hair, leaves and tails that swing after the head.
`frequency` in Hz, `damping_ratio` 1 = no overshoot, below 1 swings. The output slider is a normal slider with key shapes.

## chains

`{"id", "segments": 1..8, "length", "stiffness": "soft"|"low"|"mid"|"high" or "frequency": Hz, "drag": 0..1, "damping": 0..2 (optional), "wind": 0..1, "intensity": 0..2,
"reach", "tilt", "inputs": [{"param", "weight", "kind": "x"|"angle"}], "outputs": [{"segment": 0..n-1 | "tip", "param", "scale"}]}`.
Optional (a figure without `chains` is not touched). A chain is a row of rods that hangs from a root and swings (long hair, a skirt, a
tail), solved with position-based constraints. The root moves with the input sliders (normalised to -1..1 around the middle of their
range): `x` inputs shift it sideways (`reach` figure units at full input and weight 1, default 15 % of `length`), `angle` inputs tilt it
(`tilt` degrees at full input and weight 1, default 20, positive = clockwise on the screen). Every output slider gets the angle of one rod
(0 = the one at the root) or of the tip, from -1 to 1 where 1 = 45 degrees and positive = the rod swings towards +x, times `scale` (with `"relative": true` on the
output: its angle against the rod before it, for parts that hang one from the other), added to
the slider's value like the output of a spring; use it in key shapes (a rotate or lattice shape on that slider). It runs on a fixed step of
1/120 s with the output interpolated, so it is the same at any frame rate; a frame longer than 0.1 s counts as 0.1 s.

`"bend": "<curve node id>"` makes the chain bend one drawn strand as a whole: the control points of that `curve` node follow the joints of the chain
(the strand's direction, `from` -> `to` of the curve, is the direction in which the chain hangs at rest, and its length is scaled to the chain's), so a
single mesh with several rows under the curve bends smoothly, like a lock of hair or a skirt, instead of turning in separate pieces. A chain with
`bend` may have no outputs.

## layers.json (pictures instead of a PSD)

`editor/puppet_cli.gd import-layers` (and `PuppeteerRigBuilder.import_layers`) makes a figure from a folder of PNG pictures described by one file:

```json
{"width": 1024, "height": 1536, "layers": [
  {"name": "Hair back", "file": "hair_back.png", "x": 180, "y": 40},
  {"name": "Face", "file": "face.png", "x": 300, "y": 220, "group": "Head"},
  {"name": "Eye L", "file": "eye_l.png", "x": 380, "y": 420, "group": "Head", "visible": true, "opacity": 1.0}
], "picture": "art.png"}
```

`picture` is optional: the whole picture the layers were cut from (PNG, JPG or WebP, same size as the canvas, inside the folder). It is not part of
the figure; the import uses it to say how much of the character is in a layer (`PuppeteerCoverage`).

Layers are listed from the back-most to the front-most. `x`, `y` place the picture's top left corner on the canvas (default 0, 0); `group` is a
path (`"Head"` or `"Head/Hair"`) and becomes a part; names (with the group) must be unique, because the names are how the figure is kept in step
with the pictures when the import is run again (the rig is kept, as with a PSD). Files must lie inside the folder of `layers.json`.
The figure's origin is the middle of the canvas, y points down.

## hit_areas, standard

`hit_areas`: `{"id", "node"}`, a mesh that counts as a clickable region. `standard` maps the usual names to this figure's
slider ids so blinking, breathing, looking at the mouse and lip sync work without setup: `eye_open_left`, `eye_open_right`,
`look_x`, `look_y`, `mouth_open`, `mouth_smile`, `mouth_width`, `mouth_x`, `mouth_corner`, `mouth_round`, `breath`, `angle_x`, `angle_y`, `angle_z`.
`mouth_width` (-1 pursed to a small "o", 1 pulled wide) is driven from the vowels of a voice; `mouth_x` and `mouth_corner` (a mouth to one side, one corner up) are only recognised (Iki's `ParamMouthX`, `ParamMouthCorner`).

## notes

`{"id", "text", "point": [x, y], "node", "pose": {slider id: value}, "done", "motion": {"id", "time", "until"?}?, "arrow": [x, y]?}`: remarks pinned in the Studio
(see `editor/notes.gd`). Not part of the figure: the import for games leaves them out, nothing reads them at run time.

## Results of the AI helper (takes)

A folder `takes/take-N/` of a commission holds `figure.puppet` (this format, backend `puppeteer`), optional pictures (png, jpg, webp)
named by its `textures`, an optional `report.md` and an empty `READY` file written last. Nothing else is allowed. Keys such as `script`,
`resource`, `path`, `url`, `source` and text with `res://`, `user://`, a URL, `../` or an absolute path are refused (see
`editor/take_check.gd`).

## Saving as `.iki`

The Studio can save a copy as an `.iki` model (see `editor/iki_export.gd`). Iki cannot carry `hit_areas`, `draw_order` key shapes, blend
modes, `curve` nodes (saved as lattices), nested lattices, or two-slider key shapes on a group; the Studio lists these when saving.

## Other kinds of figures (backends)

`"backend": "puppeteer"` (default) is played by `PuppeteerRuntime`. Another system can play its own models through the same
`PuppeteerFigure` by deriving from `PuppeteerBackend` and registering a factory in `PuppeteerFigure.backend_factories`. The
`.puppet` file of such a figure holds only `"backend": "<name>"` and the path of the model; the Inspector, scripts and the
AnimationPlayer work the same.

`"backend": "cubism"` is the Live2D Cubism backend (`backends/cubism_backend.gd`): the file holds only
`{"format": "puppeteer-figure", "version": 1, "backend": "cubism", "model": "<path of the .model3.json, relative to this file>"}`.
Motion ids are `Group/Number` (as in the model3.json), expression ids are the expression names, hit area ids the names from the
model3.json. Slider names and groups come from the model's `.cdi3.json`.
