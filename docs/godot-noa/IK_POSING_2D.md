# Posing 2D characters with IK (module `ik_posing_2d`)

Goal: set up a 2D character made of `Skeleton2D` and `Bone2D` conveniently: set a target, drag it, make keyframes. The 2D counterpart of `IK_POSING.md`.

The module uses the existing IK stack (`SkeletonModificationStack2D` with `SkeletonModification2DTwoBoneIK` and `SkeletonModification2DFABRIK`), not a second system. It exists only in the editor.

## Use

1. In the Hierarchy dock select the **Bone2D** that should reach the target (tip of the arm or leg), right-click, **Add IK Handle...**.
2. Choose the solver: *Two Bone* (arm, leg: the chosen bone and its parent) or *FABRIK* (long chain, "Bones in chain" sets the length). With Two Bone the bend direction can be flipped.
3. This creates a `Marker2D` as target directly under the scene root, at the tip of the chosen bone, and the IK stack on the `Skeleton2D` (an existing stack only gets the new entry and is switched on). The target is selected afterwards.
4. Drag the target with the normal Move tool in the 2D view: the bones follow.
5. Keyframes: open an `AnimationPlayer` with an animation, select the `Skeleton2D`, right-click:
   - **Key IK Targets** writes the position of all targets as keys. The IK stack stays active and computes the bones at run time.
   - **Bake IK Pose to Bone Keys** writes the rotation of all bones in the IK chains instead. Then switch the stack off (*Enabled* off), otherwise it keeps pulling the bones to the target.

## Limits

- Only Two Bone and FABRIK. CCDIK, Look At and Jiggle remain available through the IK stack's Inspector.
- There are no handles of their own: the target is a normal node and is moved with the normal tools.
- Skeletons from instanced scenes need "Editable Children". The dialog says so.

## Files

`modules/ik_posing_2d/editor/ik_posing_2d_editor.{h,cpp}`.
