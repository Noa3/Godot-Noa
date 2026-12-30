# Measuring the Unity import on open-source projects

`tools/godot-noa/tests/unity_foreign/measure.py PROJECT_DIR NAME` copies a Unity project to `/tmp`,
imports it with the mono editor, compiles its C# through `unity_compat`, and starts the first
scene of the build settings headless. It prints one JSON object. Nothing of the measured projects is
stored in this repository; only names, licences and numbers are below.

| Project | Licence | Runtime scripts | Compiling before | Compiling after (of which with disabled statements) | Scenes imported | Main scene |
|---|---|---|---|---|---|---|
| UniTask (`src/UniTask`) | MIT | 159 | 126 | 144 (11) | 2/2 | loads, 120 frames, no exception |
| UniRx | MIT | 228 | 47 | 215 (3) | 3/3 | loads, 120 frames, no exception |
| Mirror | MIT | 397 | 78 | 316 (71) | 45/45 | loads, 120 frames, 1 exception (KcpTransport.Awake overflow) |
| ML-Agents `Project` (+ package sources) | Apache-2.0 | 228 | 35 | 115 (28) | 25/25 | loads, 120 frames, no exception |
| open-project-1 `UOP1_Project` | Apache-2.0 (code) | 275 | 11 | 213 (60) | 50/50 | loads, 120 frames, no exception |

Second round (compatibility API batch 2: Mesh, Texture2D, Scene/SceneManager, NavMesh, Playables, Joint stubs, Input KeyCodes,
GUI/GUILayout, JsonUtility, UnityWebRequest stub, and more), runtime scripts that compile, measured the same way:

| Project | Runtime scripts | Compiling, round 1 (without disabled statements) | Compiling, round 2 (without disabled statements) | Disabled lines, 1 -> 2 | Scenes imported | Main scene |
|---|---|---|---|---|---|---|
| Mirror | 397 | 316 (245) | 339 (302) | 503 -> 278 | 45/45 | loads, 120 frames |
| open-project-1 `UOP1_Project` | 275 | 213 (153) | 218 (166) | 418 -> 391 | 50/50 | loads, 120 frames |
| ML-Agents `Project` | 228 | 115 (87) | 125 (98) | 301 -> 304 | 25/25 | loads, 120 frames |

The project file defines only platform symbols (`UNITY_STANDALONE`, `UNITY_STANDALONE_LINUX`, `ENABLE_MONO`,
`UNITY_ASSERTIONS`), no `UNITY_x_y_OR_NEWER` and no `UNITY_EDITOR`. Defining the version symbols was measured and costs
Mirror 126 of its 397 scripts (213 compile instead of 339): the code behind them uses the newest Unity APIs, while the
branches for older Unity use APIs the compatibility layer has.
`measure.py` needs the project setting `unity_import/source_unity_version`, which it now writes; without it the importers
stay off (plain Godot project).

"Before" in the first table is the compatibility layer of the previous branch with whole-script exclusion, "after" is this
branch; both count the same set of runtime scripts (Editor folders, Editor-only asmdefs and test code
are left out in both). The headless build has no renderer, so "loads" means the main scene is instantiated
and runs 120 frames (`check_scene.gd`); script exceptions are counted from the log.

When a script uses an API the compatibility layer does not have, the build script now disables only that
statement or member (the file keeps its line numbers, the import report lists them) instead of leaving
the whole script out, so a missing API in one base class no longer drops every subclass. A script with
more than 40% of its code disabled is left out as before.

Most common gaps still left (by files affected):
packages not in `Assets` (Unity.Collections/Mathematics, InputSystem, Localization, Addressables,
Cinemachine, ProBuilder, Inference Engine), `Google.Protobuf`/BouncyCastle DLLs, `InputAction`,
`ParticleSystem`, `NavMeshAgent`, `LineRenderer`, `Joint2D`, `UnityEngine.Networking`,
`AsyncGPUReadback`, `AnimatorStateInfo`.

Fixed in this branch: about 60 missing `UnityEngine` types (Bounds, Matrix4x4, AnimationCurve, Gradient,
Resources, PlayerPrefs, Application, Screen, CharacterController, Renderer, Light, EventSystems handler
interfaces, FindObjectsOfType family, GetComponents family, SendMessage, PlayerLoop, SystemInfo,
GUI/GUILayout stubs, ...), `unsafe` code allowed, editor/test code excluded, built-in Unity sprite
GUIDs no longer warn per use.

Fixed: importing open-project-1 for the first time ended with SIGSEGV at process exit. A function-local
`static Ref<Shader>` in the uGUI converter was destroyed after `ObjectDB::cleanup`; it is now released in
`uninitialize_unity_import_module`.
Event interfaces (IDragHandler and so on) compile but are not yet wired to Godot input.

Disabled statements are never silent: the build script writes `unity_disabled_statements.json`, and the
game logs one warning per disabled place with file and line when it starts (Console dock).
The Mirror exception in the table (`KcpTransport.Awake` overflow) was a compatibility-layer bug: `uint`,
`ushort`, `byte` and other integer fields were not converted from the scene and stayed 0. Fixed.
Pointer handlers on UI objects now cover drag (begin, drag, end, drop), scroll, select/deselect and
submit besides click/enter/exit; `LineRenderer` created by scripts draws a camera-facing ribbon.

## The build runs inside the import

The measurements above first ran `tools/godot-noa/unity_build_scripts.py` by hand. Without that step an imported
project has one C# assembly that does not build as soon as one script uses an API the compatibility layer lacks, so
none of its scripts would attach. The step is now part of the import (`modules/unity_import/unity_script_builder.*`,
a C++ port of the script, no Python needed):

- It starts with the first import of the converted project. In the editor it is a background task ("Compiling Unity
  C# scripts" in the background tasks panel, status line per build round, cancelable); headless it runs in place.
- It only touches the converted copy: the project manager copies the Unity folder first (to a destination you choose, without Library, Temp, Logs, obj, Builds and .git, after a free-space check, with progress; there is no in-place option), the builder writes
  `unity_excluded_scripts.props`, `.unity_patched/`, `unity_disabled_statements.json`, and the report section next to
  `project.godot`. `tools/godot-noa/tests/unity_user_path/run.sh` checks that the original folder is unchanged.
- The check build writes into `.unity_build/`, not into the editor's own output: a project assembly that appears in
  the middle of an import crashed the editor. The editor's Build / Run builds the project as usual.
- Disabled statements are editor warnings with file and line (Console dock) and again when the game starts.
  Scripts of the compatibility layer itself that this engine build cannot compile (for example UI Toolkit classes
  when the C# glue lacks them) are left out with a note, never patched.
- When no .NET SDK can be found the import says so in a toast, a warning and the report; the mono editor itself
  refuses to start without an SDK, so this only happens for an SDK in an unusual place.
- To build again, delete `unity_disabled_statements.json` and import a file again.

`tools/godot-noa/tests/unity_user_path/run.sh --platformer` imports the platformer fixture the way the project
manager does (no hand-written project files), builds it through this step and plays the level.
