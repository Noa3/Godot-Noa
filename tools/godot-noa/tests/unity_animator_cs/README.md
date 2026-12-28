# unity_animator_cs

Compiles `unity_compat/UnityEngine.Godot` against a Mono build of the editor and drives an Animator
(AnimationTree + `AnimatorVariables`, built by hand like the Unity import builds it) from C# through
`UnityEngine.Animator`: parameters by name, a trigger that stays set until a transition using it is taken,
`ResetTrigger`.

1. Build the editor with `module_mono_enabled=yes module_unity_api_enabled=yes`, run
   `--generate-mono-glue modules/mono/glue` and `modules/mono/build_scripts/build_assemblies.py`.
2. Put the `*.nupkg` files of the Release builds into a folder and list it as a source in a `nuget.config`
   next to this project (plus nuget.org).
3. `dotnet build` here, then `godot.linuxbsd.editor.x86_64.mono --headless --path .`.

Expected output: `f8 state=Fall trigger now: False (consumed by transition)` and `after ResetTrigger: False`.
