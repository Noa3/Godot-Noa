# FaceRig3D: ARKit face shapes, expressions, gaze and lip sync for 3D characters

Module `face_rig` (can be disabled with `module_face_rig_enabled=no`; dropped from slim builds when the project does not use the node). Nothing changes for existing projects: the node does nothing until it is added, and the import option adds it only to models that carry ARKit blend shapes.

## What Godot has and what was missing

| | Godot 4.9-dev | Here |
|---|---|---|
| Blend shapes from glTF (with `targetNames`) | yes, `MeshInstance3D.set_blend_shape_value()` | unchanged, used as is |
| Mapping of shape names to a standard set | `XRFaceModifier3D` has a name table (ARKit, Unified Expressions, SRanipal, Meta), but only for live XR face tracking | `FaceRig3D` uses the same idea for any character, with the 52 ARKit channels as one fixed vocabulary |
| Expressions (smile, frown, ...) as data | nothing | `FaceExpression` resources and ten built-in presets |
| Eyes that follow a target, blinking, lids that follow the eyes | nothing | gaze through shapes and/or eye bones, auto blink, saccades |
| Lip sync | nothing | viseme weights (Oculus set of 15) with a fallback built from ARKit shapes, vowel input |
| Editor | blend shape values are in the mesh's inspector, one mesh at a time | one node, 52 sliders, expression buttons, a report of what was found |

## Quick start

1. Import a model that has ARKit-named blend shapes. The import setting **Face Rig > Add Node** (default **Auto**) adds a `FaceRig` node when a mesh has at least ten ARKit shapes. Or add a `FaceRig3D` yourself, next to the character's meshes (same parent).
2. Select the node. The panel on top says how many of the 52 shapes were found. The buttons set the sliders under **Shapes** to an expression (undoable); you can key those sliders in an `AnimationPlayer` like any property (`shapes/jawOpen`).
3. In a script:

```gdscript
@onready var rig: FaceRig3D = $Character/FaceRig

func _ready():
    rig.auto_blink = true
    rig.look_target = rig.get_path_to($Camera3D)
    rig.blend_to_expression(&"happy", 0.8, 0.3)
```

`rig.get_report()` returns what it found: meshes, matched and missing channels, unmatched shape names, bones, and what drives the eyes and the jaw.

## Which names are found

The 52 ARKit names (`eyeBlinkLeft`, `jawOpen`, `mouthSmileRight`, ...), in any case, and the spellings tools use: `mouthSmile_L`, `MouthSmile.R`, `Eye_Blink_Right`, `blendShape1.jawOpen` (a prefix before `.`, `:`, `/`), `arkit_browInnerUp` (tags `arkit`, `bs`, `blendshape`, `face`, `head`, `ctrl`, `morph`), `EyeClosedLeft` (Unified Expressions). A channel the ARKit set has only once (`cheekPuff`, `browInnerUp`) is also found under its Left and Right spellings. Visemes are `viseme_PP`, `viseme_aa`, `vrc.v_pp` and similar; a bare `E` or `I` is not taken for one. A blend shape that matches nothing is listed in the report and left alone. Name matching is the static `FaceRig3D.match_shape_name()` / `match_viseme_name()`.

## Layers

All layers add up and are limited to 0..1 per shape; every mesh the rig drives gets the same values.

1. **Shapes** (`shapes/<name>`, `set_shape_weight()`): by hand, script, animation.
2. **Expression** (`expression`, `expression_weight`, `blend_to_expression()`): a built-in preset (neutral, happy, sad, angry, surprised, disgusted, fearful, contempt, smirk, thinking) or an entry of `expressions` (a `FaceExpression`). A name in an expression that is not an ARKit channel is applied to a mesh shape of exactly that name. The preset weights are our own numbers, tuned by eye on a made-up head; judge them on your model and replace them with your own expressions where they are off.
3. **Gaze** (`look_target`, `gaze_degrees`, `gaze_limit`, `eye_mode`, `lid_follow`, `saccades`): angles are measured in the frame of the head (the parent of the eye bones follows the head animation), positive yaw is to the character's left. With eyeLook shapes the rig drives those; without them it turns the eye bones by the same angle (found by name: `LeftEye`, `eye.L`, `J_Adj_L_FaceEye`, ... or set `left_eye_bone`, `right_eye_bone`). The bone turn is computed relative to the bone's rest pose, so bone axis conventions do not matter.
4. **Jaw** (`jaw_mode`, `jaw_open_degrees`): `jawOpen` goes to the shape if a mesh has it, else the jaw bone turns by `jaw_open_degrees * jawOpen`.
5. **Blinking** (`auto_blink`, `blink()`): a quick close and a slower open on both eyes, at random times, now and then two in a row. Blinking and saccades do not run in the editor.
6. **Visemes** (`set_viseme_weight()`, `set_vowel_weights()`): a mesh with its own viseme shapes gets those; any other mesh gets the same mouth built from ARKit shapes (jawOpen, mouthFunnel, mouthPucker, ...). `set_vowel_weights({"a": 0.8})` takes the five vowels, which is the form the vowel detector of the Puppeteer package returns (`PuppeteerVowelDetector.analyze`), so a voice can drive the mouth of a 3D character. The detector is plain signal processing for speech and approximate; it has not been tried on this node with real recordings.
7. **Smoothing** (`smoothing`, seconds): a low pass over the result; 0 (default) is right when an animation already moves the values smoothly.

The rig runs after the `AnimationPlayer` (process priority 10), so what it writes is not overwritten in the same frame. A bone it turns (eyes, jaw) ignores an animation track for that bone.

## Test

`tests/face_rig` (no window needed): `godot --headless --path tests/face_rig`. It builds a small made-up head and skeleton, so no model is needed, and checks 231 things: all 52 names find themselves, other tools' spellings, expressions and their fades, own and custom shapes, gaze through shapes (left/right/up/down mapping, limits, a moving target), blinking, visemes with and without own shapes, smoothing, and the eye and jaw bones (axis, angle, direction of the chin, a rotated character). Prints `RESULT: PASS`.

Checked in the cloud (2026-12-31): the glTF import of a Blender-made head with 16 ARKit shape keys added a `FaceRig` node that matched all 16, and the inspector panel in the real editor (software Vulkan) showed the report and the expression buttons and changed and reset the slider values with undo.

## Limits

- No lip sync from audio in the engine: the node takes visemes or vowels; getting them from a voice is the job of a detector (the Puppeteer package has one for vowels) or a viseme tool. A phoneme-based detector in C++ is a possible next step.
- The expression presets and viseme tables are untuned numbers on a made-up head, not a measured FACS rig. They are a starting point.
- Not tested with a production face rig (MetaHuman or Ready Player Me export); the names match, the look of the result depends on the model.
- Corrective shapes (a shape that appears only when two others are on) are not in the 52; models that have them can use `expressions` with their own names.
- Tongue, teeth and eyelashes follow when they are separate meshes with the same shape names; a separate mesh with only some of them is fine.
