# Puppeteer (2D figures)

Optional package `misc/noa/packages/puppeteer` (GDScript only; the one engine addition is `PackedMath.vec2_warp`, which the
package uses when the build has it and replaces with a script loop when it does not). It plays animated 2D figures:
layered art on meshes, sliders with key shapes, warp deformers, masks, spring physics, expressions and motions. The user
documentation is `addons/puppeteer/README.md`, the file format is `addons/puppeteer/FORMAT.md`.

## Why an own format

Live2D's `.moc3` is a closed format. Its model data is evaluated only by Live2D's Cubism Core, a proprietary library that
comes in Live2D's SDK download and may not be passed on (Live2D Proprietary Software License Agreement: no sublicensing,
bundling or reverse engineering; a game that uses it needs a Publication License, small-scale developers can be exempted,
"Expandable Applications" cannot). A converter would need to read `.moc3` itself. So Puppeteer has its own open format and
runtime, and Live2D models are meant to be played through Live2D's own SDK as a second backend, never converted.

Inochi2D (BSD-2 libraries, open format) was looked at as the base. Its JSON payload is not documented (only the container and
blending are), the schema lives in the code and is still moving, so the format here is small and written down. An importer
for Inochi2D's `.inp` can be added later from its BSD-2 reference code.

## How it is built

- `PuppeteerBackend` is the one interface (parameters with group, range and default, parts, expressions, motions, hit areas,
  `advance`). `PuppeteerFigure` (Node2D) only talks to it, so Inspector, scripts and AnimationPlayer work the same for every
  backend. `PuppeteerRuntime` is the own player.
- The Inspector list comes from `_get_property_list` of the node: `parameters/<id>` with the real range, a subgroup per parameter
  group, the default as revert value. Only values that differ from the default are written to the scene file.
- Evaluation: key shapes (1 or 2 parameters, linear / bilinear) give part transforms, mesh vertex offsets and warp
  lattice offsets; vertices go up through warps and parts; only what changed is recomputed. Vertex work uses `PackedMath`.
- Drawing: unmasked meshes that follow each other in the draw order and share a picture and blend mode are merged into one
  triangle array (one draw call). A masked mesh sits in a canvas item inside a clip group (`CANVAS_GROUP_MODE_CLIP_ONLY`)
  that draws the mask meshes. A mesh hidden where other meshes cover it (`occluded_by`, an inverted mask) sits in a
  `CANVAS_GROUP_MODE_TRANSPARENT` group; see "Occlusion" below.

## PSD import (stage 2a)

`editor/psd_layers.gd` reads layers, groups, ids and pixels of a PSD (own reader; PR 418's reader can replace it once merged).
`editor/rig_builder.gd` packs the layers into an atlas, builds one mesh per layer (outline with `BitMap` and `Geometry2D`,
interior points, Delaunay) and writes the `.puppet`. An update matches layers by id, path, name (in that order) and keeps all
rig data; the report lists added, removed, resized and moved layers. Editor scripts are skipped at export (`editor/export_filter.gd`).
Tested with a PSD the test writes itself (`tests/run_psd.gd`); the file dialogs in Project > Tools were not clicked through.

## Studio (stage 2b, part 1)

Navigation (0.18.0): `editor/step_nav.gd` (`PuppeteerStepNav`) is the side panel's navigation: four steps (Layers, Rig, Motion, Test) with sections, and Notes and AI helper
as side buttons; the pages stay in a `TabContainer` with its tab bar hidden. The start screen, the folded rig groups (nodes with a `preset` key) and the Advanced switch
are in `studio.gd` (the layer list shows in the Layers and Rig steps, the motion panel's `timeline_box` is moved below the figure, the Test step switches on
`PuppeteerFigure.preview_life` so blink, breath, calm idle, mouse look and a `PuppeteerSpeaker` sample run inside the editor); `tests/run_studio_ux.gd` checks them and `tests/shot_studio_ux.gd` takes pictures of every page.

`editor/figure_document.gd` (`PuppeteerDocument`) holds the open figure, its pictures and the undo history; every edit is one
`apply()` call (one undoable step, drags merge by key) and nothing in it knows about windows, so scripts or the editor's MCP
server can call the same functions. `editor/studio.gd` is the main-screen tab (tree, sliders, toolbar, PSD watcher),
`editor/studio_view.gd` the view (grid, zoom, pan, picking, selection outline). The PSD watcher compares the modified time with
the one the figure is up to date with, waits until time and size stay the same on two checks and the file reads completely
including its merged picture, then merges (asks first if there are unsaved changes). Tested without a window by
`tests/run_studio.gd` (document, undo, saved copy, window built from a figure, mouse events fed to the view, watcher with a
half-written file); the editor tab itself and real painting programs are not tested yet.

## Key shape editing (stage 2b, part 2)

`editor/key_shapes.gd` (`PuppeteerKeyShapes`) holds the pure functions on the document's `bindings`: find, evaluate, make a
key (a new key on an existing binding resamples the old shape, so nothing changes visibly), set a value, move points, remove a
key; one or two parameters. `PuppeteerDocument` wraps them in undoable steps (`add_key`, `set_key_value`, `add_offsets`,
`remove_key`, `remove_binding`; a drag shares a merge key). `editor/key_panel.gd` is the tab; `studio_view.gd` draws and
moves handles. Moving a point on screen needs the change in the point's own space: `PuppeteerRuntime.map_to_figure()` carries
points through the parents as they are now, and the view solves for the stored offset with a numeric Jacobian, so a point
follows the pointer through a turned warp and a tilted part. `tests/run_keys.gd` covers the functions (inserting keys keeps
the shape everywhere, 1D and 2D), undo steps, and the mouse (events fed to the view: drag, box select, two parameters,
numbers for a part). Still missing: viewport gizmos for part transforms.

## Opening `.iki` files (stage 2b, part 3)

`editor/iki_import.gd` (`PuppeteerIkiImport.import_file()` / `import_model()`) reads the open `.iki` character format of the
[Iki project](https://github.com/zeikar/iki) (MIT, format version 1; other versions are refused with a message). The Studio's
Open button takes `.iki` files: the model becomes a new, unsaved figure (`<name>.puppet` next to it; Save asks before replacing
a file) and the import report opens in a window. Only data is read (JSON, embedded PNG/JPEG/WebP pictures with size limits);
nothing in the file is executed or loaded as a resource, external picture links are not fetched.

Conversion: y is flipped and angles change sign. Every part becomes a mesh with its position, size and turn baked in; a part
with transform key shapes gets a wrapper that turns about the part's centre (exact, also for rotated parts with scale key
shapes). Matrix deformers become parts, warp deformers warps, vertex shapes (1D, 2D) become `offsets` key shapes, clip masks
become masks, occlusion becomes `occluded_by` plus a key shape on `occlusion`, parameters, expressions, motions and loops carry over, spring physics become springs, the standard parameter map
is filled from the Live2D-style ids. What does not carry over is listed in the report, never dropped silently: **not carried
over**: chain physics, parts with unreadable pictures or broken meshes;
**approximated**: a matrix deformer under a warp (rigid in Iki, bent with the warp here), several scale key shapes on one
channel (summed in Iki, multiplied here), spring physics (converted to frequency and damping, inputs normalised differently),
inputs in "lag" mode.

`tests/run_iki.gd` writes a small model by hand and compares every vertex of every part, for four slider settings, with an
independent evaluation of the Iki rules (translate, rotate, scale added to the part's values, matrix and warp deformers,
vertex shapes): the largest difference is under 0.02 px. It also checks the refusals and the Studio. With a path after `--` it
converts any file and prints the report (all ten example files of the Iki project convert and load locally; none of their art
is in this repository). `tests/shot_iki.gd` takes a picture of the Studio with a file open. The Iki project's format
description and auto-rig values are the starting points for own presets later; credit and the MIT notice are in the package's
`LICENSE.md`. Not checked: that the pictures match Iki's own web player pixel by pixel (no reference render here).

## Lattices, curves and presets (stage 2c)

`editor/deformer_tools.gd` (`PuppeteerDeformers`) puts layers under a new lattice (`warp`), `curve` or group (`part`) and takes them out
again; the new node takes the layers' place, so nothing changes until key shapes move it. `PuppeteerDocument.add_lattice()`,
`add_curve()`, `add_group()`, `remove_deformer()` make each one undoable step; `add_fan()` (0.25.0, `PuppeteerDeformers.add_fan`) fans layers out about a pivot on a slider (a wing: one group per feather, each turning a bit more than the one before; the pivot in figure units or in pixels of the source picture), also `puppet_cli call <figure> add_fan ...`, and `puppet_cli render --same-frame` draws all pose tiles in one frame so a wing that opens does not look like a head that moves; the Studio's **Rig** menu calls them for the selected
layer and then selects the new node so its points can be dragged (Key shapes tab). The `curve` node type is a warp for the runtime
(`PuppeteerRuntime.curve_points()`: Catmull-Rom centre line, points keep their place along the line and their distance to it).

`editor/presets.gd` (`PuppeteerPresets`) recognises layers by role from their names ("Eye L", `eyeR`, `iris_L`, `Brow R`, `HairFront`,
`hair back`, `Hair Side L`, `lip lower`, `Mouth open`, `Nose`, `Face`, `Body`, ... camelCase, spaces and underscores all work) and adds:
head tilt, turn and nod (`ParamAngleZ/X/Y`: features slide over the face, the nose most, hair in front a little and hair at the back
the other way for depth; the tilt turns the whole head about the chin), blink per eye (`ParamEyeLOpen/ROpen`: the upper lid comes down while the lower lid stays; a layer named like "Eye closed L" is the drawn shut eye, without one
the preset generates a closed eye of its own: a tapered stroke along the lower contour of the eye, with the thickness and colour sampled from the
upper lash, plus a lash tip on the outer side. A copy of the lash is drawn in front of the iris so it stays visible while the eye is half shut. There is no
cross-fade, so no ghost of both is seen: at about 12 % open the closed eye takes over, first flatter and thinner, and grows into its full
thickness and curve as the eye shuts, so the lash does not jump). The iris is not squeezed: it keeps its round shape, is clipped by the eye layer of its side (a mask), and is hidden when the closed eye takes over, gaze (`ParamEyeBallX/Y`), mouth (`ParamMouthOpenY`: lower lip drops, the inside opens), breathing, and hair sway
(`ParamHairSway`: lattices for back and front hair, curves for side locks, plus a spring that follows `ParamAngleX`). All of it is
one undoable step; a preset whose slider already exists is skipped, so running it twice changes nothing. The numbers (how far
things slide, in head heights) are own choices written for anime style figures, with the proportions of the Iki project's auto-rig
description as the model (credit in the licence file); they are a starting point to look at and then change by hand. Assumed: the
layers lie in one space (at the top or in groups without their own transform) and name their side as the figure's own.

`tests/run_presets.gd` builds a figure from plain rectangles and checks the roles, every tool and undo, that the rig changes nothing
at rest (apart from the mouth's inside, which is shut on purpose), and that each slider moves the right layers the right way (blink
per eye, nose slides more than the eyes, back hair the other way, tilt about the chin, lower lip drops, hair swings from its top, side
lock bends along its curve), plus the curve maths (identity at rest, a quarter turn, a lifted middle). `tests/shot_presets.gd` strips
the rig from an `.iki` model, adds the presets and takes a picture. Not checked: how it looks on real art other than that one local
model (its eye variants then show stacked, since the rig that hid them was stripped), the Rig menu with a real mouse, mouth smile,
eyebrows moving, cheeks.

## Saving `.iki` files (stage 2d)

`editor/iki_export.gd` (`PuppeteerIkiExport.export_file()` / `export_document()`) writes the open figure as an Iki model (format
version 1) so other tools that read the format can use it. The Studio's **Save as .iki...** button picks the file, writes a copy
(the figure itself and its `.puppet` file are not changed) and opens a report window when anything could not be carried over. The
result of the call carries the same report (`skipped`, `approximated`, `parts`, `deformers`), so a script can read it too. Before
a file is written, `check()` runs the rules of the Iki validator over the model (regular lattice grids, ascending key stops, ids,
masks, physics, motions, texture data URIs, vertex limits); a model that breaks one is not written and the error says which.

Conversion is the importer's mirror: y is flipped and angles change sign; a part becomes a matrix deformer (about its origin) over
a layer with baked local vertices; a lattice becomes a warp deformer (also one whose resting points are unevenly spread, as long
as columns and rows line up); one-slider key shapes become `warps`, two-slider shapes `warp2d`; scale key shapes are converted
from multiplied to added; springs become Iki physics (frequency and damping to stiffness and damping); expressions, motions and
loops carry over (keys clamped into the clip, a motion called "Idle" renamed). Listed in the report, never dropped silently:
**not carried over**: hit areas, draw order key shapes, occlusion when a layer is both masked and occluded or an occluder is itself masked or occluded (Iki forbids both), occlusion on a slider that is a spring's output, blend modes other than normal, opacity or other key shapes on two sliders
for a group, masks that are themselves masked, a second two-slider shape on one lattice, layers with more than 65536 vertices,
loop curves for sliders Iki keeps procedural (blink, breath, ambient sway); **approximated**: curves (saved as a lattice that follows
the curve, so the shape is close but not exactly the same), a lattice inside another lattice (rides the outer one rigidly), hidden
layers (opacity 0), mask-only layers (Iki draws them), non-linear group key shapes (saved as a straight line between the ends of the
slider), spring "kick" and normalisation, wrapping sliders, standard parameter names that differ from Live2D-style ids.

`tests/run_iki_export.gd` builds a figure with the presets, saves it, reads the saved model back through the importer and compares
every vertex with the independent Iki evaluator of `tests/run_iki.gd` for five slider settings (largest difference 1 px, only at the
side hair curves; everything else exact), checks that the report names each loss, the refusals (other backend, no pictures,
empty figure) and the checker, and the file round trip through the Studio (231 checks). With a path after `--` it re-saves any `.iki`
file and prints the report (local: several of the Iki example files re-save with one or two approximated items, spring
normalisation and a lattice or two). Not checked: that Iki's own web player shows a saved file the same way (no reference render
here). **Checked against Iki's own validator (0.26.0):** the published `@ikijs/format` 0.18.0 (MIT, still format version 1) was unpacked from
npm and its `parseIkiModel` run over our re-saves of the 14 current Iki example models, Hana and Pomi: all accepted.

**Update to Iki 0.18.0 (0.26.0).** Since the first review only new standard parameter ids were added to the format. The importer reads
all 14 current example models (the report lists only what it did before: a matrix under a warp, spring approximations) and files from older
versions of the format open as before. New: the standard ids `ParamMouthWidth`, `ParamMouthX` and `ParamMouthCorner` are recognised on import
and written on export (`mouth_width`, `mouth_x`, `mouth_corner`), and the preset set has a ninth preset, **mouth width** (pursed to wide: the
mouth and lips scale about the mouth's centre, linear so the `.iki` export stays exact). The vowels of the voice box drive it (`u`/`o` narrow,
`i`/`e` wide). The Hana demo has it.

## Physics, expressions and motions in the Studio (stage 2e)

Three more Studio tabs edit the time-based data of a figure. `editor/anim_edits.gd` (`PuppeteerAnimEdits`) holds the edits as plain
functions on the document dictionary; `PuppeteerDocument` wraps each in one undoable step (a refused edit changes nothing and makes
no step; dragging a number merges into one step). The panels (`editor/physics_panel.gd`, `expression_panel.gd`, `motion_panel.gd`,
base `timed_panel.gd`, drawing in `timeline_view.gd`) only call the document.

- **Physics**: list of springs, add (output slider, first input, weight), frequency, damping, kick, output scale, inputs with weights,
  remove, **Try** (swings the first input slider and back so the spring can be watched). Rules kept from the Iki format so a figure
  can still be saved as `.iki`: one spring per output slider, an output is never an input anywhere, input differs from output.
- **Expressions**: add, **Set from sliders** (entries are the differences of the sliders to their defaults, "add"), entries with blend
  `add` / `multiply` / `overwrite`, fade time, **Show** / **Hide** on the figure.
- **Motions**: add, length, loop, fades, a timeline with each curve scaled to its slider's range and a draggable playhead (the sliders
  then show the motion at that time), **Key sliders here** (keys every slider that is away from its default or already has a curve),
  per curve interpolation (`linear` / `smooth`), remove key / curve / motion. **Play** runs the motion through Godot's
  `AnimationPlayer` on the figure (`PuppeteerDocument.motion_animation()` makes the `Animation`, tracks `<figure>:parameters/<slider>`)
  and the sliders follow, the same route a game's `AnimationPlayer` takes; **Save as Animation...** writes the `Animation` as a
  `.tres` (tracks `.:parameters/<slider>`: use the `PuppeteerFigure` as the player's root). Smooth curves are written as 8 short linear
  steps per segment (within 0.5% of the curve); the motion's fade in and out are not part of an `Animation`.

Removing a slider now also removes its motion curves, expression entries, springs and standard names (it left dangling references
before); `PuppeteerFigureData.validate()` checks ids, known sliders and key order of springs, expressions and motions.

`tests/run_anim.gd` (79 checks) covers every edit, refusals, undo and merging, capturing from sliders, sampling like the runtime, the
`Animation` and an `AnimationPlayer` driving a figure (value at 1 s, a smooth curve within 0.5%), and validation.
`tests/run_panels.gd` (39 checks) drives the Studio tabs: lists follow the document, buttons make undoable edits, a mouse click on the
timeline moves the playhead and the sliders, Play/Stop with the player in the view, Save as Animation (the `.tres` loads again). Pictures:
`tests/shot_panels.gd`. Not checked: real mouse use of the tabs (dragging the playhead, file dialog), how a spring looks on real art,
playing a saved `Animation` in a running game's `AnimationPlayer` on a scene other than the test's, the pinned notes (next PR).

## Pinned notes (stage 2f)

`editor/notes.gd` (`PuppeteerNotes`) and the Studio's **Notes** tab (`editor/notes_panel.gd`; pins drawn by the view): press "Pin a note",
click the figure, type what should change. A note keeps the place (figure units), the layer under the pin, the pose (every slider that is
not at its default) and, when the Motions tab is open on a motion that is not playing, that motion and its playhead time. Selecting a note
(in the list or by clicking its pin) puts the sliders back to its pose. Notes can be marked done; they are one undo step each, typing merges.
They are stored in the figure document under `notes` and saved with the `.puppet` file. **They are left out when the figure is imported for
a game** (`PuppeteerFigureData.from_file(path, errors, false)`), and not saved to `.iki`.

**Write brief...** writes the open notes as a Markdown text (`PuppeteerNotes.brief()`, English; the person's note texts are copied
unchanged): number, text, place, layer, pose, motion and time. It is the text the AI helper hands to its agent as the revision
request (`revision-N.md`), and it works as well for a human artist. The helper adds a picture of each note (see "AI helper, stage 2").
Not done: moving a pin by dragging.

**Stretch, arrow and fixed notes (0.26.0, ideas from Kanadeus' note tools; own code).** A note on a motion can have an **Until** time (the
change is wanted from the pinned time to that time; stored as `motion.until`, `PuppeteerNotes.set_until`) and an **arrow** (**Draw arrow**:
click where the pinned part should go; stored as `arrow: [x, y]`, `set_arrow`; drawn in the view and in the note pictures; the brief says how
many units right/left and up/down). Notes marked done are not forgotten: a revision request ends with a section "Notes that are fixed" that
tells the agent to keep those results as they are (`PuppeteerNotes.fixed_lines`).

`tests/run_notes.gd` (57 checks): the data functions (only moved sliders kept, refused points, numbering, done notes out of the brief),
undo and merging, saving and loading keep the notes, the game's figure data has none, and the Studio tab with a mouse click on the view
(pin, text, pose comes back, click on a pin makes no new note, done, brief file, remove and undo). Picture: `tests/shot_panels.gd -- x.png notes`.

## AI helper, stage 1 (optional)

An optional tool of the Studio, **off until the person turns it on** (Helper tab > Set up..., consent stored in the Editor Settings of the
computer, `puppeteer/ai_helper/*`, never in the project; `editor/ai_settings.gd`). The design is a folder hand-over: GodotN never starts an
agent, never contacts a service, never asks for or stores a key, and contains no model name or provider. Nothing of it is in an exported
game (editor scripts are left out by the export filter).

- `editor/commission.gd`: **Write commission** creates `res://.puppeteer/commissions/<name>/` with `BRIEF.md` (English; the person's
  description is copied word for word inside a longer code fence; rules: work only inside this folder, no `res://` or paths, take layout,
  write `READY` last), `FORMAT.md`, `validate.gd` (run by the agent with `godot --headless -s validate.gd -- takes/take-N`), `input/figure.puppet`
  (a plain copy without `source` links and notes) and for "revise" kind `input/notes.md` (`PuppeteerNotes.brief`). The commissions folder gets
  its own `.gitignore` (`*`) and `.gdignore`.
- `editor/take_check.gd`: strict check of a result before anything reads it: flat folder, plain file names, only `figure.puppet`,
  `report.md`, `READY`/`REJECTED` and pictures, no links, size limits (picture sizes read from the header without decoding, JSON depth,
  node/parameter/binding counts, string lengths), forbidden keys and path-like strings, backend `puppeteer`, then `PuppeteerFigureData.validate`.
- `PuppeteerDocument.accept_take(dir)`: checks again, replaces the figure (keeping `source` links and notes), one undo step.
- Helper tab (`editor/helper_panel.gd`): set-up dialog, first-send warning, commissions list, Open folder, Copy instruction, takes
  (polled once a second), what a take changes, its report, Accept / Reject.

`tests/run_helper.gd` (93 checks) covers the checks above, a real second Godot process running the commission's `validate.gd`, accept and
undo, and the tab. Picture: `tests/shot_panels.gd -- x.png helper`. Stage 2 (below) adds the revision loop, the comparison and note pictures. Not verified with a real agent.

## AI helper, stage 2 (revision loop, comparison, note pictures)

- **Revision loop** (`PuppeteerCommission.add_revision`, button "Add revision from notes"): inside an existing commission the person can ask
  again from the open notes. It writes `revision-N.md` (the newest N is the current task; `BRIEF.md` says so), a fresh plain copy of the
  figure as it is now (`input/figure-rN.puppet`, which contains earlier results the person accepted), the pictures of the notes and the
  number of the next free take. The person's extra words are copied word for word. "Copy instruction" names the newest revision.
- **Picture of the frame** (`editor/frame_picture.gd`, `PuppeteerFramePicture`): for each open note a 512 x 512 picture of the figure in the
  note's pose with a numbered ring on its place, written as `input/pictures/note-K.png` (first request) or `input/pictures-rN/note-K.png`
  and named in the notes text. Needs a renderer; in a headless run no pictures are made and the text still works.
- **Comparison** (`editor/take_preview.gd`, `PuppeteerTakePreview`, button "Compare..."): the open figure and a result side by side in a
  window, one set of sliders drives both, plus one expression and one motion (applied where a figure has them; sliders that only one has are
  marked "(new)" or "(removed)"). "Accept this result" there is the same one-undo-step accept. Nothing in the open figure changes.
  With more than one result in the commission the left view can also hold an earlier result instead of the open figure ("Left: ..."), so two
  results can be compared with the same sliders, expression and motion (0.26.0, idea from Kanadeus' compare view).

`tests/run_helper.gd` now has 129 checks (revisions, pictures, the preview's sliders/expression/motion, the panel flow). `tests/shot_frame.gd`
(needs xvfb and GL Compatibility) checks that the note picture is really drawn with its ring and saves it and a picture of the preview.
MCP stays out for now. Not verified with a real agent.

## Fixes after the first PC test (0.12.1)

- The Motions tab's **Play** did nothing in the real editor: the editor takes panels out of the tree and puts them back at start-up, and the
  panel freed its preview player when it left the tree. The player is now made when it is needed, and leaving the tree stops a running
  preview. The other panels hold nothing that is freed on leaving the tree (the Studio's and the helper's timers keep running; tested).
- **Spring physics rest while the Key shapes tab is open** (`PuppeteerFigure.physics_enabled`, `PuppeteerBackend.set_physics_enabled`), so a
  point on a leaf does not keep swinging away from the mouse. They run again on every other tab.
- `tests/run_panels.gd` (52 checks) takes the Studio and the motion panel out of the tree and back, with and without a running preview.
- `tests/measure_large.gd` measures a drag event on a synthetic figure (the demo figure plus copies of its head mesh). Cloud numbers
  (4 cores, headless, CPU ms per event): 13 meshes 1.65 ms, 163 meshes 8.4 ms, 313 meshes 15.3 ms. Most of it (80 %) is the rebuild of the
  figure after each edit, not the edit itself (0.13 / 0.76 / 1.40 ms). Godot accumulates mouse motion to one event per frame, so 160 meshes
  fit in a 60 fps frame; a drag that updates the existing figure in place instead of rebuilding it would be the next step if needed.

## Dragging points in place (0.12.2)

A drag only changes the values of a key shape. `PuppeteerDocument.add_offsets` now tells its listeners `changed("bindings")`, and the Studio
hands the document's key shapes to `PuppeteerFigure.apply_binding_values` (`PuppeteerBackend.apply_binding_values`, implemented by
`PuppeteerRuntime`) instead of rebuilding the figure. The runtime compares the key shapes with the ones it has: if only values differ
it takes them and marks those key shapes dirty (the next frame evaluates them), otherwise (a new key or key shape, other sliders or nodes,
another backend) it answers false and the Studio rebuilds as before. Undo, redo and every other edit still rebuild.

Cloud numbers (`tests/measure_large.gd`, headless, 4 cores, ms per drag event including the next frame that evaluates the change; before
in brackets): 13 meshes 0.26 (1.7), 163 meshes 1.6 (8.4 + frame), 313 meshes 3.0 (15.3 + frame). Drawing on a real GPU is not included.
`tests/run_drag.gd` (20 checks) drags 30 random events on a figure with 53 meshes and compares the in-place result with a figure built from
scratch in four poses (difference < 0.0001), checks that the backend object is the same (no rebuild) for value changes and different after a
new key, undo and redo, and the refusal rules.

## Occlusion (0.12.4)

A mesh can be hidden where other meshes cover it: `occluded_by` lists mesh ids and `occlusion` (0 to 1, default 1) says how much; a key
shape on the property `occlusion` changes the amount with a slider (the values multiply, like opacity). This is what Iki calls occlusion
(a pout hidden when the mouth opens, an arm behind the body). It is an inverted mask: the mesh is drawn into a canvas group in
`CANVAS_GROUP_MODE_TRANSPARENT`, then each occluder is drawn over it with a small shader (`blend_mul`) that multiplies the group's alpha
by `1 - coverage * amount`, where coverage is 1 where the occluder's picture times its opacity is at least 0.5 (smooth over a narrow
band). Several occluders multiply, which is the union of their shapes. An occluder is drawn into the buffer only; its own picture is drawn
where it normally is (set `mask_only` to hide that). A mesh uses `masks` or `occluded_by`, not both (`PuppeteerFigureData.validate`).
Cost: an occluded layer that the occlusion can change costs one canvas group (a buffer that is cleared and composited) plus one triangle array
per overlapping occluder, which the PC test measured at about 2.7 extra draw calls and 20 to 30 microseconds of GPU time per layer
(200 figures with 2 of 13 layers occluded: 3.9 to 12.1 ms in Forward+ before 0.12.6). Since 0.12.6 the group is only used while it
can change the picture: with an amount of 0, with no occluder that overlaps the layer's bounds, or with an occluder that is
see-through (opacity under 0.46), the layer is drawn like any other mesh (batched, no group). While it is used, only the overlapping occluders are drawn
and each one is given the area it can matter in as its rectangle, so the buffer is not fitted to a big occluder such as a head. What stays:
a group per layer while an occluder covers it (since 0.12.7 the buffer clear of that group covers only its own rectangle, see below). Layers with the same occluder are not merged into one group: they can have different amounts, and a merge would change the draw
order when other layers sit between them. In a headless run (dummy renderer) the shader is not set. `tests/measure_occlusion.gd` counts it: for the same 200 figures in the cloud (GL Compatibility, software rendering) the draw calls went from
960 to 2040 (2.7 per layer) before 0.12.6 and to 1680 (1.8 per layer, the layers whose occluder always overlaps) after, the frame time (software, only comparable between the runs)
from 105 ms to 319 ms before and 191 ms after; the GPU numbers of the PC test are the ones to go by. The importer sets it from `.iki` and the exporter writes it back.
`tests/run_occlusion.gd` (25 checks with a window: it reads the picture back and checks pixels for the amounts 0, 0.5 and 1, two occluders,
a see-through occluder, something drawn behind, and a key shape on a slider; 16 headless: format and evaluation) and the occlusion part of
`tests/run_iki_export.gd` (round trip, rules).

Not carried over from `.iki` after this step: chain physics (`physicsChains`; none of the twelve example models uses them, and a chain needs
a physics type of its own), which stay in the report.

### Cost per figure and what 0.12.7 changed

What occlusion costs, to plan crowds by (PC numbers from the 0.12.6 test, 200 Pomi figures with 2 occluded layers each, so 400 groups; the GPU
was shared with another program, so treat them as rough): about 8 to 11 ms more per frame in Forward+ and 7.5 to 8 ms in Mobile and Compatibility,
that is **about 0.04 ms (40 microseconds) per figure, 0.02 ms per occluded layer that an occluder currently covers**. That is nothing for a
scene with a few figures and noticeable for a crowd. Layers that nothing covers at the moment cost nothing extra (they are drawn like any other
mesh), so a crowd in which the occluder is mostly away from the layer is cheaper than this worst case. For a crowd, a figure without the occluded
layers (or without the `occluded_by` entry) costs the normal price.

0.12.7 takes out the largest part of the fixed price of a group that could be found without changing the picture. Both canvas renderers cleared
the **whole back buffer** (the full screen, 5.7 MB at 1600x900) once for every group; the clear is now limited to the group's own rectangle plus a 2 pixel
margin (`drivers/gles3/rasterizer_canvas_gles3.cpp`, `servers/rendering/renderer_rd/renderer_canvas_render_rd.cpp`), which is all the group
composite reads, so the picture is the same. The region path of the OpenGL clear now turns blending off while it fills (it was never used before and
would have blended; `drivers/gles3/storage/texture_storage.cpp`, `drivers/gles3/effects/copy_effects.*`). The bounds of a layer's points, which
decide whether an occluder overlaps, are found with four `PackedMath` calls instead of a loop in the script. In the cloud (GL Compatibility on software
rendering, only comparable between runs) the 200 figures went from +86 ms to +28 ms of frame time with occlusion; the PC numbers will be lower
and are the ones to go by. The Vulkan renderers (Forward+, Mobile) could not be built or run in the cloud, so that change is untested there until the PC test.

Looked at and not done: merging the groups of different layers into one (an occluder would then also erase the other layer's pixels, and
the draw order between the layers changes), baking a figure that does not move into a texture (not the same picture, and it needs a rebuild at every
change), testing triangles instead of bounds (more script time than it saves in a moving crowd), and a switch that turns occlusion off for far
figures (it changes the picture, so it would have to be an option the developer turns on; not built).

### Soft edges in Compatibility (0.12.6)

The PC test found that in the Compatibility renderer a layer with a soft alpha edge (Pomi's blush) became a hard-edged patch as soon as it was in
a group. The cause is in the engine: the canvas groups of the OpenGL renderer are buffered in the render target's "back buffer", and for a window
or viewport that is not transparent that was `GL_RGB10_A2`, which has 2 bits of alpha (4 steps). The back buffer is now `GL_RGBA8` unless the target
is a float (HDR) one (`drivers/gles3/storage/texture_storage.cpp`); the colours of the screen copies lose 2 bits each, which the
8-bit screen does not show. The eraser shader also scales the colour with the alpha, since the group's buffer holds premultiplied colours.
`tests/run_occlusion.gd` has soft-edge readbacks against the same layer without occlusion (an occluder somewhere else, half covered, an amount of 0.5). An engine
without the change shows the hard patch in Compatibility; Forward+ and Mobile (Vulkan) use another buffer and were not affected.

### Setting it in the Studio (0.12.5)

The Studio's **Rig** menu has three entries for the selected picture layer: **Hide selected layer behind other layers...** opens a list
of the other picture layers (layers that are masked or themselves occluded are left out, Iki allows neither) with a slider for the
amount; **Remove occlusion of selected layer**; and **Selected layer only masks and occludes (not drawn)**, which sets `mask_only` for a
helper layer that should hide others without showing itself (a hidden layer, by the check box, does the same). Each is one undo step
(`PuppeteerDocument.set_occlusion`, `set_mask_only`; the rules are in `PuppeteerOcclusionTools`). A slider changes the amount through a key
shape on the property `occlusion` in the Key shapes tab. Saved as `.iki`, an occluder that is hidden is reported: Iki saves it with opacity 0
and so it covers nothing there.

### Figures inside a CanvasGroup

A figure (or a node that holds one) can sit inside a `CanvasGroup`, also inside two or three nested ones: since the engine supports
nested groups (up to 4 levels, see `DIFFERENCES_FROM_GODOT_4_8.md`), the occlusion groups of the figure are drawn into the buffer of the
group around them and come out the same as outside (`tests/run_occlusion.gd`, `test_in_canvas_groups`: 0, 1 and 2 levels). Beyond
4 levels the engine warns and draws the deeper groups as part of the group around them.

## Motions preview

**Pace and section (0.26.0, idea from Kanadeus' preview controls).** Next to Play the Motions tab has a speed (full, 1/2, 1/4), "Section from
here" / "Section to here" (the playhead sets the start or end), "Repeat" (loops the section) and "Clear". The section is only for looking: it
is not saved and the motion itself is not changed; it is reset when another motion is chosen. The timeline shades the section.

Playing a motion in the Motions tab stops when another tab is opened or another figure is loaded (it used to go on in the hidden tab).

## Live2D Cubism backend (stage 3)

Live2D models are **played, not converted**: the binary `.moc3` is not publicly specified and Live2D's licence forbids reverse
engineering, so Puppeteer neither reads nor converts it. `backends/cubism_backend.gd` (`PuppeteerCubismBackend`) wraps the
community extension gd_cubism (`GDCubismUserModel`, `GDCubismParameter`, `GDCubismPartOpacity`) behind the same
`PuppeteerBackend` interface as the own player. The class is looked up by name when the figure loads, so the package has no
build-time dependency; without the extension the figure shows a configuration warning that names it.

`backends/cubism_files.gd` reads the plain JSON files of a model: model3.json (files, hit areas, EyeBlink and LipSync groups),
cdi3.json (names and groups of parameters and parts) and the length of each motion (motion3.json `Meta.Duration`). The standard
sliders (`eye_open_*`, `mouth_open`, `look_*`, `angle_*`, `breath`) are mapped from Cubism's standard ids and from the model's
blink and lip sync groups, so blinking, looking at the mouse and lip sync work. The figure drives time itself
(`playback_process_mode` manual, `advance()` per frame). Direct slider control uses `parameter_mode` NONE_PARAMETER; playing a
motion switches to FULL_PARAMETER and back when it ends, restoring the values the figure had set (the class reference says each
mode disables the other's way of control).

`editor/cubism_tools.gd`: **Project > Tools > Puppeteer: Figure from Live2D Model...** shows a notice once (confirmed in an
editor setting): Puppeteer never downloads Live2D's SDK or agrees to its terms for the developer, the developer downloads it
from Live2D, a release needs a Publication License, **"Expandable Applications" are excluded from the small-scale exemption**
(links to Live2D's licence pages, no legal conclusions), sample models may not be passed on. Then it writes the small `.puppet`
stub (`backend` and `model`) next to the model. The export plugin adds the model's data files (model3, moc3, motions, physics,
expressions, cdi3) to an exported game; textures go the normal way.

`tests/run_cubism.gd` (69 checks) writes the text files of a made-up model (the `.moc3` is a few bytes of text) and replaces the
extension with `tests/cubism_stub.gd`, written from the class reference of gd_cubism and containing no Live2D code. It proves the
file reading, the stub file, the notice, the figure plumbing, parameters/parts/expressions/motions/hit areas, the switch between
direct control and motion playback, and the error texts (extension missing, files missing, model not loadable). **It does not prove
anything about the real extension.** Not checked, and the first things to look at with a real model (needs the SDK, which only the
developer can download, so it was not done here): that `get_parameters()` handles keep their value across a mode switch, how the
mesh coordinates relate to the node (hit test and box use the mesh boxes, not the outline), whether `res://` paths work in an
exported game, that expressions and physics run in NONE_PARAMETER mode, Core versions and moc3 versions, Windows/macOS/Linux
builds of the extension, and whether `get_expressions()` returns names or dictionaries (both are handled).

## Measured (Linux container, 4 cores, optimised editor build, GL Compatibility on software rendering; desktop CPU numbers)

Test figure Pomi: 13 meshes, 172 vertices, 24 key-shape bindings, 2 masks, 1 physics spring. `tests/measure.gd`.

| Figures | Sliders changing | Script time per figure and frame | Draw calls per figure |
| --- | --- | --- | --- |
| 1 / 10 / 50 | head angle and mouth (typical) | 0.21 / 0.18 / 0.23 ms | 6 |
| 1 / 10 / 50 | all 13 every frame (worst case) | 0.28 / 0.23 / 0.27 ms | 6 |
| 1 / 10 / 50 | nothing | 0.05 ms | 6 (cached) |

Before merging meshes into batches there were 13 draw calls per figure. Where the time goes (per frame, head and mouth moving):
mesh vertices 77 us (of which the warp loop 57 us before `vec2_warp`, now native), bindings 27 us, uploads 11 us, parts 8 us.
Phones are slower than this machine by a factor not measured here; the figures to watch are the draw calls and the masks,
which cost an offscreen pass each in a clip group.

## Speaking figures and a calm idle (0.13.0)

Noa pointed at [layered-avatar-studio](https://github.com/ushifuton/layered-avatar-studio) (MIT) as something that may do part of
this better. Compared with Puppeteer it does better: lip sync from a vowel analysis of the sound (ours only followed the loudness of
an audio bus, live and a little late), cue files for speech (expression and motion at times), a calm idle, and chain physics.
It does not apply to us: its Python toolkit and the AI-assisted rigging (we have the helper), the OBS output, and its sample model
(Touhou fan art with its own licence, no redistribution, no AI training): **never copied**, only the MIT code is used.
Since 0.28.1 the chain physics, speech cues, lip track and calm idle are our own code (rebuilt from the documented behaviour, the tests and published methods); nothing of layered-avatar-studio is left in `THIRD_PARTY_NOTICES.md` (option names and defaults are interface facts, ideas need no credit).

What was taken over (in GDScript, tested):

- `PuppeteerLipTrack` reads vowel files (format version 1, see the addon README) and also measures the loudness of a WAV itself
  (100 frames per second, scaled by the 95th percentile, 0.877 decay per frame), then builds the mouth with windows centred on each
  moment, so smoothing adds no delay: open, wide, round per vowel (a/i/u/e/o shapes), contrast 3 on the weights, release compensation
  0.076, silence below 0.03, close marks that shut the mouth with a flank of the window on either side, and a 20 ms lead.
- `PuppeteerSpeechCues` parses the cue list; a bad entry (or only the bad part of an entry with two parts) is dropped with a
  warning, so one typo does not silence the line. Unknown expression and motion names are checked against the figure.
- `PuppeteerSpeaker` plays the sound on its own player, takes the playback position with the mixer time and the output latency
  into account, drives the figure through `PuppeteerFigure.set_voice` and plays the cues. The expression from before comes back.
- `PuppeteerFigure.calm_idle` (own implementation of the idea): glances where the eyes lead and the head follows 0.25 s later,
  gestures between glances (tilt, nod, shake), rests of 2.5 to 6 s, off while the mouse is followed or a motion plays. Time-based:
  critically damped springs solved exactly, and actions start at their nominal time, so it is the same at 30, 60 and 144 fps and a
  3 s frame does not throw the head. Off by default; existing figures are unchanged.
- `PuppeteerFigure.random_seed`: 0 (default) = random as before; any other value makes blink times and calm idle repeatable.

The package has no `THIRD_PARTY_NOTICES.md` any more: no code of mesh-avatar-studio or Keshin2D is left (the cue layout, the vowel file
layout and the kinds of measurement of the rig check are interface facts and ideas, which need no credit).
`tests/run_speech.gd` has 97 checks. Not done: speaking is not in the Studio yet (preview with a sound), and Ogg or MP3 sounds
need a vowel file with `vol` (only WAV can be measured).

### Vowel detector (0.21.0)

A voice without a vowel file gets its vowels from the sound itself: `speech/puppeteer_vowel_detector.gd`
(`PuppeteerVowelDetector`) is our own design (rebuilt in 0.28.6 from textbook phonetics; the former port and its notice are gone).
It is plain signal processing, no model: the frame (about 64 ms) is reduced to 8 kHz with a windowed-sinc filter, a voiced sound is told
from noise and from a single tone by the periodicity of the waveform (60-450 Hz), a linear prediction envelope (order 10) gives the
first two formants, and the vowel is the nearest prototype on the Bark scale (a few prototypes per vowel; the European profile adds the
open "e"). A frame that is not a voiced sound (silence, noise, a pure tone, a hiss) gives no vowel; where a frame gives none, the
last vowel is kept for 0.06 s (the former detector kept it 0.12 s: set the `hold` option, `PuppeteerSpeaker.vowel_hold` or
`puppet_cli vowels --hold 0.12` to get that steadier mouth back). It needs 3-4 times less time than the former detector.

What was checked on real voices (0.28.7): five recordings of a single male speaker (the IPA cardinal vowels i, u, a, e, o of Wikimedia Commons,
CC BY-SA 3.0, used only for the test and not part of the repository), the same run with the former detector: 3 of 5 clips right with both
(a, i, u right; that speaker's [e] and [o] sound like "i" and "u" to both, so they say little about Japanese "e" and "o"). The new one finds more voiced
frames of "a". **Voices of women and children are untested**: the synthetic tests showed "o" and "i" getting worse at a large vocal tract, and
no real recording of such a voice was available. The kit `real_voices.gd` (clips named `<vowel>_<group>_<name>.wav`) runs the comparison on any set of clips.

- `PuppeteerVowelDetector.new().analyze(samples, rate)` -> `{level, vowel ("a","i","u","e","o" or ""), confidence}`, for live use.
- `PuppeteerVowelDetector.analyze_pcm(pcm, rate, {fps, gain, profile, hold, progress})` -> a vowel file (version 1) for a whole sound;
  `PuppeteerLipTrack.from_pcm_vowels(...)` makes the track from it.
- `PuppeteerSpeaker.detect_vowels` (off by default): without a vowel file, the analysis runs on a worker thread while the sound
  plays; the mouth follows the loudness until it is ready, then takes the vowel shapes.
- Command line: `puppet_cli.gd -- vowels voice.wav` writes `voice.vowels.json` beside the sound; do this once for sounds played often.

Profiles: `japanese` (default, the original thresholds; its "e" is a close-mid vowel) and `european`, which also finds the open "e"
of German, English or French ("bed", "Bett") that the original reads as "a". Set `PuppeteerVowelDetector.new(1.0, "european")`, the option
`profile` of `analyze_pcm` / `from_pcm_vowels`, `PuppeteerSpeaker.vowel_profile` or `vowels --profile european`. The open "e" is told from "a" by
the back resonance: in "a" it leads the front one by 18 dB or more, in the open "e" by less than 10 dB (measured on espeak-ng voices and on
made-up ones). `european` found 160 of 178 voiced frames of an open "e" (the rest read as "o"), and "a", "i", "o" and the close "e" came out as
with `japanese`. The vowels "ö" and "ü" of German are not among the five and map to whichever shape is closest.

In the Studio: the **Voice** box in the Test step (0.23.0, `editor/voice_box.gd`). *Open a voice (WAV)* loads a sound, *Find the vowels* runs the
detector in the background (progress bar; language of the vowels: German/English/French or Japanese), *Speak the voice* plays it through the
figure on screen (with the vowels once found, else with the loudness), *Save the vowel file* writes `voice.vowels.json` beside the sound, which a
game's speaker finds without setup. A vowel file beside a voice is read when the voice is opened; an unusable one is ignored. `tests/run_voice_box.gd`, 29 checks.

Cost: about 6-11 ms of script time per frame (50 frames per second by default, so about 0.4 s of work per second of sound;
`fps` can be lowered). Tested (`tests/run_vowels.gd`) with made-up voices (a pulse train through formant filters, pitches
100-260 Hz, 16/44.1/48 kHz): every vowel is found in at least 90 % of its frames; silence, noise, a tone and a voice under the noise gate give
none. Also tried by hand with espeak-ng's formant voice (male and female, several pitches): a, i, o and u are found, "e" as a
close-mid sound is found, an open "e" (as in English "bed") is read as "a" with the japanese profile and as "e" with the european one. The japanese thresholds are those of the original, tuned for Japanese vowels.
Not tested on recordings of real people, whose voices are rougher: expect gaps and some mix-ups, and judge by looking at the mouth.

## Chain physics (0.14.0)

Hair, skirts and tails need more than one spring: they are a row of parts that swing one after the other. `chains` in the figure
file (see FORMAT.md) adds a chain of 1 to 8 rods per entry, opt-in: a figure without `chains` is untouched, and the existing springs
move exactly as before (one change: a frame longer than 0.1 s now counts as 0.1 s for them, so a loading hitch cannot throw a spring;
nothing differs below that).

- `PuppeteerChain` (own code since 0.28.0, tunable, from published methods and our own numbers): Verlet particles with distance constraints, i.e. rods under gravity
  in the space of a root, driven by how the root shifts (`x` inputs) and tilts (`angle` inputs). Output per rod and at the tip, from -1 to 1
  (1 = 45 degrees), also relative to the rod before it (`"relative": true`, for parts that hang one from the other), written to
  sliders like the output of a spring, so key shapes (rotate, lattice) do the drawing.
- Feel (0.28.1): everything that sets the feel is a number the figure can change, per chain: `stiffness` or `frequency` (Hz of a pendulum as long as the chain),
  `drag` (or `damping`, a damping ratio 0..2, which wins over `drag`), `wind` and `intensity` (the size of the sway in the outputs, 0..2). A project that wants the
  sway of 0.27 or earlier can lower `intensity` (about 0.8) or raise `drag`; nothing in the file format changed.
- Frame rate: fixed step 1/120 s, the leftover time carried over and the output interpolated between the last two steps (smooth at
  144 fps), the root input interpolated across the frame (the same path at 30 or 144 fps), a frame is at most 0.1 s, and the root
  particle moves at most a quarter of the chain per step (a jump of the input slides instead of tearing the rods). Tested: 30 and
  144 fps follow 60 fps within 0.08 of the full range over 10 s with wind and a moving root; irregular frame times give the motion of
  a steady run; frames of 5 s, 100 s, 0, negative, INF and NAN leave the chain sane; the rods keep their length under hard shaking.
- Document edits (`add_chain`, `set_chain_value`, `remove_chain`, undo, cleanup when a slider is deleted) and validation. Studio (0.24.0,
  `editor/chains_panel.gd`): the **Chains** tab in the Rig step lists the chains, edits stiffness, length, drag, wind, intensity, reach, tilt,
  the output scale and the inputs (each drag is one undo step; `set_chain_stiffness`, `add_chain_input`, `set_chain_input`,
  `remove_chain_input` are the matching document edits), makes a chain that bends a curve or writes a slider, and *Try* swings its first
  input. Refusals say why. `tests/run_chains_panel.gd`, 42 checks. The number of rods of an existing chain is not editable (add a new one).
- `.iki`: an Iki angular-pendulum chain is imported as a chain (inputs from the rotation and horizontal key shapes of its anchor deformer,
  outputs in degrees as in Iki, frequency and drag from the first segment). The two solvers differ, so it is reported as approximated, and
  the direction of the output is not checked against Iki's own player. Saving a figure with chains as `.iki` reports them as not saved.
- Live2D: a Cubism model plays through the SDK with its own physics, so nothing is converted there.
- Demo: `demo/make_pomi_swing.gd` makes "Pomi (swing)" from Pomi: two side locks and a frill hang on chains, each ONE drawn piece (a mesh under a `curve` node that the chain bends, see below)
  (code only, original art). `tests/shot_chains.gd` renders the frames; with the chains on the locks and the frill lag behind the head and
  body and swing back, with them off they only turn with their parent (pictures `chains-swing.png` and `chains-off.png` in the project files).
  `tests/run_chains.gd`: 70 checks.

### Bending one drawn strand (0.15.0)

A chain can bend a single drawn piece instead of turning separate parts. Draw the lock or the skirt as one layer, give it a mesh with several
rows along the strand, put the mesh under a `curve` node that runs along the strand, and name that node in the chain: `"bend": "<curve node id>"`.
The curve's control points then follow the chain's joints, so the strand flows smoothly. A chain with `bend` needs no output slider (outputs are
optional, and may still be given). Removing the curve node takes the bend away; a chain left with nothing to drive is removed with it.
The demo "Pomi (swing)" uses this for both locks and the frill.

## Check deformation (0.16.0)

A rig can look right at rest and tear when a slider moves. "Check deformation" poses a figure into stress poses and measures every mesh:
every slider at both ends, sliders that move the same layer together (all end combinations), the corners of the three head angles, and
the frames of every motion (every 5th frame, plus the frame to frame jump of each vertex). It reports, per mesh, triangles that turn
inside out (error), triangles stretched more than 3 times (warning) or 8 times (error), triangles crushed while the rest of the layer is
not, vertices that travel more than 60 % of the figure's height, and vertices that jump against their own path (a kink in a motion or two
key shapes that fight). A whole layer squashed to a line (an eye shutting) is not a fault.

- Studio: menu Rig > "Check deformation..." (the figure on screen is not touched).
- Script: `PuppeteerRigCheck.check_file(path, host_node, options)` or `check_data(figure_data, host_node, options)`; returns a dictionary
  (`ok`, `errors`, `warnings`, `poses`, `meshes`, `motions`, `findings`). `PuppeteerRigCheck.describe(report)` gives the text.
  Options: `quick`, `max_poses`, `motions`, `limits` (see `DEFAULT_LIMITS`).
- Command line (for scripts and AI agents): `godot --headless --path <project> -s res://addons/puppeteer/editor/check_cli.gd -- res://hero.puppet [--json report.json] [--quick] [--no-motions]`
  prints one line per finding and exits with 0 (no errors), 1 (errors) or 2 (file cannot be read). Open the project once with
  `godot --headless --editor --quit --path <project>` first.


## Building figures with an AI agent (0.17.0)

Optional, for developers who work with their own AI agent (Claude Code or another). Nothing here is in the engine, the player or an export; the agent
runs in the developer's own tools and account.

- `addons/puppeteer/skills/create-figure/SKILL.md` is a skill (written for Puppeteer's tools) that walks an agent from layered art to a rigged,
  checked figure: prepare layers, import, presets, key shapes, hair/skirt chains, expressions and motions, deformation check, pictures to look at.
  Copy it to where the agent reads skills (for example `.claude/skills/puppeteer-create-figure/SKILL.md`) or point the agent at the file. The export filter leaves
  `addons/puppeteer/skills/` out of games.
- `addons/puppeteer/editor/puppet_cli.gd` is the command line the skill uses; every step prints plain text, says in words what went wrong, and exits with
  0, 1 or 2: `info`, `validate`, `import-layers`, `import-psd`, `presets`, `points`, `methods`, `call` (runs any editing step of the document, for example
  `add_group`, `set_key_value`, `add_chain`, `add_expression`, `add_motion`; refused steps change nothing), `check` and `render` (poses side by side into a
  PNG; needs a display, for example `xvfb-run`). Run `... -- help`.
- `import-layers` reads a folder of PNG pictures described by a `layers.json` (see `FORMAT.md`), so an agent does not need to write a PSD. Running it again
  updates the figure and keeps the rig, as with a PSD.
- The editor's MCP server (`--enable-mcp`) needs nothing new: the skill uses it only to look at the editor (`wait_for_idle`, `editor_get_errors`,
  `reimport_files`, `editor_ui_screenshot`). Building runs on the command line, so no second interface and no code evaluation in the editor is needed.

## When the layers are not enough (0.27.0)

Found with a hard test figure (a winged character cut out of one picture, kept out of the repository): the rig and the tools worked on what
they were given, but only about 40 % of the character was in a layer, and nothing said so. Three helps, all optional:

- **Coverage check** (`editor/coverage.gd`, `PuppeteerCoverage`): compares the layers with the picture they were cut from and says how much of
  the character is in a layer, where the biggest gaps are (as rectangles in canvas pixels), and how much of the layers lies on plain page
  background (a halo, a fill that reached outside). The character is what differs from the page colour (the median of the picture's border)
  or what is not transparent; page-coloured parts that an outline closes around (white feathers, a white dress) count as character, because
  only background connected to the border is background. It works on a grid of at most 640 cells along the long side (about a second for a
  2000 px picture). Where it appears: `layers.json` can name the picture (`"picture": "art.png"`, inside the folder); the import then adds a
  warning when less than 90 % is covered or more than 3 % lies on background; the command `coverage <layers.json|art.psd> [picture] [--out
  overlay.png]` prints the result and writes a picture (gaps red, layers on background blue); the Studio's Layers step has **Check the layers
  against the picture** (asks for the picture when the layers.json names none; writes `<name>.coverage.png` next to the source). Not
  possible without a picture; a PSD's own merged picture is not read yet.
- **Notes in the preset report** (`PuppeteerPresets.missing_notes`): after the presets the report says what the layer names left out: no
  brow layer, no body layer (breathing has nothing to move), only one eye or one side lock, and layers on the head that have no role and so
  stay where they are when the head turns (listed by name with the advice to give them a role name).
- **Edge clean-up** (`editor/edge_clean.gd`, `PuppeteerEdgeClean`), off unless asked, because it changes the artist's pixels: takes the page
  colour out of partly transparent edge pixels and makes up to N pixels of rim that have the page colour and touch the edge transparent
  (it stops at an outline of another colour). `clean-edges <layers.json> <folder|-> [--width N] [--background RRGGBB] [--preview file.png]` shows
  original and result side by side or writes cleaned copies into a new folder (the originals are never changed), and `import-layers
  --clean-edges [RRGGBB] [--edge-width N]` applies it while importing (the report says how many pixels changed). On the hard test figure it
  was not the cure: the white band around the torso and feathers lay on the character's own white clothing, not on the page, and the clean-up
  would have eaten real white; the coverage check said so (3 % of the layers on background). The preview is how a person finds that out.

`tests/run_coverage.gd` (59 checks) draws its own picture in code (a round head, a body, a wing): full and partial coverage with the gap in
the right place, a transparent page, a halo, the refusals, the layers.json key and the import report, the clean-up (rim, white inside kept,
outline stops it, a pixel mixed with white), the notes, the three commands and the Studio button.

Not done (ideas): a tool that extends a layer under its neighbours so a turn shows no gap, an AI-helper commission "paint the hidden part
of layer X", and cutting missing parts from the picture with a segmentation tool.

## Not done yet

Chain physics from `.iki` (only if a real figure uses them or hair and tails clearly gain over the springs we have; none of the example models does), `.inp` import, an MCP route for the AI helper, moving a pin by dragging.
