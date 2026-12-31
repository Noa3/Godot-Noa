# Puppeteer

Animated 2D figures with an open format, for Godot-Noa. A figure is layered art on meshes with sliders ("parameters")
that blend key shapes (turn the head, open the mouth, close the eyes), deformers, masks, draw order, spring physics for
hair and leaves, expressions and motions. It is the same idea as Live2D, with its own `.puppet` format (see
[FORMAT.md](FORMAT.md)) that needs no third-party software and no licence.

## Use it

1. Install the package (package manager, **Extensions...**) and enable the plugin **Puppeteer** in Project Settings > Plugins.
2. Put a `.puppet` file and its pictures into the project. Godot imports it as a scene.
3. Drop that scene into a 2D scene. The root is a `PuppeteerFigure`.
4. In the Inspector the figure shows every slider of the model, grouped (Head, Eyes, Mouth, ...), with its real range
   and default. Change a slider and the figure moves in the editor. The Revert arrow goes back to the default.

```gdscript
@onready var figure: PuppeteerFigure = $Pomi

func _ready() -> void:
    figure.set_parameter("head_angle_x", 20.0)           # or figure.set("parameters/head_angle_x", 20.0)
    figure.expression = "happy"
    figure.play_motion("nod")
    figure.hit_area_pressed.connect(func(area, pos): print("poked ", area))
```

- **AnimationPlayer:** every slider is the property `parameters/<id>`, every part's opacity is `parts/<id>/opacity`.
  Key them like any other property.
- **Expressions and motions** are listed in the Inspector (`expression`, `autoplay_motion`) and in scripts
  (`get_expressions()`, `get_motions()`). They mix over the slider values; the values you set are not overwritten.
- **Life:** `auto_blink`, `auto_breath`, `look_at_mouse` (eyes and head follow the pointer) and `lip_sync_bus` (the
  loudness of an audio bus moves the mouth) work on any figure that names its standard sliders.
- **Hit areas:** `get_hit_area_at(point)` and the signal `hit_area_pressed` tell which part of the figure was clicked.

## The Studio

The plugin adds a main-screen tab **Puppeteer** (next to 2D, 3D, Script). **Open...** a `.puppet` figure: the parts as a tree
(checkbox = show/hide), the figure in the middle (mouse wheel zooms, middle button or Space + left button pans, a click picks
the mesh under the pointer), the sliders of all parameters by group on the right (double-click a name to reset). Changes are
undoable (Undo/Redo) and written by **Save** together with the pictures.

With no figure open the Studio shows a start screen: open a figure, make one from a layered PSD, or try the Hana demo (a flat picture cannot be
rigged as it is: it needs its parts on separate layers). The side panel is a path of four steps, **Layers, Rig, Motion, Test**; Rig has the
sections Start (add the rig from layer names, check the deformation), Key shapes and Physics, Motion has Faces (expressions) and Motions, Test lets the
figure live at once (blinking, breathing, the calm idle, eyes that follow the mouse, a spoken sample) above the sliders. **Notes** and **AI helper** are buttons at the side.
The groups the presets make (Head turn, Blink, ...) and groups around a single layer are folded away in the layer list; the list is shown in the Layers and Rig steps
only (the **Layer list** button hides it), the motion timeline sits below the figure over its full width, and **Maximise** gives the Studio the whole editor window.
The **Advanced** switch (remembered in the Editor Settings, `puppeteer/studio/advanced`) shows the expert controls: rig groups, deformers and masks,
PSD watching, the `.iki` export and the names (ids) of layers.

**Update from PSD** merges the painting program's PSD into the open figure, and **Watch PSD** does that by itself when the PSD
is saved (it waits until the file is completely written). If the figure has unsaved changes the Studio asks first; the merge
keeps them and can be undone.

### Key shapes

The tab **Key shapes** (right side) edits what a slider does to the selected node. Pick the parameter (and optionally a second
one, for a shape that depends on both, like head turn and nod), put the sliders where the shape should be and then:

- **Mesh or warp:** switch on *Move points with the mouse*. Drag a handle, click several with Shift, or drag a box around
  many; the points follow the pointer even when the head is turned or tilted. The first change at a slider position makes a
  key there; between keys the figure blends linearly. Double-click a key in the list to move the slider to it.
- **Part:** type the move, rotation or scale; for any node also the opacity (and draw order of a mesh).
- **Add key here / Remove key / Remove all** manage the keys. Every change is undoable, and one drag is one step.

### Lattices, curves and starting rigs

The **Rig** menu in the Studio wraps the selected layer in a lattice (drag its points to bend the art), a curve (hair locks, tails) or a
group, and can add starting rigs from layer names: if your layers are called like `Face`, `Eye L`, `Eye R`, `Iris L`, `Brow L`, `Nose`,
`Mouth`, `Lip lower`, `Hair front`, `Hair back`, `Hair side L`, `Body`, the presets add head turn/nod/tilt, blinking, gaze, mouth, breathing
and hair sway as sliders with key shapes. It is a starting point; every value can be changed with the key shape tools, and Undo takes
it all back at once.

## Open an `.iki` file

The Studio's **Open...** button also takes `.iki` files, the open character format of the [Iki project](https://github.com/zeikar/iki)
(format version 1). The model becomes a new figure (Save writes `<name>.puppet` next to it) and a window lists what could not be
carried over: chain physics is left out (occlusion carries over as `occluded_by`), a few things (a matrix deformer under a warp, several scale key shapes,
spring physics) are approximated. Only data is read; nothing in the file is run. Get models from where their licence allows it.

## Physics, expressions and motions

Three Studio tabs: **Physics** (springs: a slider follows other sliders with delay and swing, for hair, leaves, tails; press Try to
watch it), **Expressions** (pose the sliders, press "Set from sliders", Show it on the figure) and **Motions** (a timeline: pose the
sliders, move the playhead, press "Key sliders here"; Play runs it through Godot's AnimationPlayer; "Save as Animation..." gives a
`.tres` for your own AnimationPlayer). Every change is one Undo step.

## Notes on the figure

The **Notes** tab: pose the sliders so the problem shows, press "Pin a note", click the figure and write what should change. The note
remembers the place, the layer under it and the pose; click a pin to see that pose again. "Write brief..." writes the open notes as a text
for whoever redraws or re-rigs the figure. Notes are saved with the figure and are not part of an exported game.

## The AI helper (optional, off until you turn it on)

The **Helper** tab is for people who want an AI agent to do rigging work, for example "give her a blink and let the hair sway". It is
off until you press "Set up..." and agree. It works with a folder: **Write commission** puts a task description (`BRIEF.md`), the format
description and a copy of your figure into `.puppeteer/commissions/<name>/` in your project (the folder ignores itself for Git and for the
editor). You give that folder to an AI agent of your own choice and ask it to read `BRIEF.md`; it writes its result into
`takes/take-N/`. The tab lists the results, checks each one strictly (plain file names, no scripts, no paths or links, size limits, then
the normal figure check), shows what it would change, and only **Accept** puts it into your figure, as one Undo step. Reject keeps your
figure as it is. "Revise from the open notes" hands over your pinned notes with a picture of each. To ask again in the same commission press "Add revision from
notes" (your own words go in the text box); the agent then works from the figure as you have it now. "Compare..." shows the open figure and a result side by side with the same sliders before you accept. GodotN and Puppeteer never start an agent, never contact a
service, never ask for or keep a key, and contain no model or provider; nothing of this is in an exported game.

## Save a copy as `.iki`

**Save as .iki...** in the Studio writes a copy of the open figure in the Iki format, for tools that read it. Your figure and its
`.puppet` file stay as they are. A report window lists what Iki cannot carry (hit areas, draw order key shapes, blend modes, some
two-slider shapes on groups) and what is only close (curves become lattices, spring physics are converted). Nothing is dropped
without being listed.

## Make a figure from a PSD

Paint the figure in layers (one layer per part: face, eye, eyelash, hair front, hair back, ...; group layers become
parts). Then **Project > Tools > Puppeteer: Figure from PSD...** picks the PSD and writes `<name>.puppet` and
`<name>_atlas.png` next to it: the layers are packed into an atlas and every layer gets a mesh that follows its outline.
(Hidden layers are skipped. 8 and 16 bit RGB/grey PSDs with RLE or uncompressed layers; ZIP-compressed layers are left out
with a warning.) The figure shows up as a scene like any other; sliders, key shapes and the rest are added on top.

**Painting again is safe.** After you change the PSD run **Puppeteer: Update Figure from PSD...** and pick the same
`.puppet`. Layers are matched by their Photoshop layer id, then by their path, then by a unique name, so renaming or moving a
layer keeps its node. Everything you rigged stays: sliders, key shapes, deformers, parents, physics, expressions, motions
and hand-moved mesh vertices (the vertices move with a layer that moved). What the update cannot keep is reported in a
window: new layers (added), layers that are gone (the node stays but is hidden, so key shapes are not lost), and layers
whose size changed (new mesh; their vertex key shapes are dropped because the old offsets no longer fit).

The import tools live in `addons/puppeteer/editor/` and are not part of exported games.

## Speaking figures and a calm idle

A figure can speak. Add a `PuppeteerSpeaker` node, point its `figure` at the figure and give it a sound:

```gdscript
$Speaker.speak(preload("res://voice/hello.wav"), "res://voice/hello.vowels.json", "res://voice/hello.cues.json")
```

- **The mouth.** Without a vowel file the mouth opens and closes with the loudness of the sound (a WAV file; 8 or 16 bit).
  With a vowel file (`vowels.json`, version 1: `rate`, `w` = the weights of a, i, u, e, o per frame, `vol` = the loudness,
  optional `close` = frames where a consonant shuts the mouth) it takes the shape of each vowel: `mouth_open`, and `mouth_smile`
  (wide to pursed). A standard parameter `mouth_width` (-1 pursed to 1 wide) is driven from the same value, and `mouth_round` too, if the figure has them (the `mouth_width` preset makes the slider from the mouth layers). The whole track is known before the
  sound starts, so smoothing adds no delay, and the mouth runs 20 ms ahead of the sound (`lead`).
  `PuppeteerLipTrack` is the same without the node (`from_file`, `from_stream`, `sample(t)`), for your own playback.
  **No vowel file?** Set `detect_vowels` on the speaker: the vowels are then found in the sound itself (approximate, on a worker thread,
  the mouth follows the loudness until it is ready; `vowel_profile` "european" also finds the open "e" of German and English). In the Studio's Test step the Voice box does the same for a WAV you open: find the vowels, hear them on the figure, save the file. For a sound you play often, write the file once:
  `godot --headless --path <project> -s res://addons/puppeteer/editor/puppet_cli.gd -- vowels voice.wav` makes `voice.vowels.json`.
- **Cues.** `[{"t": 0.0, "expression": "smile"}, {"t": 1.2, "motion": "nod"}, {"t": 2.5, "expression": "neutral"}]`: expressions
  and motions at points in time. A cue with a name the figure does not have is dropped with a warning (signal `warning`), the
  others still play. The expression before the line comes back when it ends.
- Files beside the sound (`hello.wav` -> `hello.vowels.json`, `hello.cues.json`) are found without a path.
- While a line is spoken the figure's `lip_sync_bus` is not used (`PuppeteerFigure.set_voice` / `clear_voice` is what the
  speaker calls; you can call it yourself).

`PuppeteerFigure.calm_idle` (off by default, so existing figures move exactly as before) adds slow glances where the eyes lead and
the head follows a little later, and small head gestures (tilt, nod, shake) between them. It uses the standard parameters
`look_x`, `look_y`, `angle_x`, `angle_y`, `angle_z`, rests while the mouse is followed or a motion plays, and takes back what it
added when it is switched off. `calm_idle_amount` scales it.

`PuppeteerFigure.random_seed` (0 by default = random, as before) makes the random blink times and the calm idle repeatable: two figures with the
same non-zero seed blink and glance at the same moments, which is what you want for tests and recorded clips.

The method follows layered-avatar-studio (MIT); the copyright notices and the licence text are in `THIRD_PARTY_NOTICES.md`.

## Building figures with an AI agent

Optional: `skills/create-figure/SKILL.md` is a skill for your own AI agent and `editor/puppet_cli.gd` the command line it uses (import layers from PNGs or a PSD,
presets, key shapes, chains, check, render). See `docs/godot-noa/PUPPETEER.md`. Nothing of it is part of an exported game.

## Check deformation

Studio menu Rig > "Check deformation..." (or `editor/check_cli.gd` on the command line, see `docs/godot-noa/PUPPETEER.md`) poses the figure into stress poses and
its motions and reports triangles that turn inside out, stretch, crush or jitter, per layer and with the pose that causes it.

## Chain physics: hair, skirts, tails

For parts that swing one after the other add `chains` to the figure file (see `FORMAT.md`): a chain of 1 to 8 rods hangs from a root that follows
your sliders (head angle, body angle ...) and writes the angle of every rod (and of the tip) to sliders that your key shapes turn into rotations
or lattice shapes. It is opt-in, runs the same at 30, 60 and 144 frames per second and is not thrown by a long frame. From a script:
`document.add_chain("hair", [{"param": "head_angle_x", "kind": "x"}, {"param": "head_angle_z", "kind": "angle"}], [{"segment": 0, "param": "hair_1", "relative": true}, ...], {"segments": 3, "length": 160, "stiffness": "low"})`.
In the Studio the **Chains** tab (Rig step) lists, edits, adds and removes them without a script. The demo `pomi_swing.puppet` (made by `demo/make_pomi_swing.gd`) has two locks and a frill on chains. To bend ONE drawn strand smoothly, put its mesh under a `curve` node and name that node in the chain (`"bend"`, see `FORMAT.md`); a chain with `bend` needs no output slider. Iki chains are imported (approximately).

## Demo

`demo/puppeteer_demo.tscn` shows the figure Pomi with a panel built from the figure's own slider list, the expressions
and the motions. Pomi is an original design painted and rigged by `demo/make_pomi.gd` (run it to make the files again);
the package contains no art from anyone else.

## Measured cost

See `docs/godot-noa/PUPPETEER.md` in the repository: time per figure and frame, draw calls and how masks are drawn.

## Other kinds of figures

`PuppeteerFigure` talks to a `PuppeteerBackend`. Puppeteer's own player is one backend; another system can be added by
deriving from `PuppeteerBackend` and registering it in `PuppeteerFigure.backend_factories`. Inspector, scripts and
AnimationPlayer then work the same for it.

## Playing Live2D Cubism models (optional)

Puppeteer's own figures need none of this. If you already have a Live2D model (`.model3.json` with its `.moc3`, textures and
motions) and the right to use it, it can be played as a `PuppeteerFigure` too: sliders in the Inspector, expressions, motions
and hit areas work like for any other figure.

**Nothing of Live2D is part of this package and Puppeteer never downloads anything for you.** A Live2D model is played by the
community extension [gd_cubism](https://github.com/MizunagiKB/gd_cubism), which you build with the Cubism Core library from
Live2D's SDK. You download that SDK yourself from [Live2D](https://www.live2d.com/en/sdk/download/native/), where you agree
to Live2D's Proprietary Software License and Open Software License. The steps to build the extension are in
[its documentation](https://mizunagikb.github.io/gd_cubism/). Without the extension a Live2D figure shows a warning that says
so; the rest of Puppeteer is unaffected.

1. Put the model's folder in your project.
2. **Project > Tools > Puppeteer: Figure from Live2D Model...** (a notice about Live2D's terms is shown once and must be
   confirmed) and pick the `.model3.json`. A small `<name>.puppet` file is written next to it; it only says which model to play.
3. Drag the `.puppet` file into a scene like any figure. The export includes the model's files.

**Releasing a game with a Live2D model:** developing and testing need no licence from Live2D, a release needs a Publication
License. Individuals and small-scale businesses can be exempt, but **not for "Expandable Applications"**. Read
[Live2D's licence page](https://www.live2d.com/en/sdk/license/) and the page on
[Expandable Applications](https://www.live2d.com/en/sdk/license/expandable/); this is not legal advice. The sample models of
Live2D's SDK may not be passed on, also not in a public repository. Puppeteer does not convert `.moc3` files and does not
read them.
