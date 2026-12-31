# Unity concepts and their GodotN counterparts

Goal: someone coming from Unity should find their way around GodotN. The basis is the structure of the public Unity manual (concepts and behaviour; no Unity code, no Unity assets, no copied documentation text). Everything new is built as a separate module that can be switched off (`module_<name>_enabled=no`), so it can drop out of exports and builds and upstream merges stay simple.

This page is about **features and APIs**. Editor layout and project import are covered in the other Unity documents.

Legend: ✅ available (under another name), 🟡 partial, ❌ missing. Priority: A = blocks switching, B = noticeable, C = nice to have.

| Unity concept | Godot today | State | Prio | Note |
|---|---|---|---|---|
| GameObject + components | node + scripts, scenes | 🟡 different mental model | A | documentation mapping; a `GetComponent`-style helper as module `unity_api` |
| Prefabs (overrides, variants, nested) | inherited/instanced scenes | 🟡 overrides yes, variants through "New Inherited Scene", UI differs | A | prefab workflow in the editor, see `PREFAB_VARIANTS.md` |
| ScriptableObject | Resource | ✅ | – | documentation mapping |
| MonoBehaviour lifecycle (Awake/Start/Update/FixedUpdate/LateUpdate/OnEnable) | `_init/_ready/_process/_physics_process/_enter_tree`, no LateUpdate | 🟡 | A | document `process_priority`; check a LateUpdate equivalent |
| Coroutines (`yield return`) | `await` | ✅ | – | documentation mapping |
| `Mathf` (SmoothDamp, Repeat, DeltaAngle, MoveTowardsAngle …) | `@GlobalScope` maths, no SmoothDamp | 🟡 | B | **done**: module `unity_api`, class `Mathf` |
| Tags & layers (tag list, layer manager) | groups, layer names per type | 🟡 | B | a unified tag/layer editor in Project Settings |
| Animator (state machine, parameters, transitions) | AnimationTree + StateMachine | 🟡 present, handling differs | B | align the editor view |
| 2D rigging and IK (bones, drag IK targets) | `Skeleton2D`/`Bone2D` + IK stack, set up only through the inspector | 🟡 | B | **step 1 done**: module `ik_posing_2d` (Add IK Handle, Key IK Targets), see `IK_POSING_2D.md`. Open: sprite editor and weights |
| Animation Rigging (drag IK targets, constraints, rig builder) | `Skeleton3D` + IK modifier (4.6), targets created by hand as nodes | 🟡 | B | **step 1 done**: module `ik_posing` (Add IK Handle, draggable handles, Key IK Handles), see `IK_POSING.md` |
| Humanoid rig (avatar, auto-configuration) | `BoneMap` + `SkeletonProfileHumanoid`, auto-mapping by hand in the import | 🟡 | B | **step 1 done**: module `humanoid_setup` (button "Set Up Humanoid" in the import dialog), see `HUMANOID_SETUP.md` |
| Timeline | AnimationPlayer (no multi-track timeline across objects) | ❌ | B | own module `timeline` |
| Cinemachine | Camera2D/3D, no virtual cameras | ✅ 3D | B | module `virtual_camera` (priority, blends, follow/look-at, shake); 2D follows |
| UI Toolkit / uGUI (canvas, RectTransform, anchors) | Control nodes | ✅ | – | documentation mapping |
| Input System (actions, maps, rebinding) | InputMap (actions, but no maps, composites, interactions, control schemes) | 🟡 | A | module `input_system`, see `INPUT.md`. Old system (`InputManager`) done; new system in steps B to E |
| Physics (Rigidbody, collider, layer matrix) | CharacterBody/RigidBody/Area, layer bitmasks | 🟡 | B | layer collision matrix in the editor |
| Particle System (module inspector) | GPUParticles/CPUParticles | ✅ | – | see `UNITY_PARTICLES.md` |
| Post-Processing (volume, profile, overrides) | `Environment` + `CompositorEffect` by script, no volume system | ❌ | B | **step 1 done**: module `post_process` (volume, profile, vignette, chromatic aberration, film grain), see `POSTPROCESSING.md`. Open: own effects in the visual editor, particle graph |
| Terrain | community only | ❌ | B | later |
| ProBuilder / grayboxing | CSG nodes | 🟡 | C | |
| Package Manager | Asset Library, no version dependencies | ❌ | B | manifest format + window |
| Asset Store | Asset Library | 🟡 | C | |
| Addressables / AssetBundles | PCK/DLC packages | 🟡 | C | |
| Console (collapse, clear on play, error pause, filter) | Output dock has collapse (consecutive), type filter, clear on play; missing: error pause | 🟡 | B | **Error Pause done** (Project → Tools → Console: Toggle Error Pause) |
| Profiler / Frame Debugger | debugger profiler, no frame debugger | 🟡 | C | see `FRAME_DEBUGGER.md` |
| Project Auditor (finds problems before the build) | nothing comparable | ❌ | B | **step 1 done**: module `project_checker` (Project → Tools → Project Checker, also from the command line), see `PROJECT_CHECKER.md` |
| Build Profiles (scene list, platform, overrides) | export presets | 🟡 | A | **step 1 done**: dialog Project → Tools → Build Profiles (scene list, export presets); export takes only the scenes of the list plus dependencies and the main scene. Open: per-profile overrides, a section "leave out unused code" |
| Editor scripting (`[MenuItem]`, CustomEditor, gizmos, `[ExecuteInEditMode]`) | EditorPlugin, `@tool` | ✅ | – | documentation mapping |

## What was checked against the Unity documentation

Confirmed by web search that the pages exist (titles only; the content could not be fetched from the cloud):

- Build Profiles (Unity 6): "Manage scenes in a build", "Build Profiles window reference". In Unity 6, Build Profiles replace the old Build Settings window, so name and structure follow it.
- Prefabs: "Create variations of prefabs", "Nest prefab instances in other prefabs", "Overrides at multiple levels" confirm variants, nesting and multi-level overrides.

**Not yet checked** (from knowledge of the manual): all other rows, especially Timeline, Cinemachine (a package, not core), Package Manager, tags & layers.

## Order of work

1. **Mathf helpers** (`unity_api`, done): a small, safe start that shows the module pattern.
2. Documentation mapping "Unity → GodotN" (terms, lifecycle table, code examples).
3. Build Settings dialog (A), then the prefab workflow (A).
4. Tags & layers, layer matrix, console improvements (B).
5. Timeline, virtual cameras, package manager (B, larger modules).

Prefab workflow, step 1: Tools menu "Prefab: Create Variant…" (inherited scene), "Revert Instance Overrides" and "Apply Instance Overrides…" (properties of the instance root and of the prefab children; added/deleted nodes follow).
