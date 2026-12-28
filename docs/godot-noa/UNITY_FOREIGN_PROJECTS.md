# Measuring the Unity import on open-source projects

`tools/godot-noa/tests/unity_foreign/measure.py PROJECT_DIR NAME` copies a Unity project to `/tmp`,
imports it with the mono editor, compiles its C# through `unity_compat`, and starts the first
scene of the build settings headless. It prints one JSON object. Nothing of the measured projects is
stored in this repository; only names, licences and numbers are below.

| Project | Licence | Scripts | Runtime scripts compiling (before -> after) | Scenes imported | Import warnings | Main scene starts |
|---|---|---|---|---|---|---|
| UniTask (`src/UniTask`) | MIT | 178 | 134/178 -> 128/159 | 2/2 | 3 -> 3 | yes (clean exit) |
| UniRx | MIT | 274 | 52/274 -> 53/228 | 3/3 | 3 -> 3 | yes |
| Mirror | MIT | 924 | 252/924 -> 130/397 | 45/45 | 76 -> 76 | yes |
| ML-Agents `Project` | Apache-2.0 | 70 (+ package) | 14 -> see note | 25/25 | 209 -> 209 | yes |
| open-project-1 `UOP1_Project` | Apache-2.0 (code) | 311 | 48/311 -> 64/275 | 50/50 | 1255 -> 1255 | yes, but see crash |

"Runtime" excludes Editor folders, Editor-only asmdefs and test code, which the build script now
leaves out on its own. The "before" numbers counted those files, so raw counts are not comparable.
Files that still fail mostly fail because of a missing neighbour (one broken base class drops all of its
subclasses), not because of many different gaps.

Most common gaps in all five (by files affected), after the fixes of this branch:
packages not in `Assets` (Unity.Collections/Mathematics, InputSystem, Localization, Addressables,
Cinemachine, ProBuilder, Inference Engine), `Google.Protobuf`/BouncyCastle DLLs, `InputAction`,
`ParticleSystem`, `NavMeshAgent`, `LineRenderer`, `Joint2D`, `UnityEngine.Networking`,
`AsyncGPUReadback`, `AnimatorStateInfo`.

Fixed in this branch: about 60 missing `UnityEngine` types (Bounds, Matrix4x4, AnimationCurve, Gradient,
Resources, PlayerPrefs, Application, Screen, CharacterController, Renderer, Light, EventSystems handler
interfaces, FindObjectsOfType family, GetComponents family, SendMessage, PlayerLoop, SystemInfo,
GUI/GUILayout stubs, ...), `unsafe` code allowed, editor/test code excluded, built-in Unity sprite
GUIDs no longer warn per use.

Known finding: importing open-project-1 for the first time ends with SIGSEGV in the process exit
handlers (after the import has finished; a second run exits normally). Not traced yet.
Event interfaces (IDragHandler and so on) compile but are not yet wired to Godot input.
