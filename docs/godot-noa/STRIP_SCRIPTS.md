# Strip unused scripts from exports

Export preset > Options > `Godot Noa > Strip Unused Scripts` (default off), plus `Godot Noa > Keep Scripts`.
Works for every platform (Android, Web, desktop). The project files are never changed, only the exported
output. Every left-out script is listed in the export log.

## What it does

All GDScript files (`.gd`) that nothing in the project can reach are not put into the exported `.pck`.
Typical finds: old experiments, scripts that were replaced, helper scripts that only call each other.

A script is **kept** when it is named by something that is exported or by a kept script:

- by path (`res://scripts/enemy.gd`, also `preload("...")` and `extends "..."`) or `uid://...`, from a scene,
  a resource, `project.godot` (main scene, autoloads), an import file, or another kept script
- by its global class name (`class_name Enemy`) anywhere a kept file uses that name
- by its file name (`enemy.gd`) in a relative path
- by the start of a path that is finished while the game runs: `"res://levels/level_%d.gd"`,
  `"res://levels/" + name`, or a folder name. Everything below that start is kept.
- by `Keep Scripts`: wildcard patterns, one per line or comma separated, e.g. `res://addons/mods/*`

Scripts that only use each other (A uses B, B uses A, nothing else uses them) are left out.

## Scripts loaded dynamically must not go missing

Static analysis cannot know the target of `load(some_variable)`. So:

- A kept script that calls `load(...)` or `ResourceLoader.load_threaded_request(...)` with something other than a
  plain string keeps **every script in its own folder tree** (and the export log shows a warning that names it).
- If such a script sits directly in `res://`, nothing extra can be kept (it would be everything). The export
  log warns, and the scripts it loads must be listed in `Keep Scripts`.
- Scripts that name the bare `res://` (for example to scan the project) get a warning as well.
- Nothing is left out silently: the log starts with "Left out N of M scripts" and lists the first 40.

Not covered: C# scripts, and code that builds a path from user data or the network. If you load scripts like
that, list them in `Keep Scripts`.

## How files are read for references

Text files (scenes, resources, JSON, shaders, glTF, ...) are read. For everything the resource loader knows,
whatever the extension or format (binary scenes and resources, imported glTF/OBJ, material or lightmap files),
the loader's dependency list is read too, and the import settings. A file with no known format is scanned for
readable strings (a script path stored plainly in it is found). If a file is too large or cannot be read, nothing
is left out and the export log says why.

## What it does not do (measured expectation)

Script source is a small part of an export. With the default `Compressed binary tokens` script mode a typical
game's scripts are well under 1 MB. This option removes dead files and, for large projects with leftovers, some
load work. The big parts of an Android or Web build are the engine (see `SLIM_EXPORT.md`) and the game's textures
and audio. Dead functions inside kept scripts are not removed.

## How it is checked

    python3 tools/godot-noa/test_strip_scripts.py --editor bin/godot.linuxbsd.editor.x86_64

Exports a test project (tools/godot-noa/tests/strip_scripts_project) three times with the headless editor
(scripts as text, as binary tokens, option off) and compares what is in the `.pck` with what must stay or go.
Needs no export templates. It passed on the Godot-Noa Linux editor build of this branch.

Internals: `editor/export/godot_noa_script_strip.{h,cpp}`. The plugin's name starts with `AA_` on purpose:
export plugins run sorted by name and this one must run before the `GDScript` plugin, which converts and saves
a script right away.
