# Extra small exports

Goal: a finished game that is as small as it can sensibly be, at the price of export time (and, where noted, a
first start). Nothing here changes the developer's project, only the exported copy. Every step that loses quality is
visible in the export log and has its own limit option.

## Size Profile (export preset option)

`godot_noa/size_profile` has three values. It does not add a new compressor: it fixes the values of options that
already exist, through the preset's value overrides (the same mechanism export plugins use to hide options). An
option the profile sets is hidden in the export dialog and reads as the profile's value. Set the profile to
**Custom** to see and edit every option again. The export log lists what the profile set.

| Option set by the profile | Small | Extra Small |
| --- | --- | --- |
| `godot_noa/strip_unused_files` (Leave Out) | yes | yes |
| `godot_noa/compress_files`, level | on, Strong | on, **Maximum** |
| `godot_noa/compress_files_texture_transform` (build with the module) | on | on |
| `godot_noa/convert_grey_textures` (bit-identical) | on | on |
| `dotnet/size_mode` (C#, desktop) | Trimmed | Trimmed |
| `godot_noa/compress_download` (Web) | on | on |
| `godot_noa/vram_compress` (lossy inside a measured error limit) | - | on |
| `dotnet/include_debug_symbols` (C#: no `.pdb`, no `.dbg`; exception traces lose line numbers) | - | off |
| `godot_noa/slim_template` (Windows/Linux, only when the engine source and a compiler are set up) | - | on |

Small changes nothing you can see or hear. Extra Small adds a lossy step that is measured per texture
(`vram_compress`, see `VRAM_COMPRESS.md`; its error limits stay visible and editable) and the slim template.
**Not set by any profile:** Lower Texture Resolution (`godot_noa/texture_scale`). It loses detail on purpose, so the
developer decides it; the export log reminds of it.

## C# size mode (`dotnet/size_mode`, Windows, Linux, macOS)

A C# game normally ships the whole self-contained .NET runtime. Measured with the editor export on a small 2D C#
project (Linux x86_64, release export, .NET 10, a script using LINQ, System.Text.Json, Regex, Tasks and signals; the
game starts and prints the same output in all three):

| | .NET part of the export | tar + xz |
| --- | --- | --- |
| Standard (all of the runtime, 192 files) | 88.2 MB | 26.2 MB |
| **Trimmed** (ILLink, 37 files) | 23.9 MB | 6.5 MB |
| **Native AOT** (one `<project>.so`, no debug symbols) | 18.9 MB | 5.0 MB |

For comparison the same project in GDScript has no .NET part at all. The engine binary is the same for both.

* **Trimmed** keeps the game assembly and `GodotSharp` whole (`TrimMode=partial`) and trims the framework libraries to
  what is reachable. It also drops files a shipped game never loads: the debugger and dump libraries
  (`libmscordbi`, `libmscordaccore`, `createdump`), the stand-alone garbage collectors (`libclrgc*`, loaded only with
  `DOTNET_GCName`) and the LTTng provider. It needs one property that the trimmer switches off by default
  (`System.Runtime.InteropServices.EnableConsumingManagedCodeFromNativeHosting`); without it `hostfxr` fails with
  `0x80131513` before any game code runs. The game still starts the same way (hostfxr, CoreCLR, JIT).
* **Native AOT (experimental)** compiles the game, `GodotSharp` and the used parts of the framework into one native
  library. No runtime, no JIT, no framework assemblies are shipped. It only works for the operating system and
  architecture of the computer that exports (a Windows export needs Windows), otherwise the export falls back to
  Trimmed and says so. Code that needs a JIT does not work: `System.Reflection.Emit`, loading assemblies at run time
  (mods), compiled expression trees. Reflection-based `System.Text.Json` works (the SDK turns it on, as for the web
  export) as long as the types it reads are reachable from code. The engine finds script classes by reflection, so
  `GodotSharp` has to stay whole (it is a trimmer root, as for iOS). That is why Native AOT is only about 5 MB smaller
  than Trimmed today; a version that keeps only the Godot classes the game uses needs the script lookup to stop using
  reflection first (see "Next").
* Both modes apply to **release** exports only. A debug export keeps the full runtime so that the debugger works.
* **Reflection warnings.** Trimming and Native AOT can break code that finds types or members by name at run time
  (serializers, plugin loading, `Type.GetType`, `Activator`). The export lists the places in the game code that the
  compiler flagged (`IL2026`, `IL3050`, with file and line) as one "Export .NET Project" warning, or says that none
  were found and that the game still has to be tested. The game's own assembly is never trimmed; add
  `<TrimmerRootAssembly Include="Name" />` to the `.csproj` for a library that needs to stay whole.
* **Reflection test** (Linux, same project, one script that uses `Activator`, `Type.GetType` on a generic type,
  reflection over the game's own types and `MethodInfo.Invoke`, `Assembly.Load`, `System.Text.Json` with a game
  class and with a `Dictionary<string, int>`, `XmlSerializer`, `Enum.GetValues`, compiled expression trees and
  `ClassDB.Instantiate`):

  | Mode | Result |
  | --- | --- |
  | Standard | all work |
  | Trimmed | all work. The export warned about 3 places (`System.Text.Json`, `XmlSerializer`) that happened to work |
  | Native AOT | all work except `System.Text.Json` with `Dictionary<string, int>` (`NotSupportedException`); the export warned about 7 places, including that one |

  So the warnings are a list of places to test, not a list of places that fail. With Native AOT a game that
  deserializes generic collections through reflection should use a `JsonSerializerContext` (source generation) or stay
  in Trimmed mode.
* The properties live in the SDK (`modules/mono/editor/Godot.NET.Sdk/.../Desktop.props` and `Desktop.targets`), driven
  by the MSBuild property `GodotExportSizeMode` that the editor passes to `dotnet publish`.

## Where the rest of the size is

Measured on the same Linux x86_64 machine, GodotN `d3391fb397` templates unless noted:

| Part | Size | Notes |
| --- | --- | --- |
| Engine binary, stock release template with C# (`linux_release.x86_64`) | 103.7 MB (xz 29.3 MB) | stripped; 2D and 3D, all renderers, all GodotN modules |
| Engine binary, slim 2D template without C#, `optimize=size`, no LTO | 41.2 MB (xz 12.3 MB) | `build_slim_template.py`, current master; 3D, physics, navigation, XR, ray tracing left out |
| The same slim binary packed with UPX (LZMA) | 12.3 MB | start-up +0.85 s on a loaded 4-core machine; a separate choice, see "Packing the executable" |
| .NET part | see the table above | |
| Pack | depends on the game | demos measured earlier: textures are 86 to 98 % of the pack (`PCK_COMPRESSION.md`), meshes 2 to 36 % |

Other languages, same kind of minimal game (a node that moves): GDScript adds no runtime at all (scripts are text in
the pack); C# adds the .NET part above (88 MB standard, 24 MB trimmed, 19 MB Native AOT); a Rust GDExtension
(`gdext`, `opt-level = "z"`, LTO, `panic = "abort"`, stripped) is one 1.8 MB library per platform. Converting code to
another language before the build would therefore only help for C#, and it changes behaviour, so it is not part of the
profile; for C# the size mode above gets most of it.

The engine is the biggest single part of a small game, so the largest steps are, in this order: a slim template
(about 60 MB), then the .NET trimming for C# games (about 66 MB), then the pack options for asset-heavy games.

## Next (not built yet)

* GodotSharp that keeps only the Godot classes a game uses (Native AOT image of about 8 MB in a first trial, which broke
  the script lookup because `GetField("NativeName")` needs reflection metadata).
* Packing the executable, see below. Not in the Size Profile.
* Identical files stored once in the pack (the directory has explicit offsets, so no loader change).
* Audio re-encoding, with a visible limit like `vram_compress`.
* Prebuilt slim templates in a few sizes, so that the slim template does not need the engine source on the
  developer's computer.

## Packing the executable (separate choice, not in the Size Profile)

An executable packer such as UPX unpacks the whole engine into memory at every start. It shrinks the 41 MB slim engine
to 12 MB, but it is not part of "Small" or "Extra Small" because:

* Virus scanners flag packed Windows programs often.
* A program that is signed must be packed before it is signed, otherwise the signature breaks.
* It is not allowed or not useful on iOS, Android and the web.
* The packed program needs its full unpacked size in memory, and every start pays the unpacking time (about 0.85 s
  on a loaded 4-core machine in our measurement).
* UPX is GPL with an exception for the packed program. It is never shipped inside the editor; if this option is built,
  it calls a `upx` the developer installed themselves.

If it is built, it is its own export option with these notes next to it, off by default, desktop only.
