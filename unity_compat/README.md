# unity_compat

C# compatibility layer so Unity scripts can compile against `UnityEngine` on Godot's C# build.
See `docs/godot-noa/UNITY_CSHARP_COMPAT.md`.

- `UnityEngine.Core`: pure C# types with Unity semantics (no Godot dependency). Test: `cd UnityEngine.Core.Tests && dotnet run`.
- `UnityEngine.Godot`: Godot-bound layer (GameObject, Transform, MonoBehaviour, host node). Not compiled yet; needs the Godot C# build.
