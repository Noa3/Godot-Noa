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
2. **MonoBehaviour.** A plain C# class (not a Godot class), so user scripts need no `partial` keyword and no `[Export]`
   (Godot's source generators would otherwise reject unchanged Unity scripts). A Godot node `UnityBehaviourHost`
   (child of the GameObject's `Node3D`) creates the user's type by file name, injects the serialized fields and drives it.
   One host node per script handles Unity's several-scripts-per-GameObject. `gameObject`/`transform` resolve to the parent node.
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

## Status of the Godot layer

`unity_compat/UnityEngine.Godot` contains GameObject, Transform, MonoBehaviour (lifecycle by reflection, coroutines, Invoke),
the single frame driver and `UnityBehaviourHost`. **It has not been compiled yet**: generating the GodotSharp bindings in the
cloud container did not finish (the mono build itself works). It needs the C# build on Noa's PC.
Missing: Input, Physics, Rigidbody/Collider/Camera/Light component wrappers, object references in serialized fields,
importer step that creates the host nodes from `unity_components`.

## Done so far

- `unity_compat/UnityEngine.Core`: Mathf, Vector2/3, Quaternion (ZXY Euler, LookRotation, Slerp, RotateTowards), Color, Time, Debug, Random.
  Tested with `unity_compat/UnityEngine.Core.Tests` (`dotnet run`): all checks pass.

## Next (in this order)

1. Vector2/4, Color, Rect, Bounds, Ray, Time, Debug, Random in the Core assembly (pure C#, testable here).
2. `UnityEngine.Godot` assembly: MonoBehaviour, GameObject, Transform, Component lookup, lifecycle, coroutines (needs a C# build to compile/test).
3. Importer: attach scripts (`.cs` is copied by the project import) and wire `unity_components` injection.
4. Physics/Input mapping; run a real small Unity project on Noa's PC and list what fails.

## 2D scenes

`GameObject`, `Transform`, `Rigidbody2D`, `Collider2D` (Box/Circle) and `Animator` also work on imported 2D scenes.
The import marks every game object node with the meta `unity_go` (plus `unity_tag`, `unity_layer`); helper children
such as `Sprite` or collision shapes are not game objects and do not show up in `transform.childCount`.
Scripts keep Unity's units and y-up; the C# layer converts at the border: 100 pixels per unit, y down, rotation about
z mirrored (counter-clockwise positive in Unity). `tools/godot-noa/tests/unity_2d_cs` checks this headless on a mono
build. Not yet in 2D: `Physics2D` queries, 2D collision callbacks, `Camera` for `Camera2D`, scripts attached by the
importer (`UnityBehaviourHost` nodes are still created by hand or by the future script step).
The runtime needs `net10.0` (GodotSharp 4.9 only ships that) and adds its drivers deferred, so scripts can start while the
main scene is still loading.

## Scripts of imported scenes (status 2026-12-27)

The importer stores every script component as `unity_components` meta on the game object node: script path, serialized
fields (object references resolved to node paths: `{__ref: scene|asset|none, path, type, id}`), `enabled` and the
component id. Prefab instances apply field and `m_Enabled` overrides. The runtime (`UnityBootstrap` autoload, written
into `project.godot` together with the `.csproj` and a copy of the compatibility sources in `addons/unity_compat/`)
does the rest:

1. nodes with the meta are collected when they enter the tree (scene load, prefab `Instantiate`) and handled in one batch;
2. all behaviours of the batch are created, then all fields injected (references can point at any of them),
   then `Awake` of all, `OnEnable` of all, `Start` before the first `Update` (Unity's order);
3. disabled scripts (`m_Enabled: 0`) and inactive objects (`process_mode` disabled) get no callbacks;
4. `OnTrigger*`/`OnCollision*` (also `2D`) come from the Area/RigidBody signals, both objects of a pair are told;
5. `Physics2D.Raycast/OverlapCircle/OverlapBox`, `Instantiate` (prefab asset or scene object), `LayerMask`.

A script that does not compile does not stop the project: `tools/godot-noa/unity_build_scripts.py PROJECT` builds,
leaves out the files with errors (`unity_excluded_scripts.props`) and lists them in `unity_import_report.md`
(names hidden with `--summary`). Scripts without a class at runtime are reported by `UnityScripts.Problems`.
`tools/godot-noa/tests/unity_platformer` imports a small Unity-style 2D platformer, builds it and plays it with a bot.
Not yet: UI (uGUI/UI Toolkit scripts), assets as field types (Sprite, AudioClip, Material), SceneManager, `Physics`
(3D) overlap helpers beyond what exists, async/await helpers, ScriptableObjects.

### Assets in fields, ScriptableObjects, scenes (2026-12-27)

- `.asset` files are imported one file at a time (`unity_asset` importer): the result is a `Resource` with meta
  `unity_asset` = `{type, script, name, fields}`; references inside are `{__ref: asset, path}`. Binary files and files
  above 16 MB become empty resources and are counted in the report. Memory use does not depend on the project size and an
  interrupted import continues with the files that have no `.import` yet. `UnityAsset::read_guid(guid)` is the generic
  reader other converters can use.
- Fields of type `Sprite`, `Texture2D`, `AudioClip`, `Material` and `ScriptableObject` (also derived classes, one shared
  instance per file) are filled from the imported resources. `AudioSource` and `SpriteRenderer` wrap the Godot nodes.
- `SceneManager.LoadScene(name | index)`, `GetActiveScene`, `sceneLoaded`: the build list comes from
  `unity_import/build_scenes` in `project.godot` (written from `EditorBuildSettings.asset`).
- Shipping: the editor looks for the folder `unity_compat` next to the executable, one or two folders above it (so
  `bin/godot...` inside the repository works) or in `GODOTN_UNITY_COMPAT`. A packaged editor must contain `unity_compat/`
  (the two folders `UnityEngine.Core`, `UnityEngine.Godot`, `UnityEngine.UIElements` if present, `*.cs` files only).

### uGUI (2026-12-27)

Canvas, RectTransform, Image (simple, sliced, tiled, filled), RawImage, Text, TextMeshPro text, Button, Toggle, Slider,
InputField, CanvasGroup, Mask and CanvasScaler (kept as meta `unity_canvas_scaler`) become Godot Controls with the same
names and hierarchy (`UnityUGUIConverter`). A Canvas object becomes a `CanvasLayer` (sorting order = layer) and its children
anchor to the viewport. Anchors, pivot and offsets follow Unity's formulas exactly (offsetMin = anchoredPosition -
sizeDelta * pivot, y flipped). Object references from scripts (`public Text scoreText;`) resolve like any other component.
Prefab instance overrides of RectTransform and component values are applied. The C# side offers `RectTransform`,
`Canvas`, `CanvasGroup`, `UnityEngine.UI.{Image, RawImage, Text, Button, Toggle, Slider, InputField}`,
`TMPro.{TMP_Text, TextMeshProUGUI, TMP_InputField}`, `UnityEvent` and the pointer handler interfaces
(`IPointerClickHandler`, ...). Inspector `onClick` / `onValueChanged` calls run through reflection. Slider fill and
handle follow the value; the check mark of a Toggle follows `isOn`.
Not converted (counted in the report, layout stays as saved): world-space canvases
(shown as overlay), TextMeshPro font assets (default font), radial fill on atlas sprites (the fill shader uses the
texture's UV).

### Canvas Scaler and layout groups (2026-12-27)

- Canvas Scaler (Constant Pixel Size, Scale With Screen Size with Match Width Or Height / Expand / Shrink): the settings stay
  on the CanvasLayer (`unity_canvas_scaler`). At run time the layer is scaled by Unity's factor (log interpolation between
  width and height) and its direct children get the rect of the scaled virtual screen, recomputed when the window size
  changes. Only the UI is scaled, the game world is not (a window-wide content scale would scale both). Constant Physical
  Size is treated as 1.
- Horizontal/Vertical/Grid Layout Group, Content Size Fitter and Layout Element (`UnityLayoutEngine`): Unity's Auto Layout
  rules - minimum, preferred and flexible sizes bottom-up, then the rects top-down, along x first, then y; padding,
  spacing, child alignment, control child size, force expand, reverse arrangement, grid constraints and start corner/axis.
  Text and picture sizes come from the Label and texture. A layout root is laid out again when sizes, children or texts
  change (checked once per frame); `LayoutRebuilder.ForceRebuildLayoutImmediate` works. Layout groups are recognized by the
  fixed guids of the uGUI package scripts, an unknown group type is treated as vertical and counted in the report.

### ScrollRect, Scrollbar and Dropdown (2026-12-27)

- ScrollRect (`unity_ui.Scroll`): `UnityScroll` moves the content `Control` itself. Dragging starts after Unity's 5 px
  threshold, the mouse wheel scrolls by `scrollSensitivity` per notch, inertia decays with `decelerationRate`, `Elastic`
  uses Unity's rubber band while dragging and `SmoothDamp(elasticity)` to pull back, `Clamped` stops at the edges,
  `Unrestricted` does not. `normalizedPosition`, `velocity`, `StopMovement()` and `onValueChanged` (also the Inspector
  calls) work. Scrollbars follow the content (size, value, hidden when everything fits for the auto-hide modes) and can be
  dragged; like Unity, a ScrollRect sets its scrollbars to left-to-right / bottom-to-top.
- Scrollbar: handle anchors are set like Unity (offsets stay), `value`, `size`, `numberOfSteps`, `direction`,
  `onValueChanged`. A click on the track moves the handle to the pointer instead of paging.
- Dropdown / TMP_Dropdown become an `OptionButton` whose own drawing is switched off (Unity's caption, arrow and
  background children draw the closed state). The popup is Godot's, not the cloned template. `value`, `options`,
  `AddOptions`, `ClearOptions`, `RefreshShownValue`, `captionText`, `onValueChanged` (Inspector calls too) work.
- A drag past the 5 px threshold cancels the click of Buttons and Toggles inside (as in Unity).
- Not done: the template's per-item styling, `ScrollRect` on world-space canvases.
- Checked against the uGUI scripts' guids found in an MIT licensed sample project (only guids compared, nothing copied):
  Horizontal/Vertical layout group guids are right; the Grid group is told by `m_CellSize` as a fallback. The importer
  recognizes components by their serialized fields and uses guids only for the layout group type.

### 3D playthrough test (2026-12-27)

`tools/godot-noa/tests/unity_3d/run.sh` imports a small Unity-style 3D arena (scene text written by `make_scene.py`, five
scripts) and plays it headless like the 2D platformer: a rigid-body ball with `AddForce` (force and impulse), a downward
`Physics.Raycast` ground check with a layer mask, `OnTriggerEnter` pickups that `Destroy` themselves, `OnCollisionEnter`
against a tagged hazard, `Transform.Rotate`/`Translate` (world space) in `Update`, a coroutine with `WaitForSeconds`, and a
`LateUpdate` follow camera with `LookAt` and `Camera.main`. The run found one gap, now closed: the
`Physics.Raycast(origin, direction, maxDistance, layerMask)` overload (plus `Linecast` and `Raycast(Ray, ...)` without `out`).

### 3D Animator, layers and masks (2026-12-27)

Audit result: the Animator import was 2D only (Node2D, pixel units), used the first layer only and read clips from `.anim`
files only. Now:

- A 3D GameObject with an Animator gets an `AnimationPlayer` and `AnimationTree` like in 2D. Clips convert position,
  Euler, quaternion and scale curves (Z mirrored: position z negated, quaternion x/y negated), single-axis
  `m_LocalPosition/Scale/localEulerAngles` curves and `m_IsActive`. Curves of a node that does not exist (a bone of a
  skinned FBX, for example) are counted in the report.
- Layers: layer 0 stays the root state machine when there is only one layer. With more layers the root is a blend tree
  (`Layer0`, `Layer1`, ...) where each extra layer is blended over the ones below with a Blend2 (override) or Add2
  (additive) node. The default weight becomes the node's parameter (`unity_layers` meta on the tree), the transform
  elements of an Avatar Mask (`.mask` file) become the node's filter (weight 0 excluded).
- C#: `Animator.layerCount`, `GetLayerIndex/Name`, `GetLayerWeight`, `SetLayerWeight` (layer 0 is always 1);
  `IsInState` and `Play` use the base layer.
- Not done: clips inside FBX files and humanoid (muscle) clips: they need the retarget profile that PR 125
  (`humanoid_setup`) produces, and bone tracks (`Skeleton3D:bone`) instead of node paths; humanoid body-part masks (the
  layer then applies to all bones); synced layers use their own states; Godot's blend of a track that only a weighted
  layer animates is `weight * value` (Unity blends against the current pose).
