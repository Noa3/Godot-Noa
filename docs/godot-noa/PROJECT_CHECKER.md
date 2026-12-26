# Project Checker

Looks through the whole project for things that cost size or speed, or that are broken, and explains each one in plain
words. It is the Godot-Noa counterpart of what other engines call a project auditor.

- **Editor**: Project → Tools → Project Checker…, then "Run Checks".
- **Command line** (for build scripts):
  `godot --headless --editor --path <project> --check-project`
  - `--check-project-report=<file.json>` also writes the findings as JSON.
  - `--check-project-fail-on=error|warning|info|none` sets which findings make the exit code 1 (default `error`).
  - The editor has to start (`--editor`), because the checks use the imported project. Run it after the project was
    imported once (`godot --headless --import`) so that global script classes are known.

Nothing is changed unless you press a fix button. A fix is always one import setting of one file (the `.import` file,
never your source image), it can be undone with "Undo Last Fix", and the file is reimported afterwards.

The checker is editor-only: the module only compiles sources into editor builds, so it is never part of a game or an
export template.

## What it checks

| Check | Level | What it finds | Fix |
|---|---|---|---|
| `texture_too_large` | Warning | A side longer than the limit (default 4096, project setting `godot_noa/project_checker/max_texture_size`). Shows the memory it takes and what the limit would save. | Only for textures used by a 3D material: limits the imported size. In 2D it would shrink the picture on screen, so no fix. |
| `texture_no_mipmaps` | Warning | A texture used by a 3D material that samples with mipmaps, imported without them. | Turn on mipmaps. |
| `texture_uncompressed` | Warning | A texture ≥ 1024 px used in 3D that is Lossless, Lossy or VRAM Uncompressed. | Import as VRAM Compressed. |
| `audio_wav_large` | Warning | An uncompressed WAV of 2 MiB or more. | None (quality decision). |
| `script_expensive_call` | Warning | `get_node`, `$Path`, `%Name`, `find_child`, `get_nodes_in_group` or `load` inside `_process` / `_physics_process`. | None, the text says what to do (`@onready`, `preload`). |
| `script_untyped_variables` | Info | Two or more `var x = …` without a type in `_process` / `_physics_process`. | None. |
| `missing_reference` | Error | `ext_resource` paths of scenes/resources, `preload("res://…")` / `load("res://…")` with a plain path, the main scene and autoloads that point to a file that does not exist (a moved file that still resolves by its uid is fine). | None. |
| `no_main_scene` | Warning | The project has scenes but no main scene. | None. |
| `renderer_2d_project` | Info | No 3D content found anywhere, but the Forward+ renderer. | None. |
| `duplicate_file` | Info | Files with exactly the same content (≥ 4 KiB, not in `addons/`). | None, because references are by path. |
| `unused_file` | Info | Files that nothing reaches. Uses the same analysis as the export option "Strip Unused Files" (`editor/export/godot_noa_strip_unused.*`), so both agree. | None. |

Findings are sorted errors first. A check that finds more than 200 things shows the first ones and then a count.

## Switching things off

- Whole checks: add the names to the project setting `godot_noa/project_checker/disabled_checks`.
- One finding: press "Ignore" (stored in `godot_noa/project_checker/ignored_findings` as `check|path`).

## What the checks do not know

- 3D use is found from scene/resource files, scripts that name a `…3D` class, and 3D model files. Binary scenes
  (`.scn`, `.res`) are not read, so a project that has them is never called 2D-only.
- A texture counts as "used in 3D" only when a `StandardMaterial3D` / `ORMMaterial3D` resource that is a text file
  names it. Textures that only appear inside imported models or in custom shaders are not seen.
- "Unused" is a guess when scripts build file names while running. The text of the finding says so then.

## Source

`modules/project_checker/editor/`: `project_checker.*` (framework, fixes, reports), `project_checker_assets.cpp`
(textures, audio, duplicates), `project_checker_scripts.cpp`, `project_checker_project.cpp` (references, settings,
unused files), `project_checker_dialog.*` (window, menu entry, command line). Tests: `modules/project_checker/tests/`.

New check: add a function to `ProjectChecker`, call it in `run()`, add its id to `CHECKS` and `report()` its findings with
a plain-words explanation. Use `TTR()` for every text. Keep false alarms low: a check that can be wrong says so.
