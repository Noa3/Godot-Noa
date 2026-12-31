---
name: puppeteer-create-figure
description: Build a rigged 2D character (a Puppeteer figure) in a GodotN project from layered artwork - import layers, add the head/eye/mouth rig, hair and skirt physics, expressions and motions, then check and fix the deformation. Use when asked to make, rig or fix a Puppeteer figure.
---

# Building a Puppeteer figure from layered art

Puppeteer is GodotN's 2D figure system (`addons/puppeteer`). A figure is one `.puppet` file (JSON, described in `addons/puppeteer/FORMAT.md`) plus an
atlas picture. It has sliders (head angle, eyes open, mouth open ...), layers that move with the sliders (key shapes), and optional physics for
hair and clothes. This skill is the way for **you, an AI agent, to build one with command line steps**. Nothing here is needed to play a figure
in a game, and nothing of it ends up in an export.

Work in small steps and **look at the result after each step** (`info`, `check`, `render`). Every step prints plain text; when it fails it says why.

## 0. What you need

- A GodotN project with `addons/puppeteer` in it (Project Settings > Plugins). `GODOT` below is the editor program.
- Once per project: `GODOT --headless --editor --quit --path .` (makes Godot read the addon's classes; without it every step fails with "Identifier
  ... not declared"). Run it again after you add or change scripts of the addon. Pictures are read by the tool itself and need no import.
- All steps are `GODOT --headless --path . -s res://addons/puppeteer/editor/puppet_cli.gd -- <command> ...`. Call this `PCLI`.
  `PCLI help` lists every command. Exit code 0 = worked, 1 = problem (read the text), 2 = wrong use.
- Pictures need a display: `xvfb-run -a GODOT --rendering-driver opengl3 --rendering-method gl_compatibility --path . -s ... -- render ...`.
- If the editor runs with its MCP server (`--enable-mcp`), you may also use `wait_for_idle`, `editor_get_errors`, `reimport_files` and
  `editor_ui_screenshot` (the "Puppeteer" tab of the main screen shows the figure). The command line is enough and is the main way; the MCP tools
  only help to look at the editor. Never turn on `allow_eval` for this.

## 1. The artwork (the most important step)

The rig is only as good as the layers. Draw or generate **separate transparent PNGs on one common canvas** (for example 1024 x 1536) and
describe them in `layers.json` (format in `FORMAT.md`, "layers.json"). Rules:

1. **Name layers by what they are.** The presets find their layers by name (case, `_`, `-`, spaces do not matter; "l"/"left" and "r"/"right"
   are the character's own sides, the same side on every layer):
   `Face`, `Eye L`, `Eye R` (white of the eye and lids; closed eyes are made by squashing it), `Iris L`, `Iris R` (or pupil), `Brow L/R`, `Nose`, `Mouth`
   (closed mouth/lips), `Mouth open` (the dark inside, teeth, tongue), `Blush`, `Hair front` (bangs), `Hair back`, `Hair side L`, `Hair side R`, `Body`
   (neck, torso, arms - or `Torso`, `Arm L`...). **A layer without a role is not moved by the head presets** (a hair ribbon would stay behind when the
   head turns): give it a name with a role, for example `Hair front ribbon` moves with the bangs. A skirt or legs may stay without a role.
2. **Draw each thing complete.** The back hair is a whole shape behind the head; the eye white is a whole ellipse under the iris; the
   mouth-open picture is a whole mouth. Parts that move must not leave holes when they move.
3. **Eyes:** the iris must be fully inside the eye white at rest (the presets clip it by the eye layer, so a half-closed eye shows a round iris behind the lid). Lashes and upper lid are part of the eye layer. **Closed eyes:** if you also draw a layer for the shut eye (a lash line curving down, named `Eye closed L` / `Eye closed R`), the blink brings the upper lid down onto the lower lid and switches to the drawn closed eye at about 12 % open (it starts flatter and grows into place), which looks best. Without it the presets generate a closed eye themselves: a tapered stroke along the lower contour of the eye in the colour and thickness of the upper lash (sampled from your art), with a lash tip on the outer side; it is a plain shape, so it follows the eye but has no hand-drawn character. A copy of the eye layer is drawn in front of the iris (multiply) so the lash line never disappears behind it. Look at the eyes at 0.5 and 0 open in the close-ups.
4. **Hair and clothes that should swing** (a lock, a ponytail, a skirt, a ribbon) are **one layer per strand/piece, long and drawn straight down
   (vertical)**, not several short pieces. One strand = one mesh that a chain bends (section 5).
5. Layers in a `group` become a part that moves as a whole: put everything that turns with the head in the group `Head`, and the body in `Body`.
   List layers back to front.
6. Keep pictures at the size they are drawn at; about 1000 to 2000 px tall for the whole figure is plenty.
7. **Cut the whole character.** If the layers were cut from one picture, name it in `layers.json` (`"picture": "art.png"`): the import then says how much
   of the character is in a layer, and `... -- coverage layers.json --out gaps.png` draws the missing parts in red. A turn or a breath cannot move a part
   that is in no layer. If cut-outs show a light rim, look at `clean-edges layers.json - --width 3 --preview rim.png` first; it only helps when the rim is page
   colour (white on a white page), not when the layer's own pixels are white.

## 2. Import

```sh
PCLI import-layers art/layers.json figures/hana.puppet
PCLI info figures/hana.puppet
```
`info` lists sliders, the layers as a tree (with the role the name gave it), key shapes, chains, expressions, motions. If a layer you
expect has no role, rename its file entry in `layers.json` and import again: **importing again updates the figure and keeps everything you
rigged** (matching layers by name), new layers are added, removed ones are hidden. The same works with `import-psd art.psd figures/hana.puppet`.
If layers overlap strangely, use `--density N` (default 24; smaller = more vertices per layer).

## 3. The starting rig

```sh
PCLI presets figures/hana.puppet
```
Adds, for the layers it finds: head tilt/turn/nod, blink, eyes look around, mouth opens, breathing, hair sway - each with sliders and key
shapes. The output says what was added and what was skipped and why (usually a missing or oddly named layer). Fix the name and run it again
(sliders that exist are not added twice). Run `render` now (section 7) to see the figure turning its head and blinking. A face that looks wrong here
is a **drawing** problem (layers incomplete, wrong order, eyes crossing the face outline), fix the art and re-import.

## 4. Your own sliders and key shapes

A *slider* (`add_parameter`) has a range and a default. A *key shape* says what a node does at certain slider values: a binding of a property to one
or two sliders, with values at keys. What a node can take: a **part** (a group) `translate`, `rotate`, `scale`, `opacity`; a **mesh** (a layer) `offsets`
(moves its points), `opacity`, `draw_order`; a **lattice or curve** `offsets`. So to move, turn or scale a whole layer, **put it in a group first** and bind the
group. `call` runs one editing step (`PCLI methods` lists all of them with their arguments); ids are the ones `info` prints (a layer inside a group is
`head.mouth`, not `mouth`):

```sh
PCLI call figures/hana.puppet add_parameter '["mouth_smile","Smile","Mouth",-1,1,0]'
PCLI call figures/hana.puppet add_group '[["head.mouth"],"Mouth group"]'                              # prints "-> group": that is the new id
PCLI call figures/hana.puppet set_key_value '["group","translate",["mouth_smile"],[1],[0,-4]]'        # the group moves up 4 px at smile = 1
PCLI call figures/hana.puppet set_key_value '["group","scale",["mouth_smile"],[1],[1.15,1]]'
```
- `["id", "property", [sliders], [values], value]`: the node's value when the sliders are at `values`. Between keys it blends linearly; outside the
  first and last key it stays. Add keys for both directions (`[-1]` and `[1]`). Units: canvas pixels, degrees, factors.
- To bend a layer rather than move it, put a lattice or curve around it and move its points:
  `add_lattice '[["head.hair_front"],3,3]'` prints the new id, `points figures/hana.puppet <id>` lists its points (index x y), and
  `add_offsets '["<id>",["ParamAngleX"],[30],[0,3,6],[[8,0],[8,0],[8,0]]]'` moves points 0, 3 and 6 by 8 px at ParamAngleX = 30.
  `add_curve '[["head.lock"],5,true]'` makes a vertical curve (a strand bends along it). `points` also lists a mesh's vertices.
- To fan layers out about a point (feathers of a wing, the ribs of a fan, a tail of ribbons) use `add_fan`:
  `add_fan '[["wing.f1","wing.f2","wing.f3"],[960,730],"ParamWing",10,-14,0.2,"Feather",true]'` makes one group per layer, all turning about the point (960, 730)
  (with the last argument `true`: pixels of the picture the figure was made from; without it: figure units, 0,0 = middle of the canvas), 10 degrees at the
  slider's minimum and -14 at its maximum (0 at its default), and every next layer turns 20 % more than the one before. A missing slider is made (-1 to 1).
- The sliders the presets make have Live2D-style ids (`ParamAngleX`, `ParamAngleY`, `ParamAngleZ`, `ParamEyeLOpen`, `ParamEyeROpen`, `ParamEyeBallX`, `ParamEyeBallY`,
  `ParamMouthOpenY`, `ParamMouthWidth`, `ParamBreath`, `ParamHairSway`); `info` shows them and the `standard` names that make blinking, breathing, looking at the mouse and lip sync
  work without code. Your own sliders can have any id.
- A step that is refused says why when it can (unknown id, a property the node cannot take); otherwise check that the sliders exist and the values fit.

## 5. Hair, skirts and tails that swing

A chain is a row of rods hanging from a root that follows head and body sliders. To make a lock of hair swing **smoothly**, bend the whole strand along a curve.
The hair preset already put the hair layers under a curve (`info` shows it, for example `preset_hair_curve`); otherwise make one with `add_curve`:

```sh
PCLI call figures/hana.puppet add_chain '["hair_side_l",[{"param":"ParamAngleX","weight":1.0,"kind":"x"},{"param":"ParamAngleZ","weight":1.2,"kind":"angle"}],[],{"segments":4,"length":220,"stiffness":"low","drag":0.3,"reach":40,"tilt":18,"bend":"preset_hair_curve"}]'
```
`bend` names the curve node. `length` is about the height of the strand in pixels, `segments` 3 to 6, `stiffness` `soft` (floppy) to `high` (stiff). The root moves with
the inputs: `x` = sideways, `angle` = tilt (positive = clockwise). The strand should be **one mesh with rows along it** (a long layer imported with the default
density has them); if it bends in kinks, import again with `--density 12`. Chains only move while the input sliders move (a motion, the player or head tracking).

## 6. Expressions and motions

```sh
PCLI call figures/hana.puppet add_expression '["happy",0.3]'
PCLI call figures/hana.puppet set_expression_entry '["happy","mouth_smile","add",0.8]'      # blend: add | multiply | overwrite
PCLI call figures/hana.puppet add_motion '["nod",1.6,false]'
PCLI call figures/hana.puppet set_motion_key '["nod","ParamAngleY",0.0,0]'
PCLI call figures/hana.puppet set_motion_key '["nod","ParamAngleY",0.5,15]'
PCLI call figures/hana.puppet set_motion_key '["nod","ParamAngleY",1.0,0]'
```
Motions are keys on sliders over time (`time` in seconds). Add an idle motion that loops (`add_motion '["idle",4.0,true]'`).

## 7. Check and look (do this after every change)

```sh
PCLI check figures/hana.puppet                      # the deformation check
xvfb-run -a GODOT --rendering-driver opengl3 --rendering-method gl_compatibility --path . -s res://addons/puppeteer/editor/puppet_cli.gd -- \
  render figures/hana.puppet /tmp/hana.png --pose ParamAngleX=-25 --pose ParamAngleX=25,ParamMouthOpenY=1 --pose ParamEyeLOpen=0,ParamEyeROpen=0 --size 400
```
`check` poses every slider at its ends, sliders that move the same layer together, the corners of the head angles and every motion, and prints one line per
problem with the layer and the pose, for example `ERROR: head.hair_front: 14 of 120 triangles turn inside out at ParamAngleX=30`.
- *turn inside out* / *stretched*: a key shape pulls points across each other. Reduce the offsets/values of that layer's bindings (`set_key_value`, `add_offsets`
  with smaller deltas), or put more rows into the mesh (smaller `--density`) and re-import.
- *crushed*: part of a layer is squashed while the rest is not; usually one lattice point moved too far.
- *travels ... of the figure's height*: a layer moves too far for the slider's range; lower the key's value.
- *jumps in one frame during a motion*: a kink in the motion's keys or two key shapes that fight; smooth the keys (`set_curve_interp '["<motion>","<slider>","smooth"]'`).
`render` writes the poses side by side (tile 1, 2, ...); `--motion idle@1.5` draws a motion at 1.5 s, and with `--physics` the motion is played frame by frame
so hair, skirts and springs are swinging in the picture (`--motion` can be given several times for several tiles). Every tile is framed on its own; add `--same-frame` to draw all `--pose` tiles in one frame (the box of
all the poses), which you need to judge a wing or a tail that moves a long way.

**A clean `check` does not mean the figure looks right. Always look at close-ups of the face at the extremes**, one sheet, and judge each tile:

```sh
xvfb-run -a GODOT --rendering-driver opengl3 --rendering-method gl_compatibility --path . -s res://addons/puppeteer/editor/puppet_cli.gd -- \
  render figures/hana.puppet /tmp/face.png --focus face --size 520 --pose "" --pose ParamAngleX=30 --pose ParamAngleX=-30 --pose ParamMouthOpenY=1 --pose ParamEyeLOpen=0,ParamEyeROpen=0
```
(neutral, full turn right, full turn left, mouth open, eyes shut; add `ParamAngleY=+-30` and your own expressions). Look for:
- an eye, iris or brow **covered by hair** or another layer (the check reports eyes covered by hair, but look anyway), also at full head turn: narrow or move the layer;
- the head turn reads as a **sideways shift only**: nose, eyes and bangs should move by different amounts and the far side of the face should get narrower (the presets do this;
  if you add your own turn, move the nose most, the face outline least, and shrink the far eye);
- **thin lines** (mouth, brows, lashes) that are broken, dashed or missing: they were drawn too thin (under about 4 px at full size) or the mesh does not cover them, so draw them thicker;
- features that **float** off the face, a mouth open picture that shows when the mouth is shut, eyes that do not close fully, teeth or tongue outside the mouth;
- clothes and hands: collars, hands and edges that look like blobs; draw hands as a simple mitten with a thumb, not a stump;
- eyes that **vanish or turn to a pale dashed line** when shut or half shut (add the `Eye closed L/R` layers), a thin line above the mouth at rest (the open mouth must fade out: it does with the presets), brows whose inner ends point up (the figure looks worried): draw them level;
- a different **side** on layers (left and right swapped) or asymmetry that was not meant.
Fix the art or the key shapes, import again (the rig is kept), and look again. Only a clean `check` **and** close-ups and a full-body picture that look right is done.

A worked example: `addons/puppeteer/demo/hana/build.sh` draws a character from code (`make_art.py`) and builds it with exactly the steps of this skill
(import, presets, own sliders and groups, hair and skirt chains, three expressions, three motions, check). Read it for the ids and arguments.

## 8. Use it in a game

Save is automatic. Add a `PuppeteerFigure` node, set its `data` to the `.puppet` (or drag the file into a scene), and use `figure.set_parameter("mouth_smile", 1.0)`,
`figure.play_motion("nod")`, `figure.set_expression("happy")`. `calm_idle = true` gives a small idle. `PuppeteerSpeaker` plays a sound with lip sync.
Export the figure with the game; the `addons/puppeteer/editor`, `.../skills` and this file are left out of exports on their own.

## Rules

- The artwork must be yours or licensed for this use. Never copy characters, sample models or art you are not allowed to use into the project.
- The Live2D SDK is the developer's own download under Live2D's terms; do not fetch it or accept terms for them. Puppeteer figures need no SDK.
- Do not edit the `.puppet` JSON by hand when a `call` step does it (the steps keep sliders, bindings and chains consistent); if you do, run `validate` after.
- Do not add an AI model to the game or the export. Everything here happens in the editor, at design time.
- When a step is refused, read the message, run `info`, fix the id or value; do not retry the same call.

## Credits

The idea of an agent skill for building avatars follows mesh-avatar-studio's `create-avatar` skill (MIT, Yuki Shindo, see `THIRD_PARTY_NOTICES.md`); the text and
the steps here are written for Puppeteer.
