# Unity humanoid characters

What happens to a Unity character that uses the Humanoid rig type, and what stays different.

## What is imported

- **Avatar to Bone Map.** A model whose `.meta` says `animationType: 3` (Humanoid) carries its bone assignment in
  `humanDescription.human` (Unity slot name to the model's bone name). While the model imports, the importer turns that
  list into a `BoneMap` with Godot's humanoid profile and puts it in the skeleton's `retarget/bone_map`. Godot's own
  retargeting then renames the bones to the profile names (`Hips`, `LeftUpperArm`, ...), makes the skeleton node
  `GeneralSkeleton` and corrects the rest pose. A Bone Map set by hand (for example with the "Set Up Humanoid" button of
  the `humanoid_setup` module) always wins; the Unity map is only used when none is set.
  Slot names are matched like this: `Left Index Proximal` becomes `LeftIndexProximal`; Unity's thumb bones
  (Proximal, Intermediate, Distal) become Godot's `ThumbMetacarpal`, `ThumbProximal`, `ThumbDistal`.
- **Model files in scenes.** A model placed in a scene or prefab (a prefab instance whose source is an FBX/glTF/...)
  now keeps its imported skeleton, skinned meshes and clips. Before, only the static mesh was used. The instance's
  overrides are applied: name, active flag, position/rotation/scale of the root (and of named parts through the model's
  `.meta` name table), and the Animator controller (`m_Controller`).
- **Clips inside model files.** A controller state can use a clip of a model file (`fileID: 7400000, guid: <model>`).
  The clip is taken from the imported model (its name comes from the `.meta` name table, the loop flag from
  `clipAnimations`), and its bone tracks are pointed at the skeleton of the character that plays it. A clip of one
  character therefore plays on another one when both are humanoid-mapped, also when the proportions differ (Godot
  adapts the position tracks to the skeleton's proportions, rotations are relative to the rest pose; in the test the
  hips rise of 0.2 becomes 0.245 on the taller rig).
- Everything goes into the import report (`humanoid:` and `animation:` lines), without asset names in summary mode.

## What stays different from Unity

- **Muscle curves.** Humanoid clips stored as `.anim` files hold muscle values (`Spine Front-Back`, `LeftArm Down-Up`,
  ...) instead of bone rotations. They are not converted; only clips inside model files (bone tracks) work. Converting
  muscles needs Unity's muscle space (per-bone limits and axes), which is not documented publicly in full.
- **Retargeting method.** Unity solves humanoid retargeting in muscle space with the avatar's own T-pose and limits.
  Godot retargets bone rotations relative to the rest pose after the rest pose has been matched to the profile. Poses are
  close for normal humanoids, but not identical for unusual proportions. The limits, twist distribution
  (`armTwist`, `legTwist`), stretch settings and `hasTranslationDoF` of the avatar are not imported.
- **Foot IK, hand IK, look-at.** `OnAnimatorIK`, `SetIKPosition`, `AvatarIKGoal` and the "Foot IK" option of a state are
  not imported. Godot has `SkeletonIK3D`/the `ik_posing` module for this, but nothing connects them to the controller.
- **Root motion.** "Apply Root Motion", the root transform options of a clip (bake into pose, offsets) and
  `Animator.deltaPosition` are not imported. The hips track plays as authored.
- **Avatar masks with body parts.** Masks that name humanoid body parts (head, left arm...) are counted and applied to
  all bones; transform-based masks work (see the animation notes).
- **Axes.** Models are used as Godot imports them. If a character faces the other way than in Unity, that is the model
  importer's axis setting, not part of this step.
- Models are expanded into plain nodes of the converted scene (not kept as a nested scene) so the Animator and scripts
  can sit on them; changing the model file later needs a re-import of the scene.

## Test

`tools/godot-noa/tests/unity_humanoid/run.sh` writes two small rigs of our own (different bone names and proportions,
`Hero` with a clip), Unity-style `.meta` files with a `humanDescription`, a controller and a scene with two model
instances. It imports them headless and checks the bone names, the clip on the other rig (80 degree arm raise, hips
rise scaled to the taller rig) and the scene (controller attached, clip plays on the instance). It needs an editor
build with `module_gltf_enabled` (and `module_fbx_enabled` for real FBX files).
