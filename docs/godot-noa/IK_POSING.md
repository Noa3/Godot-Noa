# Posing characters with IK in the editor (module `ik_posing`)

Goal: pose a character in the 3D editor. Drag a hand or foot by a handle, the bones follow, and the pose becomes keyframes.

The module builds on what exists (`Skeleton3D`, `TwoBoneIK3D`, `FABRIK3D`, `CCDIK3D`, `JacobianIK3D`, `AnimationPlayer`). It brings no second IK system and exists only in the editor: exported games contain nothing of it (`config.py` builds it for the editor only).

## Use

1. Select the character's `Skeleton3D` in the Hierarchy dock, right-click, **Add IK Handle...**.
2. Click the bone that should reach the target (hand, foot), choose the solver and press **Create**.
   - *Two Bone* (default, for arms and legs): a chain of the chosen bone, its parent and its grandparent (hand, forearm, upper arm), plus a pole target that shows where the elbow or knee points.
   - *FABRIK*, *CCD*, *Jacobian*: long chains (tail, tentacle, spine). "Bones in chain" sets the length.
3. This creates an IK node under the skeleton and a `Marker3D` as target (for Two Bone a second one as pole) directly under the scene root. The new IK node is selected afterwards.
4. In the 3D view, handles for target and pole appear on the selected IK node, connected to the bone. Drag a handle: it moves on the plane facing the camera. Each drag is one undo step. The markers can also be moved with the normal tools; the handles follow.
5. Keyframes: open an `AnimationPlayer` with an animation, select the IK node, right-click:
   - **Key IK Handles** writes the position of target and pole as keys. This is the usual way: the IK node stays active and computes the bones at run time.
   - **Bake IK Pose to Bone Keys** writes the rotation of all bones in the chain as keys instead. Then set the IK node to *Active = off*, otherwise it keeps pulling the bones to the target.

## Limits

- 3D only (2D is in `IK_POSING_2D.md`).
- Handles appear on the selected IK node, not when only the skeleton is selected.
- The solver determines only the position of the hand, not its rotation.
- Skeletons in imported scenes need "Editable Children" so the new nodes can be saved. The dialog says so.

## Files

`modules/ik_posing/editor/ik_posing_editor.{h,cpp}`: handles (`IKHandleGizmoPlugin`), Hierarchy menu (`IKPosingContextMenu`) and the dialog with keys (`IKPosingEditorPlugin`).
