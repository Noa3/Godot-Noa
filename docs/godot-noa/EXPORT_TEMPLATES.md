# Export templates and C# packages for GodotN

A C# game needs two things that are easy to mix up:

- **The export template** for each target platform, built with `module_mono_enabled=yes`. It is a different file from the template of a project without C#.
- **The C# libraries** (`GodotSharp`, `Godot.NET.Sdk`, the source generators). They come from the editor (`GodotSharp/Tools/nupkgs` next to it), not from the template. Editor and template must therefore be built from the same commit.

## Which template exists where

| Target | Mono template | Where it comes from |
|---|---|---|
| Linux x86_64 | yes | `linux_builds.yml` (`linux-template-mono`), or by hand (below) |
| Windows x86_64 | yes | `windows_builds.yml` ("Template w/ Mono"); by hand with MinGW |
| Android arm64 | yes, release | `android_builds.yml` ("Template arm64 w/ Mono") |
| macOS (universal) | yes | `macos_builds.yml` ("Template w/ Mono"), can only be built on a Mac runner |
| Linux arm64 | not in `master` | PR #502 |

The workflows only start by hand (`workflow_dispatch`). The mono entries were added after a first check on 2026-12-28 found that only Linux had one; the Windows, Android and macOS entries have **not been run yet** (Linux, Windows and Android were built by hand, see below).

## Building by hand (Linux)

On exactly the commit of the editor:

```bash
scons platform=linuxbsd target=template_release module_mono_enabled=yes production=yes lto=none tests=no werror=no -j18
```

Put `bin/godot.linuxbsd.template_release.x86_64.mono` into the export template folder as `linux_release.x86_64`, with a `version.txt` that contains `4.9.dev.mono`. Windows (`use_mingw=yes`) and Android (`arch=arm64`, then `./gradlew generateGodotTemplates`) work the same way with the matching platform flags.

## The C# packages

All three packages are called `4.9.0-dev` in every development build. Two things deal with that:

- **The editor refreshes its copy.** When the C# plugin starts and on every C# build, the bundled packages are unpacked into NuGet's global packages folder (`~/.nuget/packages`) and into `editor_data/mono/nuget_fallback`, replacing a copy whose hash differs ([BundledNuGet.cs](../../modules/mono/editor/GodotTools/GodotTools/Build/BundledNuGet.cs)). So after an engine update, starting the editor once with a C# project is enough for IDEs and `dotnet build`.
- **Without starting a project by hand:** `tools/godot-noa/prepare_nuget.sh <path to the editor>` does exactly that headless, in a temporary project.

**Unique package versions (option, off).** Set `GODOTN_NUPKG_VERSION_SUFFIX=g<commit>` (for example `g60729aa81`) when running `modules/mono/build_scripts/build_assemblies.py`. The three packages then are `4.9.0-dev.g60729aa81`, and the project's `Godot.NET.Sdk/...` line must name that version. It is off by default because the version is written into every project's `.csproj`, so each engine update would mean editing that file.
