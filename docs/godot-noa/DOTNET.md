# C# in the fork: .NET 10, C# 14 and the runtime per platform

Checked against the source (`master` at `a6adce9266`) and with a Mono build of our own.

## Summary

- The fork already uses **.NET 10 and C# 14**. This comes from Godot itself (upstream PR #123738, "Upgrade packages and minimum TFM required to `net10.0`"). Nothing has to be built in the fork for this.
- On the desktop, C# runs on **CoreCLR** (through `hostfxr`). The game brings the runtime along at export; .NET does not have to be installed on the players' machines.
- Old projects (net8.0, net9.0) are raised to `net10.0` automatically when opened. This is necessary because `GodotSharp` is now built only for `net10.0`.
- New projects get `net10.0`. If you want, you can enter a higher framework (e.g. `net11.0`) in the `.csproj`; the editor leaves it.

## Where things are set in the source

| What | Where |
|---|---|
| Minimum framework of new and opened projects | `modules/mono/editor/GodotTools/GodotTools.ProjectEditor/ProjectGenerator.cs` (`GodotMinimumRequiredTfm`) |
| Raising old projects when opening | `ProjectUtils.UpgradeProjectIfNeeded` → `EnsureTargetFrameworkMatchesMinimumRequirement` |
| `GodotSharp`, editor tools | all `.csproj` under `modules/mono` with `net10.0` and `LangVersion` 14 |
| Source generators, SDK package | `netstandard2.0` (Roslyn requirement), `LangVersion` 10; they also read C# 14 code |
| SDK version for building | `modules/mono/global.json`: 10.0.100, `rollForward: latestMajor` |
| Loading the runtime | `modules/mono/mono_gd/gd_mono.cpp`: `hostfxr`/`coreclr` (desktop), `libmonosgen-2.0.so` (Android) |
| Android export checks the framework | `platform/android/export/export_plugin.cpp` (`_validate_dotnet_tfm("net10.0")`, only without Gradle build) |

## Platforms

| Platform | Runtime in the fork | State |
|---|---|---|
| Windows, Linux, macOS | CoreCLR (self-contained at export) | runs; tested with this fork: Linux |
| Android | Mono runtime (`UseMonoRuntime`); optionally the export option `dotnet/android_use_linux_bionic` (runtime ID `linux-bionic`, i.e. the .NET runtime instead of Mono) | The export itself says "experimental". Microsoft moves .NET MAUI to CoreCLR in .NET 11 and removes the Mono switch for Android there; Godot is not there yet |
| iOS | NativeAOT (`PublishAot`) | foreseen in the source (`iOS.props`); not tested (needs macOS and Xcode) |
| Web | Mono interpreter, statically linked into the web template (`UseMonoRuntime`, `browser-wasm`) | experimental, only 2D checked in a browser test; needs the workload `wasm-tools`. Idea and basis: upstream draft PR #106125 by Raul Santos. See `CSHARP_WEB.md` |
| Consoles | not planned | |

## .NET 11

.NET 11 came out on 10 November 2026 (support 24 months); .NET 10 stays the LTS version until November 2028. C# 15 (union types) needs .NET 11. Recommendation: the default stays `net10.0`; do not make `net11.0` the default while Android/iOS in Godot still use the old runtime binding. The Android export without Gradle requires exactly `net10.0`.

## Test recipe (cloud, no graphics card)

With the .NET SDK 10.0.100 (from `builds.dotnet.microsoft.com`) and a Mono build of the editor with few modules:

```bash
scons platform=linuxbsd target=editor module_mono_enabled=yes \
  modules_enabled_by_default=no module_regex_enabled=yes module_freetype_enabled=yes \
  module_svg_enabled=yes module_text_server_fb_enabled=yes module_jpg_enabled=yes \
  module_webp_enabled=yes module_gdscript_enabled=yes module_zip_enabled=yes \
  module_mbedtls_enabled=yes module_tilemap_enabled=yes \
  optimize=none debug_symbols=no x11=no wayland=no vulkan=no opengl3=no \
  dbus=no speechd=no fontconfig=no udev=no alsa=no pulseaudio=no -j4
bin/godot.linuxbsd.editor.x86_64.mono --headless --generate-mono-glue modules/mono/glue
python3 modules/mono/build_scripts/build_assemblies.py --godot-output-dir bin \
  --godot-platform=linuxbsd --push-nupkgs-local /tmp/nuget-local
dotnet nuget add source /tmp/nuget-local --name local
```

Important: `module_tilemap_enabled=yes` is needed, otherwise `GodotSharp` fails (`Compat.cs` uses `TileMap`). The mono build above was made without `scu_build=yes`. The duplicate `MAGIC` constants in the gdscript module that used to break `scu_build=yes` are gone (`FUNCTION_MAGIC` and `PRECOMPILED_MAGIC` are separate names); according to `DIFFERENCES_FROM_GODOT_4_8.md` the editor build with `scu_build=yes` works again, a mono build with it was not checked.

Result: `GodotSharp`, source generators and `GodotTools` build; a test project with `net10.0` runs headless on `.NET 10.0.0` with
- the `field` keyword in an `[Export]` property,
- a partial property with `[Export]`,
- extension members (`extension(int[] src) { … }`),
- null-conditional assignment (`h?.Value = 7`),
- `[Signal]`, `Callable.From`, Godot types.

An old project (`Godot.NET.Sdk/4.5.0`, `net8.0`, plus `net9.0` only for Android) is rewritten when opened to `Godot.NET.Sdk/<current>` and `net10.0`, builds and runs. The Linux export (release template, `.sln` present) produces the game plus `data_<project>_linuxbsd_x86_64/` with `libcoreclr.so`, `libhostfxr.so`, `libclrjit.so`; the game runs with `DOTNET_ROOT` pointing to a non-existent path.

Not checked (needs a UI or other systems): reloading scripts in a running editor (code in the editor is reloaded through an unloadable `AssemblyLoadContext`), debugger in Rider/VS Code, export for Windows/macOS/Android/iOS.

## Unity scripts

Unity is moving its scripting runtime to CoreCLR: as a preview in Unity 6.7 (Windows, macOS, Linux only), and in Unity 7 it is no longer an experiment and the editor itself runs on CoreCLR. For imported Unity scripts this means: modern .NET APIs and newer C# versions are to be expected as source, and the fork can compile them with .NET 10 and C# 14. The import itself belongs to the Unity import work.
