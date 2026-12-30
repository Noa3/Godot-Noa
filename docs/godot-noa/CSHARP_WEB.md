# Exporting C# projects to the Web

Status 2026-12-29: works in a headless Chromium test (2D and 3D with physics, Compatibility renderer, single-threaded), including the converted Unity platformer fixture. Not yet tested on Noa's PC, in Firefox or Safari, or with the debug template.

## Credit

This builds on the upstream draft pull request
[godotengine/godot#106125](https://github.com/godotengine/godot/pull/106125) "[.NET] Add C# web export support" by
**Raul Santos** (raulsntos). The commit keeps his authorship. That PR was written for 4.5-dev and .NET 9 and was never
merged; what this fork changed on top of it is listed below.

## How it works

Godot's web build cannot load the .NET runtime (CoreCLR needs a native host and JIT). Instead:

- The **Mono WebAssembly runtime** (interpreter only, no JIT or AOT) from the NuGet runtime pack
  `Microsoft.NETCore.App.Runtime.Mono.browser-wasm` is linked **statically into the web export template**
  (`modules/mono/runtime/GetRuntimePack`, `modules/mono/build_scripts/mono_configure.py`).
- The managed assemblies are packed into the `.pck` (only `.dll` files) and loaded from there through a Mono assembly
  preload hook. The game starts through `GodotPlugins.Game.Main.InitializeFromGameProject`.
- The export publishes the game with `-r browser-wasm`, which needs the .NET **`wasm-tools` workload**.

## What a developer needs

- .NET SDK 10 with the workload: `dotnet workload install wasm-tools`. The editor reports a clear error if it is
  missing, and the export dialog shows a warning for C# projects.
- The `web_dotnet_nothreads_release.zip` template (see below). Thread Support and Extensions Support in the export
  preset must be off (the dialog says so).

## Template names and how the editor picks one

The .NET editor looks in `export_templates/<version>.mono/` (for example `4.9.dev.mono`):

| Project | Template file |
|---|---|
| no C# project or solution file in the project root | `web_nothreads_release.zip` / `web_nothreads_debug.zip` (stock template, small) |
| has a `.csproj`, `.sln` or `.slnx` in the project root | `web_dotnet_nothreads_release.zip` / `web_dotnet_nothreads_debug.zip` (Mono runtime inside) |

With the web renderer set to Mobile or Forward+ (`rendering/renderer/rendering_method.web`) the editor asks for the WebGPU variants
`web_webgpu_nothreads_*.zip` and `web_dotnet_webgpu_nothreads_*.zip` instead, see `WEBGPU.md`.

Both can be installed side by side. The template manager (Editor > Manage Export Templates) lists both under "Web" ("Web Single-Threaded" and "Web C# Single-Threaded"), also in the .NET editor; there is no download source for development builds yet, so install them with "Install from a TPZ file". If the one that is needed is missing, the export dialog and the export log name
the full path of the missing file. Only the single-threaded variant exists; with "Thread Support" or "Extensions
Support" the editor would ask for `web_dotnet_dlink_...` or `web_dotnet_...` without `nothreads`, which are not built.

## Building the template (recipe for release builds)

Needs: .NET SDK 10 with `dotnet workload install wasm-tools`, Emscripten 6.0.12 (`source emsdk_env.sh`), the `scons` and
`zstandard` Python packages, and about 5 minutes on 4 cores after the editor is built.

```bash
# 1. Mono editor of this release (any module set), then the C# glue and the assemblies:
scons platform=linuxbsd target=editor module_mono_enabled=yes ...
bin/godot.linuxbsd.editor.x86_64.mono --headless --rendering-driver dummy --generate-mono-glue modules/mono/glue
python3 modules/mono/build_scripts/build_assemblies.py --godot-output-dir bin --godot-platform=linuxbsd

# 2. The web template. It must be built after step 1 and from the same tree: the generated interop table depends on
#    bin/GodotSharp/Api/Release/GodotSharp.dll, which must be the one the games get from the SDK package.
#    Release (use the same flags as the stock web template, plus module_mono_enabled=yes):
scons platform=web target=template_release threads=no module_mono_enabled=yes optimize=size lto=none
#    Debug:
scons platform=web target=template_debug threads=no module_mono_enabled=yes

# 3. Install under the C# names:
cp bin/godot.web.template_release.wasm32.nothreads.mono.zip <templates>/4.9.dev.mono/web_dotnet_nothreads_release.zip
cp bin/godot.web.template_debug.wasm32.nothreads.mono.zip   <templates>/4.9.dev.mono/web_dotnet_nothreads_debug.zip
```

Rebuild the template whenever `GodotSharp.dll` changes (it changes with every module that adds C# bindings, such as
`unity_api`). The module set of the template decides what games can use: a converted Unity project needs 3D,
`unity_api`, physics 2D/3D, and the webp and jpg image modules. The debug template was not built or tested yet.

The template build runs `dotnet publish -r browser-wasm` on `GetRuntimePack.csproj`. That project references the real
`GodotSharp.dll` of the same build, because the generated interop table (`pinvoke-table.h`) must match the assembly the
games ship (builds are deterministic, so the SDK package and the template agree).

## Changes compared with the upstream PR

- .NET 10 and Emscripten 6.0.12: `mono_wasm_load_runtime` has a fourth parameter; the exception-handling support
  library of the runtime pack no longer links, so `runtime/wasm/llvm_runtime.cpp` replaces it.
- The runtime pack's JavaScript library needs the full `dotnet.js` loader. `runtime/wasm/library_godot_mono.js`
  provides only the 33 imports the runtime needs (timers, logging, entropy, stubs).
- Three glue functions returned `int64` where C# expects `Error` (int32); WebAssembly checks indirect call
  signatures, so `await ToSignal(...)` trapped. Fixed in a separate PR.
- `marshal-ilgen` stays enabled (needed for `Callable.From`); debugger, tracing and hot reload components are stubs.
- Reflection-based `System.Text.Json` is switched on by default (trimming turns it off otherwise).
- The web export packs only `.dll` files instead of everything not on a block list.

## Tested projects

- 2D and 3D C# test projects (signals, async, LINQ, reflection, `RigidBody3D` physics, 60 fps). The 3D template zip is 7.3 MiB.
- `tools/godot-noa/tests/unity_platformer` (imported Unity project, C# scripts, UI, 2D physics): exported to Web and played
  in headless Chromium, 40 of 41 checks pass; the one that fails assumes a 1152x648 window while the test page was 640x360.
  A converted Unity project needs the template built with 3D (the Unity layer creates `Node3D`s) and the `unity_api`,
  physics and image modules (webp, jpg).
- A custom .NET folder works: install the SDK with `dotnet-install --install-dir X`, run
  `DOTNET_ROOT=X X/dotnet workload install wasm-tools`, and start the editor with `PATH=X:$PATH DOTNET_ROOT=X`. Nothing is
  needed system-wide.

## Measured (2D, headless Chromium, software GL)

| | C# | GDScript only |
|---|---|---|
| Download (brotli) | 5.9 MiB (wasm 4.4, pck 1.5) | 3.7 MiB |
| First `_ready` | about 1.1 s | about 0.95 s |
| 5M-iteration loop | 117 ms | 305-330 ms |
| 200k Godot calls | 31 ms | 34 ms |
| 20k `Node2D` create and free | 119 ms | 34 ms |

Frame rate stayed at 60 fps.

## Limits

- Interpreter only: heavy managed code is slower than on desktop. No JIT, no AOT.
- No threads: `Task.Run` runs on the main thread; no `System.Net.Sockets`; JS interop of the .NET runtime is not
  available (use `JavaScriptBridge`).
- Invariant globalisation: no ICU data, culture-specific formatting is invariant.
- The template is version specific: one per .NET major version (runtime pack and interop tables).
- Not covered: debugging, hot reload, threads/extensions variants, Firefox/Safari checks.
