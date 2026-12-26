# Slim exports: leave unused engine parts out

Godot already supports compiling templates without unused classes and features (build profiles).
Godot-Noa adds the missing automation.

## Usage

    python3 tools/godot-noa/build_slim_template.py \
        --editor bin/godot.linuxbsd.editor.x86_64 --project /path/to/MyGame --platform linuxbsd

This (1) scans the project headless (`--detect-build-profile <file>`, same as "Project > Tools > Engine
Compilation Configuration > Detect from Project"), (2) compiles an export template using that profile
with `optimize=size`, (3) prints the template path. Set it as "Custom Template" (release/debug) in the
export preset, then export as usual.

Extra SCons arguments can be appended, e.g. `lto=full production=yes`.

## What gets left out

Everything the build profile can disable: unused Node/Resource classes, 2D/3D, navigation, physics
backends, XR, renderers/graphics APIs, text servers, optional font features, ... A feature is kept when a
scene/resource uses it, or a project setting requires it. Classes used only from scripts by name can be
added in the "Force Detect Classes" field of the build profile dialog; the headless scan reuses the
profile last opened in the editor for that.

## Adding a new optional feature (e.g. ray tracing)

Add a SCons option (default on), then a `BUILD_OPTION_*` entry in `editor/settings/editor_build_profile.cpp`
(identifier = SCons option name) and register the project setting that turns it on in `build_option_settings`.
It is then dropped automatically when the project does not enable it.

## Export option (Windows and Linux presets)

Tick "Godot Noa > Slim Template" in the export preset. On export the editor scans the project, builds
the slim template with SCons (first time: 10 to 40 minutes, the editor is blocked meanwhile) and caches it
by profile/platform/arch/version in the editor cache folder. A manually set Custom Template wins.

Needs on the developer machine: the Godot-Noa source (same version as the editor; set editor setting
"Export > Godot Noa > Engine Source Path" or env `GODOT_NOA_SOURCE`), Python with SCons, and a C++ toolchain
(MSVC Build Tools on Windows, g++/clang++ on Linux). Missing parts are reported in the export dialog.

## Checking new modules and features (everyone adding code, please run this)

    python3 tools/godot-noa/check_slim_build.py --editor bin/godot.linuxbsd.editor.x86_64

Builds a template from the profile of an empty project (everything optional disabled) and lists compile
and link errors. If you add a module or feature, it must be switchable (SCons option or
`module_<name>_enabled`, with `#ifdef` guards at every use outside the module) so that this check passes.
Typical failure: core/scene/editor code that references a disabled module's classes without a guard.

Developers can also switch whole areas off (2D only, 3D without physics, without navigation, ...). A guard
that is missing there only shows up in that combination, so before a release run

    python3 tools/godot-noa/check_slim_build.py --editor bin/godot.linuxbsd.editor.x86_64 --combo all

(or `--combo 3d-no-physics --combo no-navigation`, see `--help`). Every combination is a full build.

## Modules that switch themselves off

A Godot-Noa module can opt in by adding `can_disable_if_unused()` (returns `True`) to its `config.py`. The project scan writes all classes it found into the build profile (`used_classes`, including `RefCounted` and `Object` classes, because the GDScript scan finds class names), and SCons leaves out an opt-in module when none of the classes in its `get_doc_classes()` is in that list. The developer does not have to think of it.

What the scan cannot see, so these keep modules in:

- **C# code:** a project with `.cs` or `.csproj` files is marked `scan_complete: false` and keeps all opt-in modules.
- **Classes created from strings, loaded `.pck` files, GDExtensions that load other classes:** list the module in `keep_modules` of the profile. Ways to set it: the field "Modules to Keep" in the build profile dialog, the export option `godot_noa/keep_modules` (comma separated module names, like `sqlite3,json_module`), or `--keep-modules` of `build_slim_template.py`.
- A profile without `used_classes` (made by an older version) falls back to the old rule: a module goes only when all its classes are disabled in the profile, so almost never. Make a new profile.

Modules that also provide project settings, importers or other things without a class must not opt in.

The modules `post_process` and `particle_effects` opt in. (The opt-in itself is only the `can_disable_if_unused()` line; a build with a profile that lists none of their classes was not run for these two.)

Checked with an editor build and four small projects (empty, GDScript using `SQLite`, a scene with `AtmosphereSkyMaterial`, a project with a `.cs` file): the empty project leaves out `sqlite3`, `json_module` and `dragonbones`, the `SQLite` project keeps `sqlite3`, the scene project keeps `atmosphere`, the C# project keeps everything, and `keep_modules` keeps what it names.

## Measured results (Noa's PC, Linux/Vulkan, 16 jobs)

- 2D project: slim release template 37.3 MB vs 56.1 MB for the normal one (about 33 % smaller); export runs, game starts.
- 3D project (Forward+, RigidBody3D): slim template 38.7 MB; game starts on an RTX 5090 and draws frames.
- Template build: about 1:35 min with 16 jobs.
- Not yet tested: the "Slim Template" option in the export dialog with the source path set in the GUI, and the Cancel button.
