# C# im Fork: .NET 10, C# 14 und die Laufzeit je Plattform

Stand 2026-12-26, geprüft am Quellcode (`master` bei `a6adce9266`) und mit einem eigenen Mono-Build.

## Kurzfassung

- Der Fork nutzt schon **.NET 10 und C# 14**. Das kommt von Godot selbst (Upstream-PR #123738, „Upgrade packages and minimum TFM required to `net10.0`“). Dafür muss im Fork nichts gebaut werden.
- Auf dem Desktop läuft C# auf **CoreCLR** (über `hostfxr`). Das Spiel bringt die Laufzeit beim Export mit; auf dem Rechner der Spieler muss kein .NET installiert sein.
- Alte Projekte (net8.0, net9.0) werden beim Öffnen automatisch auf `net10.0` angehoben. Das ist nötig, weil `GodotSharp` nur noch für `net10.0` gebaut wird.
- Neue Projekte bekommen `net10.0`. Wer will, kann in der `.csproj` ein höheres Framework (z. B. `net11.0`) eintragen; der Editor lässt das stehen.

## Wo im Quelltext was festgelegt ist

| Was | Wo |
|---|---|
| Mindest-Framework neuer und geöffneter Projekte | `modules/mono/editor/GodotTools/GodotTools.ProjectEditor/ProjectGenerator.cs` (`GodotMinimumRequiredTfm`) |
| Anheben alter Projekte beim Öffnen | `ProjectUtils.UpgradeProjectIfNeeded` → `EnsureTargetFrameworkMatchesMinimumRequirement` |
| `GodotSharp`, Editor-Werkzeuge | alle `.csproj` unter `modules/mono` mit `net10.0` und `LangVersion` 14 |
| Source Generators, SDK-Paket | `netstandard2.0` (Roslyn-Vorgabe), `LangVersion` 10; sie lesen aber auch Code in C# 14 |
| SDK-Version zum Bauen | `modules/mono/global.json`: 10.0.100, `rollForward: latestMajor` |
| Laufzeit laden | `modules/mono/mono_gd/gd_mono.cpp`: `hostfxr`/`coreclr` (Desktop), `libmonosgen-2.0.so` (Android) |
| Android-Export prüft das Framework | `platform/android/export/export_plugin.cpp` (`_validate_dotnet_tfm("net10.0")`, nur ohne Gradle-Build) |

## Plattformen

| Plattform | Laufzeit im Fork | Stand |
|---|---|---|
| Windows, Linux, macOS | CoreCLR (self-contained beim Export) | läuft; mit diesem Fork getestet: Linux |
| Android | Mono-Laufzeit (`UseMonoRuntime`); optional Export-Option `dotnet/android_use_linux_bionic` (Runtime-ID `linux-bionic`, also die .NET-Laufzeit statt Mono) | Der Export meldet selbst „experimentell“. Microsoft stellt .NET MAUI in .NET 11 auf CoreCLR um und entfernt dort den Mono-Schalter für Android; Godot ist noch nicht so weit |
| iOS | NativeAOT (`PublishAot`) | im Quelltext vorgesehen (`iOS.props`); nicht getestet (braucht macOS und Xcode) |
| Web | Mono-Interpreter, statisch in die Web-Vorlage gelinkt (`UseMonoRuntime`, `browser-wasm`) | experimentell, nur 2D im Browser-Test geprüft; braucht den Workload `wasm-tools`. Idee und Grundlage: Upstream-Draft-PR #106125 von Raul Santos. Siehe `CSHARP_WEB.md` |
| Konsolen | nicht vorgesehen | |

## .NET 11

.NET 11 ist seit dem 10. November 2026 draußen (Support 24 Monate), .NET 10 bleibt die LTS-Version bis November 2028. C# 15 (Union-Typen) braucht .NET 11. Empfehlung: Standard bleibt `net10.0`; `net11.0` nicht als Standard setzen, solange Android/iOS bei Godot noch auf der alten Laufzeit-Anbindung sind. Der Android-Export ohne Gradle verlangt genau `net10.0`.

## Testrezept (Cloud, ohne Grafikkarte)

Mit dem .NET SDK 10.0.100 (von `builds.dotnet.microsoft.com`) und einem Mono-Build des Editors mit wenigen Modulen:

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

Wichtig: `module_tilemap_enabled=yes` ist nötig, sonst bricht `GodotSharp` ab (`Compat.cs` nutzt `TileMap`). Der Mono-Build oben wurde ohne `scu_build=yes` gemacht. Die doppelten `MAGIC`-Konstanten im gdscript-Modul, die `scu_build=yes` früher brachen, gibt es nicht mehr (`FUNCTION_MAGIC` und `PRECOMPILED_MAGIC` sind getrennte Namen); der Editor-Build mit `scu_build=yes` läuft laut `DIFFERENCES_FROM_GODOT_4_8.md` wieder, ein Mono-Build damit wurde nicht geprüft.

Ergebnis (2026-12-26): `GodotSharp`, Source Generators, `GodotTools` bauen; ein Testprojekt mit `net10.0` läuft headless auf `.NET 10.0.0` mit
- `field`-Schlüsselwort in einer `[Export]`-Eigenschaft,
- partieller Eigenschaft mit `[Export]`,
- Erweiterungsmitgliedern (`extension(int[] src) { … }`),
- null-bedingter Zuweisung (`h?.Value = 7`),
- `[Signal]`, `Callable.From`, Godot-Typen.

Ein altes Projekt (`Godot.NET.Sdk/4.5.0`, `net8.0`, zusätzlich `net9.0` nur für Android) wird beim Öffnen auf `Godot.NET.Sdk/<aktuell>` und `net10.0` umgeschrieben, baut und läuft. Der Linux-Export (Release-Template, `.sln` vorhanden) liefert Spiel plus `data_<Projekt>_linuxbsd_x86_64/` mit `libcoreclr.so`, `libhostfxr.so`, `libclrjit.so`; das Spiel läuft mit `DOTNET_ROOT` auf einen nicht vorhandenen Pfad.

Nicht geprüft (braucht Oberfläche oder andere Systeme): Neuladen der Skripte im laufenden Editor (Code im Editor wird über eine entladbare `AssemblyLoadContext` neu geladen, wie bei Unity 7), Debugger in Rider/VS Code, Export für Windows/macOS/Android/iOS.

## Unity

Unity stellt seine Skript-Laufzeit auf CoreCLR um: in Unity 6.7 als Vorschau (nur Windows, macOS, Linux), in Unity 7 ist es kein Experiment mehr, der Editor läuft dann selbst auf CoreCLR. Für importierte Unity-Skripte heißt das: moderne .NET-APIs und neuere C#-Versionen sind als Quelle zu erwarten, der Fork kann sie mit .NET 10 und C# 14 übersetzen. Der Import selbst gehört in den Unity-Import-Thread.
