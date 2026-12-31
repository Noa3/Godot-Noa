# Setting up a humanoid figure with one click (module `humanoid_setup`)

Goal: set up a human figure the way Unity's *Rig → Animation Type: Humanoid* does. Afterwards, animations of other human figures can be retargeted onto it.

Godot can already do this (`BoneMap` with `SkeletonProfileHumanoid`, renaming and rest-pose correction at import). But the way there was long: create a BoneMap, choose a profile, start auto-mapping. The module shortens it to one button. It exists only in the editor (exports contain none of it).

## Using it

1. Double-click the 3D model (glTF, FBX); **Advanced Import Settings** opens.
2. Select the `Skeleton3D` in the tree on the left.
3. At the top of the inspector is **Set Up Humanoid**. One click creates the BoneMap with the humanoid profile and guesses the bones from their names.
4. Below it, it says how many of the profile's bones were found and which are missing. Assign missing bones in the Bone Map below by hand.
5. **Reimport**. The bones are then named as in the profile (`Hips`, `LeftUpperArm`, ...); animations of other humanoid models fit onto it.

The button appears only on the skeleton page of the import settings. An existing Bone Map is replaced by a new one; the revert arrow on the property brings the old state back.

## Limits

- The guessing uses the name list of the existing auto-mapping (`hip`, `pelvis`, `spine`, `upperarm` ...). Unusual names must be assigned by hand.
- Import dialog only. An already imported model is set up again there.
- Further steps such as Unity's avatar mask are not built.

## Files

`modules/humanoid_setup/editor/humanoid_setup_editor.{h,cpp}`. In addition, a small function `BoneMapper::run_auto_mapping` in `editor/scene/3d/bone_map_editor_plugin.{h,cpp}` that starts the existing auto-mapping without the mapper dialog.
