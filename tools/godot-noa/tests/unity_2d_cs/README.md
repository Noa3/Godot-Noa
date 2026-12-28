# unity_2d_cs

Runs Unity C# scripts (`unity_compat/UnityEngine.Godot`) against the kind of node tree the Unity 2D import builds
(Node2D game objects marked with the meta `unity_go`, a `RigidBody2D`, helper children such as `Sprite`, an
Animator with `AnimatorVariables`). Checks that `GameObject`, `Transform`, `Rigidbody2D`, `Collider2D` and `Animator`
use Unity's units and y-up (100 px per unit, y down in Godot, rotation about z mirrored).

Build like `tools/godot-noa/tests/unity_animator_cs` (see its README), then run
`godot.linuxbsd.editor.x86_64.mono --headless --path .`. 
