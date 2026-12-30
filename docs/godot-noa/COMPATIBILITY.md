# Opening existing Godot projects

Goal: an existing Godot 4.x project opens and runs in GodotN as it does in upstream Godot 4.9. The developer's original is not changed unless explicitly wanted.

## Summary

- GodotN is 4.9-dev (config_version 5). Every project that upstream 4.9 opens also opens in GodotN. The file format (`project.godot`, `.tscn`, `.tres`, `.godot/`) is unchanged.
- Projects from Godot 4.0 to 4.8 go through the same path as upstream (the project manager asks, optional upgrade tool). The compatibility layer for old API calls (`deprecated=yes`) stays on in all GodotN builds.
- Godot 3.x projects: the upstream converter (`--convert-3to4`) is included unchanged. It is best effort and needs manual work afterwards.
- New in this fork: when opening an older project, **"Back Up Project First" is now preselected** (a copy is opened and converted, the original stays untouched), and there is **"Check Compatibility"** (see below) and `--check-project-compat <path>` for the command line.

## What upstream already does (and we do not rebuild)

| Tool | Where | What it does |
|---|---|---|
| Project manager prompt | `editor/project_manager/project_manager.cpp` | detects older `config_version`, older version features (e.g. `4.5`), double precision, C# without a .NET build |
| Backup as a copy | Checkbox "Back Up Project First" | duplicates the project, opens/converts the copy |
| Project Upgrade Tool | Project → Tools → "Upgrade Project Files…" or checkbox in the dialog | reloads and saves all scenes/resources, rebuilds the UID cache, reimports |
| Minor migration | `_minor_project_migrate()` | small 4.x adjustments (e.g. layout after the 4.3 scaling change) |
| 3→4 converter | `editor/project_upgrade/project_converter_3_to_4.cpp`, `--convert-3to4`, `--validate-conversion-3to4` | renames classes, methods, signals, enums, inputs from Godot 3 to 4 |
| Compat settings | `*/compatibility/*` in the project settings | old projects keep old behaviour, new projects get the new |
| GDExtension check | `compatibility_minimum` / `compatibility_maximum`, `misc/scripts/validate_extension_api.sh` | extensions built against older 4.x keep running |

## New: compatibility check (read-only)

`editor/project_manager/project_compat_check.{h,cpp}`. Never changes anything in the project. It reports:

- `config_version` too new / too old / Godot 3.x, last used Godot version, C# without a .NET build, double precision
- a missing main scene and a missing `.godot` folder (the first start then imports everything, which takes a while)
- every `.gdextension`: missing required fields, `compatibility_minimum` newer than this version, `compatibility_maximum` older than this version, no library for this system, library file missing
- classes in `.tscn`/`.tres` that this build does not know (for example because they come from a build without the module). If the project has GDExtensions this is only info, because their classes are not loaded in the project manager.

Also reported (info only): a C# project with a different `Godot.NET.Sdk` version in the `.csproj` in the project folder (the editor changes it on open), texture `.import` files that get the new line `export/lower_resolution` on open, missing export templates for this version if the project has export presets, and the hint not to open a converted project with the older version again. Deprecated API calls (for example `SpinBox.suffix`) are searched by `editor/project_manager/project_deprecation_check.{h,cpp}`: the list comes from the class reference (`deprecated=` in the doc XML, about 450 entries); `.gd` and `.cs` files are searched as text and `.tscn`/`.tres` by node type. It is a hint (info, with file name and line), not a type check. The rules in detail:

- Text in strings and comments never counts (also multi-line `"""` blocks and `/* */`).
- **With a dot** (`box.suffix`, `Gadget.OLD_MODE`): a name is reported if the file also names the declaring class or one derived from it, also through the script's base class. Constants only with their class name in front (GDScript only).
- **Without a dot** (`auto_translate = false`, `NOTIFICATION_MOVED_IN_PARENT`, `set_suffix(...)`, `item_selected.connect(...)`): the name is resolved against the script's base class. The base class is the first unindented `extends` (GDScript) or `class X : Base` (C#), also through a chain of own classes (`class_name` or path, up to 16 levels), until an engine class is reached. A name counts only if this class is derived from the declaring one. Names the script declares itself (`var`, `const`, `func`, `signal`, `enum`, `class`, `for`, function parameters; in C# a type in front) count as its own and are not reported. Inner classes (`class X extends Y:`) are not resolved.
- **Text scenes:** by node type, also through parent classes.

**Limits (not found):** a call on an object whose class the file never names, for example `get_viewport().push_unhandled_input(...)` or `$Foo.bar` without a type (the search does not guess types), a base class that leads through `extends` to a path in another project, and constants in C#. For C# the compiler additionally reports CS0618.

Reported as a warning: C# files that have `using Godot;` and `System.Threading.Tasks` (explicitly or through `ImplicitUsings`) and write `Parallel.` without a namespace. This build has its own class `Godot.Parallel` (module `parallel`), and the compiler then reports CS0104 (ambiguous). Workaround: `global using Parallel = System.Threading.Tasks.Parallel;` in one file, or the full name. The check is in `ProjectCompatCheck::_check_csharp_parallel`.

If a class was renamed in Godot 4 (table of the 3→4 converter), the message carries the new name, e.g. "`AudioStreamRandomPitch` … new name `AudioStreamRandomizer`". Classes without a successor (e.g. `FontData` from early 4.0 pre-releases) get only the "does not exist" message.

In the project manager: choose a project → Open → in the dialog "Check Compatibility" (it appears when the project would have to be converted or upgraded). On the command line (exit code 1 on errors, otherwise 0):

```bash
bin/godot.linuxbsd.editor.x86_64 --headless --check-project-compat /path/to/project
```

## Running the GDExtension API check (`validate_extension_api.sh`) correctly

`misc/scripts/validate_extension_api.sh bin/<editor>` compares the build's API with the reference files from 4.0 to 4.8. The result is meaningful only with a build configured like the upstream CI one:

```bash
scons platform=linuxbsd target=editor dev_mode=yes module_text_server_fb_enabled=yes
```

- **All default modules must be in.** If a module is missing (e.g. through `modules_enabled_by_default=no` or a slim build), the script reports "API was removed: classes/…" for each of its classes. A test build with only 8 modules produced over 2000 lines, plus `Performance.MONITOR_MAX` "60 → 59" because monitors of the missing modules are absent.
- **`TextServerFallback`:** in upstream 4.9-dev `module_text_server_fb` is **off** by default (`modules/text_server_fb/config.py`, `is_enabled()` returns `False`). Upstream CI therefore enables it explicitly in `.github/workflows/linux_builds.yml` with `module_text_server_fb_enabled=yes`. Without this flag "API was removed: classes/TextServerFallback" appears for 4.7 and 4.8. This is not caused by the fork.
- **The fork removes no API:** comparing the upstream state at fork start against `master` shows no removed bindings (`D_METHOD`, `ADD_PROPERTY`, `ADD_SIGNAL`, `BIND_ENUM_CONSTANT`, …) outside the fork's own modules. API changes are additions only (new classes such as `Timeline`, `BBMeshInstance`, `NodeTags`).
- Errors for 4.0 to 4.6 that are not "API was removed" have not been re-checked with a complete build. If lines remain after a run with the flags above, save the output and compare with an upstream build of the same configuration before attributing it to the fork.

## What the fork's changes alter in normal projects

Everything is additive; a normal 4.x project stays unchanged as long as it does not use the new things.

| Area | Touches project data? |
|---|---|
| Unity tools: components, tags, layer matrix, error pause, prefab tools | New classes/editor helpers in `modules/unity_api`. Tags are stored as the group `tag:<name>`, the layer matrix as an additional project setting. Upstream understands the first (groups) and ignores the second (an unknown setting stays in `project.godot`). |
| Timeline, BBMesh | New classes (`Timeline`, `BBMeshInstance`, …). A project without these nodes is untouched. Scenes that contain them are not loaded completely by upstream Godot. |
| Disabling GDExtensions per project | New setting `gdextension/disabled_extensions`. Default: empty, i.e. everything as before. |
| Export key, slim export | Export only; slim templates remove nothing the project needs (detected from the project), `deprecated` stays on. |
| Editor look, layout, inspector | Editor only, no project data. |
| Unity import | Its own path "Import Unity project", does not change Godot projects. |
| Community fixes | Bug fixes in engine code, no format change. |

### Visible change: custom sky shaders with `HALF_RES_COLOR` / `QUARTER_RES_COLOR` (PR 121)

This is the one fork change that can make an existing project look different. A custom sky shader (`shader_type sky`) with `render_mode use_half_res_pass` or `use_quarter_res_pass` that reads `HALF_RES_COLOR` or `QUARTER_RES_COLOR` used to receive the environment's brightness factor (`Environment.background_energy_multiplier`) twice: once when writing the buffer and once when compositing. The buffer's alpha was also divided by the camera's exposure factor. Both are fixed in `sky.glsl` (only the colour is scaled back, alpha stays as written).

Who is affected: only projects that wrote such a sky shader themselves **and** use `background_energy_multiplier` ≠ 1 or camera exposure (auto exposure, physical camera). At energy 1 and without exposure nothing changes. The built-in skies (Procedural, Physical, Panorama, `AtmosphereSkyMaterial` without clouds) do not use the buffers. The fork sky's clouds do use them (see `CLOUDS.md`).

If such a sky looks darker (energy > 1) or brighter (energy < 1) than before after the switch: before, it was scaled wrongly (by energy² instead of energy). If you need the old look, scale the colour from `HALF_RES_COLOR` yourself in the shader with the old factor or adjust the energy accordingly.

## Back and forth (GodotN → upstream)

A project that uses only standard nodes can always be opened with upstream 4.9 again. If it uses fork classes (e.g. `Timeline`, `BBMeshInstance`), upstream lacks them: the nodes are not loaded there. This is intended and does not change the files by itself; anyone who wants to go back should have no fork nodes in the scenes beforehand. `--check-project-compat` does not exist in upstream; in GodotN the check shows only what **this** build does not know.

## Rules for all changes to the fork (so old projects do not break)

1. **New defaults apply to new projects only.** Whoever changes a setting default (graphics, physics, input, …) sets it when creating a new project or in the template, not through `GLOBAL_DEF`. If it changes behaviour for existing projects, it needs a `compatibility/` setting that keeps the old behaviour for old projects.
2. **New data is additive.** New properties and settings have a default value that matches the previous behaviour. Rename nothing that upstream already names that way.
3. **Do not remove or change API.** Extensions built against 4.0–4.8 must keep running: `misc/scripts/validate_extension_api.sh bin/<editor>` checks this against the reference files from `godot-headers` (network needed, no GitHub CI).
4. **`deprecated=yes` in every release build and in slim templates**, otherwise scripts that use old 4.x calls break.
5. **New file formats only if upstream formats are not enough**, and then with a version field.

## Limits

- Godot 3.x → 4.x stays best effort. We do not maintain the rename tables ourselves but take over upstream changes to the converter.
- Godot 2.x and projects from versions **newer** than this build (`config_version` > 5) do not open; the check says so beforehand.
- C# projects need a build with .NET support.
- Binary GDExtensions not built for this platform do not run. The check reports this beforehand.
- Other engines (Unity, RPG Maker) have their own importers and are not part of this file.
