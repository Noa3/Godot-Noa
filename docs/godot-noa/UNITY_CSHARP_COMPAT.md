# Unity C# compatibility layer: feasibility and plan

Status: study plus a first tested slice (`unity_compat/UnityEngine.Core`). Everything here is written from
publicly documented behaviour. No Unity source code, assets or documentation text is used.

## Verdict

Running Unity MonoBehaviour scripts on Godot's C# build is feasible for a **useful subset**, not 1:1.
The approach is a C# assembly named `UnityEngine` that user scripts compile against unchanged
(`using UnityEngine;`), so the scripts themselves are not rewritten.

What decides how far it goes is API surface, not the runtime: Unity has thousands of members.
A small core (about 400 members: GameObject, Transform, Time, Input, Debug, Random, Mathf, Vector/Quaternion/Color,
Rigidbody, Collider, Physics.Raycast, Camera, Resources, SceneManager, coroutines) should cover simple
gameplay scripts. Whole projects that use Animator, UGUI/TextMeshPro, NavMesh, Addressables, DOTS, Netcode or
third-party plugins will not compile without manual work. These coverage numbers are an estimate, not measured.

## Design

1. **Types.** `UnityEngine.Vector3/Quaternion/Mathf/...` are own structs with Unity's semantics (left-handed, Y up,
   Z forward, Euler order Z-X-Y). Conversion to `Godot.Vector3` etc. happens only at the boundary and flips Z
   (same rule as the scene importer: position `(x,y,-z)`, rotation `(-x,-y,z,w)`).
2. **MonoBehaviour.** `class MonoBehaviour : Godot.Node` (script attached to a node).
   Unity allows several scripts per GameObject, Godot one script per node: the importer creates one child node per extra
   script. `gameObject`/`transform` resolve to the owning GameObject node (parent when the script sits on a helper child).
3. **Lifecycle mapping.**
   Awake/OnEnable -> `_EnterTree` (after field injection), Start -> first `_Process` before Update,
   Update -> `_Process`, FixedUpdate -> `_PhysicsProcess`, LateUpdate -> deferred at end of frame,
   OnDisable/OnDestroy -> `_ExitTree`, OnTriggerEnter/Exit and OnCollisionEnter/Exit -> Area3D / RigidBody3D signals,
   coroutines -> own `IEnumerator` scheduler (WaitForSeconds, WaitForEndOfFrame, yield return null).
   Ordering differences exist: Godot readies children before parents, Unity's Awake order is unspecified but object-by-object.
4. **Serialized fields.** The importer already keeps every script's serialized values in the node metadata
   `unity_components`. The compat layer injects them by reflection in `_EnterTree` (public fields and `[SerializeField]`),
   converting Unity types and resolving object references (fileID -> node/resource). This avoids rewriting user code to `[Export]`.
5. **Input.** Legacy `Input.GetAxis/GetButton/GetKey` mapped to Godot InputMap actions created from Unity's
   `ProjectSettings/InputManager.asset` (importer step, not done yet). The new Input System package is out of scope for now.
6. **Physics.** Raycast/OverlapSphere/etc. via `PhysicsDirectSpaceState3D`. Layer masks map to collision layers.
7. **Out of scope for the first stages:** Animator (separate thread: AnimationTree conversion), UGUI/TextMeshPro
   (Control-based), Editor scripting, DOTS, networking, shaders.

## Open risks

- Needs the Mono (C#) build of this fork on Noa's PC; I could only compile the pure-C# core here (no GodotSharp bindings in the cloud container).
- The Godot-bound layer (MonoBehaviour, Transform wrapper, Input, Physics) is not written yet.
- Behaviour details (e.g. exact Euler angles output, `Time.deltaTime` in FixedUpdate) must be verified against real Unity projects.

## Done so far

- `unity_compat/UnityEngine.Core`: Mathf, Vector3, Quaternion (ZXY Euler, LookRotation, Slerp, RotateTowards).
  Tested with `unity_compat/UnityEngine.Core.Tests` (`dotnet run`): all checks pass.

## Next (in this order)

1. Vector2/4, Color, Rect, Bounds, Ray, Time, Debug, Random in the Core assembly (pure C#, testable here).
2. `UnityEngine.Godot` assembly: MonoBehaviour, GameObject, Transform, Component lookup, lifecycle, coroutines (needs a C# build to compile/test).
3. Importer: attach scripts (`.cs` is copied by the project import) and wire `unity_components` injection.
4. Physics/Input mapping; run a real small Unity project on Noa's PC and list what fails.
