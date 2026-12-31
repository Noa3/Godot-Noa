# Project Checker

Looks through the whole project for things that cost size or speed, or that are broken, and explains each one in plain
words. It is the GodotN counterpart of what other engines call a project auditor.

- **Editor**: Project → Tools → Project Checker…, then "Run Checks".
- **Command line** (for build scripts):
  `godot --headless --editor --path <project> --check-project`
  - `--check-project-report=<file.json>` (or `--check-project-report <file.json>`) also writes the findings as JSON. A missing value is reported as an error.
  - `--check-project-fail-on=error|warning|info|none` (the space form works too) sets which findings make the exit code 1 (default `error`).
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
| `audio_long_in_memory` | Info | An MP3 or Ogg track of about a minute or more that is imported In Memory (length read from the file header; for variable-bitrate MP3 without a Xing header it is a rough value). See [AUDIO_STREAMING.md](AUDIO_STREAMING.md). | None (note only; the person chooses Streamed From Disk). |
| `script_expensive_call` | Warning | `get_node`, `$Path`, `%Name`, `find_child`, `get_nodes_in_group` or `load` inside `_process` / `_physics_process`. | None, the text says what to do (`@onready`, `preload`). |
| `script_untyped_variables` | Info | Two or more `var x = …` without a type in `_process` / `_physics_process`. | None. |
| `missing_reference` | Error | `ext_resource` paths of scenes/resources, `preload("res://…")` / `load("res://…")` with a plain path, the main scene and autoloads that point to a file that does not exist (a moved file that still resolves by its uid is fine). | None. |
| `no_main_scene` | Warning | The project has scenes but no main scene. | None. |
| `renderer_2d_project` | Info | No 3D content found anywhere, but the Forward+ renderer. | None. |
| `large_world_origin` | Info / Warning | A text scene places a 3D node more than 8 km (Warning: more than 20 km) from the origin (positions of all parents are added up), the scene has no `FloatingOrigin` node (nor does a scene that instances it), no script names `FloatingOrigin` or `WorldPosition` in its code (a comment or text does not count), and the editor is not a double precision build. Directional lights are ignored. Only when the module `large_world` is in the build. | None. See `LARGE_WORLDS.md`. |
| `class_name_collision` | Warning | A GDScript `class_name`, inner class or script member (`const Timeline = preload(...)`, `var`, `func`, `signal`, `enum`, not indented), a C# `[GlobalClass]` class or an autoload (not in `addons/`) that has the same name as a class GodotN adds to Godot (`Timeline`, `InputManager`, `SaveSystem`, ...). Only classes that exist in this build. Names in comments and strings do not count. The project class wins in scripts (GDScript warning `SHADOWED_FORK_CLASS`), so this is information, not a break. | None; rename it only if something expects the GodotN class. See "Class names that can collide with your own classes" in `DIFFERENCES_FROM_GODOT_4_8.md`. |
| `dx11_compat_missing` | Warning / Info | A Windows export preset has "DirectX 11 Compatibility" on (Compatibility renderer over ANGLE), but the project uses something that renderer lacks: ray/path tracing, texture streaming, post-process volumes, compositor effects, SSAO / SSR / SSIL / SDFGI / volumetric fog in an Environment, VoxelGI, RenderingDevice or `.glsl` compute files. Fork features that were not tested there (BBMesh, material types, BBLight, God Rays, ...) are only an Info. List: `compat-fehlende-funktionen.md` of the graphics API notes. | None. |
| `mobile_leaves_tile` | Info | The Mobile renderer is used (set in the project, or Forward+ with an Android / iOS preset, unless `rendering_method.mobile` says otherwise), and something takes it off its fast one-pass path on tile GPUs: glow, DOF, Canvas background, FXAA/SMAA, 3D scaling, compositor effects or post-process volumes, nodes and shaders that read the depth or screen (`FogZone3D`, `LightBeam3D`, `SmokeCloud3D`, `hint_*_texture`), refraction, proximity fade. A hint only: not measured on a phone. See `RENDERER.md`, on-tile rendering. | None. |
| `duplicate_file` | Info | Files with exactly the same content (≥ 4 KiB, not in `addons/`). | None, because references are by path. |
| `unused_file` | Info | Files that nothing reaches. Uses the same analysis as the export option "Strip Unused Files" (`editor/export/godot_noa_strip_unused.*`), so both agree. | None. |

Findings are sorted errors first. A check that finds more than 200 things shows the first ones and then a count.

## Console readiness (optional)

A second group of checks (ids start with `console_`, category "Console") looks for what typically fails on a game console. It is **off by default**, because most projects are not made for consoles. Switch it on with the "Console readiness" box in the window, the project setting `godot_noa/project_checker/console_checks`, or `--check-project-console` on the command line.

These checks come from what is generally known about consoles and from Godot's own documentation: a controller and no mouse, a game that can be suspended at any time, no shell, no free file system, no loading of library files. They are **not** the requirement list of any manufacturer. Those lists are only given to licensed developers and they decide. A finding is a hint to look, never a verdict. The console simulator (`docs/godot-noa/CONSOLES.md`) lets you try each of these cases on the PC.

| Check id | Severity | What it looks for |
| --- | --- | --- |
| `console_action_without_pad` | Warning | An input action of the project that has events but none from a controller. |
| `console_mouse_input` | Info | A script reads the mouse (position, mouse button events, captured mouse). |
| `console_keyboard_input` | Info | A script reads keys directly (`is_key_pressed`, `InputEventKey`, `KEY_*`). |
| `console_text_input` | Info | A scene has a `LineEdit`, `TextEdit` or `CodeEdit`: the platform's on-screen keyboard is needed. |
| `console_quit_item` | Info | A script calls `quit()` without an `OS.has_feature` / `OS.get_name` guard right before: many platforms do not want a Quit menu item. |
| `console_os_process` | Warning | `OS.execute`, `OS.create_process`, `OS.create_instance`, `OS.shell_open`, `OS.shell_show_in_file_manager`, `OS.kill`. |
| `console_absolute_path` | Warning | A quoted path such as `/home/...` or `C:\...`. |
| `console_write_res` | Warning | `FileAccess.open("res://...", WRITE)`: saves belong into `user://`. |
| `console_gdextension` | Warning | A `.gdextension` file: console platforms usually cannot load library files. |
| `console_csharp` | Info | `.cs`, `.csproj` or `.sln` files: ask the port provider about .NET. When C# is present the "nothing reacts to ..." notes below are skipped, because only GDScript is read. |
| `console_no_suspend_handling` | Info | No script mentions `NOTIFICATION_APPLICATION_PAUSED`, a focus-out notification, `PlatformServices` or `SaveSystem`. |
| `console_no_controller_loss` | Info | No script mentions `joy_connection_changed` or `controller_lost`. |
| `console_no_safe_area` | Info | No script mentions a safe area. |
| `console_online_permission` | Info | A script uses HTTP, WebSocket, ENet, WebRTC, TCP or UDP and nothing calls `check_permission`. |
| `console_window_stretch` | Info | The window stretch mode is off (`disabled`), so the picture does not adapt to a fixed output resolution. |

Not checked on purpose: texture and audio memory budgets (they differ per device; use the existing texture checks and the simulator's memory limit), age ratings, store rules, anything that needs a manufacturer's document.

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
