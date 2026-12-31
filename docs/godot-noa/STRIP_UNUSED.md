# Strip unused scripts and files from exports

Export preset > Options > `Godot Noa`:

| Option | What it does |
| --- | --- |
| `Strip Unused Scripts` (off) | Leave out `.gd` files that nothing can reach. |
| `Strip Unused Files` (`Off` / `Report Only` / `Leave Out`) | Same for scenes, resources, data files and assets (`.tscn`, `.tres`, `.json`, images, audio, ...). `Report Only` changes nothing and lists what would go. |
| `Strip Unused Files Force` (off) | Leave files out even when the analysis found code whose loads it cannot follow (see below). |
| `Keep Files` | Wildcard patterns (one per line or comma separated) for scripts and files that must stay, e.g. `res://data/mods/*`. |

**Default:** a new export preset starts with `Strip Unused Files` = `Leave Out`. Presets saved before the option
existed (no `strip_unused_files` line in `export_presets.cfg`) stay at `Off`, so nothing changes for existing
projects. `Leave Out` turns into a report only when the analysis finds code with a load it cannot follow (see below),
so the default cannot silently drop files in that case. `Strip Unused Scripts` stays off.

Works for every platform (Android, Web, desktop). Project files are never changed, only the exported output.
Everything left out is listed in the export log (files with their sizes, biggest first). **Recommended
order: set `Report Only`, read the list, add `Keep Files` where needed, then switch to `Leave Out`.**

## How it decides

It starts from what is always needed and follows every reference it can find. Always needed: `project.godot`
(main scene, autoloads, icon, theme, translations, input, ...), everything in `res://addons/`, GDExtensions
(`.gdextension`), `default_bus_layout.tres`, `server.cfg` (read by the server runtime), the content groups file
(`content_groups.tres`, or the file named in the setting `godot_noa/content_packs/groups_file`; its files are only reached by address
when the game runs, so everything it names stays, including the files of Local and Remote packs), files matched by the preset's include filter, and `Keep Files`.

A script or file is **kept** when something kept names it:

- by path (`res://levels/level_1.tscn`, also `preload("...")`, `extends "..."`, `ext_resource` in scenes) or `uid://...`
- by global class name (`class_name Enemy`), for scripts
- by a relative path or file name in a string (`"data/enemies.json"`, `"enemy_a.json"`)
- by the start of a name or path, also when only a literal piece is visible: `"res://levels/level_%d.tscn"`,
  `"res://levels/"`, `"data/fragment_" + str(n) + ".json"`. A folder name keeps everything below it. A string of
  4 or more characters that begins a file name keeps that file (this fuzzy rule keeps more than strictly needed
  on purpose, for example a JSON key `"unused"` keeps `unused_class.gd`).
- by the import settings of another kept file (an imported scene can name scripts and materials)
- by what the engine itself reports as a dependency of a kept file (see below)

Things that only use each other, with nothing kept pointing at them, are left out.

## How files are read for references

Whatever the format, every kept file is read for what it refers to:

- **Text files** (`.gd`, `.tscn`, `.tres`, `.json`, `.cfg`, `.gltf`, `.obj`, `.mtl`, ...) are read as text.
- **Anything the resource loader knows**, binary or text (`.scn`, `.res`, `.material`, lightmap bakes, imported
  models and images, ...): the loader is asked for the dependencies of the file, the way the editor does it for
  "View Owners". This finds scripts, textures and sub-resources that exist only inside a binary file.
  The import settings (`.import`) are read too. glTF files are read as text as well, so the external textures
  named in `"uri"` stay.
- **A file in a format nobody knows** (for example a `.bin` that you add through the include filter): the
  readable strings inside it are checked for paths. The log lists these files as an info message.
- **A kept file that cannot be analyzed** (unreadable, or larger than 64 MB as text or unknown data): what it
  refers to is unknown. Nothing is then left out (a report only, with a warning naming the files), unless
  `Strip Unused Files Force` is ticked.

## Loads that cannot be followed (not silent)

`load(some_variable)` or `ResourceLoader.load_threaded_request(var)` in a kept script, or code that names the bare
`res://`, can load anything. Then:

- Scripts: a script with such a load keeps every script **and file** in its own folder tree, and the log warns.
- Files: leaving files out is then a guess, so `Leave Out` is **downgraded to a report** and the log says so
  ("Files are only reported, not left out ..."). Review the list, add what is needed to `Keep Files`, or tick
  `Strip Unused Files Force`.
- The load of a path built from user data, a server or a save file cannot be seen at all. List such files in
  `Keep Files`.

C# files (`.cs`, .NET editor) are read as text like `.gd` files: every `"res://..."` string literal in them (also
`@"..."` and `$"..."`) keeps its target, and every C# file is read, because a C# class that only other C# code uses
is named by no scene. `GD.Load(x)` / `ResourceLoader.Load(x)` with a computed path is treated like `load(x)` in
GDScript (see above). Paths that are not written with `res://` (relative paths, names put together at run time) are not
followed, in C# as in GDScript: list them in `Keep Files`.

Not covered: dead code inside kept scripts.

## What to expect

Script source is a small part of an export. The gain is in unused scenes, textures, audio and models that were
left in the project. **On a tidy project the gain is tiny**: four public demos had only 1 to 3 unused files each,
mostly the README. This helps projects with many leftovers (old experiments, asset packs of which only a few
pieces are used). It is measured per project: use `Report Only` and `tools/godot-noa/measure_export_size.py`
before and after.

## How it is checked

    python3 tools/godot-noa/test_strip_unused.py --editor bin/godot.linuxbsd.editor.x86_64

Makes the files that cannot be kept as text in the repository (images, a glTF and an OBJ model with external
textures, a binary scene and material, a file in an unknown format; `tests/make_fixtures.gd`), then exports a test
project (`tools/godot-noa/tests/strip_unused_project`) six times with the headless editor (scripts
and files left out; binary-token scripts; scripts only; Leave Out without Force; Report Only; everything off) and
compares the `.pck` with what must stay or go. Needs no export templates.

Internals: `editor/export/godot_noa_strip_unused.{h,cpp}`. The plugin's name starts with `AA_` on purpose: export
plugins run sorted by name and this one must run before the `GDScript` plugin, which converts and saves a script
right away.

## Newer systems (checked by `tools/godot-noa/test_strip_unused_systems.py`)

With `Leave Out` and no `Force`, these stay in the export: files of content groups (also in the extra packs), streamed
textures (`.stex`), texture graph recipes with the pictures they name and their baked folders, world cells named by a
template such as `res://world/cell_{x}_{y}_{z}.tscn`, files named in `server.cfg`, and the `server_only` folders in a
dedicated server export (a player export leaves them out, as before). Files that no file names are left out.
Not covered by the test: imported Unity scenes (they are scenes like any other once imported) and the terrain system
(not in this branch).

## Paths kept in a variable

`load(path)` with a variable (`load(items[i].path)`, `load(background_path)`) does not stop "Leave Out" any more, as long as
the variable is not a parameter of the function around it and no script lists folders (`DirAccess`, `list_dir_begin`,
`HTTPRequest`, ...). The value of such a variable is written somewhere as text (in a script, a scene, a resource), and all
text paths are followed anyway; the export log lists these scripts as information. A parameter (`func load_plugin(name):
return load(name)`), a call, a concatenation or code that lists folders still counts as "computed", as before: then the
export only reports (unless Force is on) and the folder of the loader is kept.

Found with the `material_testers` demo, whose `tester.gd` loads `backgrounds[index].path`.
