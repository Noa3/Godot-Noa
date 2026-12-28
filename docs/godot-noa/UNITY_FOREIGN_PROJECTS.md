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

"Before" is the compatibility layer of the previous branch with whole-script exclusion, "after" is this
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
game logs one warning per disabled place with file and line when it starts (editor Debugger > Errors).
The Mirror exception in the table (`KcpTransport.Awake` overflow) was a compatibility-layer bug: `uint`,
`ushort`, `byte` and other integer fields were not converted from the scene and stayed 0. Fixed.
Pointer handlers on UI objects now cover drag (begin, drag, end, drop), scroll, select/deselect and
submit besides click/enter/exit; `LineRenderer` created by scripts draws a camera-facing ribbon.
