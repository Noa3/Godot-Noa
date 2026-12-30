# Slim exports: leave unused engine parts out

Godot already supports compiling templates without unused classes and features (build profiles).
GodotN adds the missing automation.

## Usage

    python3 tools/godot-noa/build_slim_template.py \
        --editor bin/godot.linuxbsd.editor.x86_64 --project /path/to/MyGame --platform linuxbsd

This (1) scans the project headless (`--detect-build-profile <file>`, same as "Project > Tools > Engine
Compilation Configuration > Detect from Project"), (2) compiles an export template using that profile
with `optimize=size`, (3) prints the template path. Set it as "Custom Template" (release/debug) in the
export preset, then export as usual.

Extra SCons arguments can be appended, e.g. `lto=full production=yes`. Web templates are built without LTO by default (`lto=auto` means none on the web): measured, thin is larger and full saves nothing after gzip or brotli.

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

Needs on the developer machine: the GodotN source (same version as the editor; set editor setting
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

A GodotN module can opt in by adding `can_disable_if_unused()` (returns `True`) to its `config.py`. The project scan writes all classes it found into the build profile (`used_classes`, including `RefCounted` and `Object` classes, because the GDScript scan finds class names), and SCons leaves out an opt-in module when none of the classes in its `get_doc_classes()` is in that list. The developer does not have to think of it.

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

## Android and Web templates (script only, not yet built or measured)

`build_slim_template.py` also builds slim templates for Android and Web. Same idea, same project scan; the
"Slim Template" checkbox in the export dialog is still Windows/Linux only (the editor option is a follow-up once
this is verified on a real build).

    # Android: needs ANDROID_HOME (SDK + NDK) and Java. Several architectures: --arch arm64,x86_64
    python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
        --project ~/MyGame --platform android --arch arm64
    # Web: needs Emscripten (emsdk) on the PATH. Threads and GDExtension support are off unless asked for.
    python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
        --project ~/MyGame --platform web

Android: the script runs SCons once per architecture and packs the result with Gradle into `bin/android_release.apk`
(`--target template_debug` gives `android_debug.apk`). Set it as Custom Template (release/debug) in the Android
preset (non-Gradle export). With `--android-minify` (SCons `android_minify=yes`) the Java/Kotlin code of that APK is
also shrunk with R8. Only code is shrunk, not resources: the exporter finds the launcher icons and strings in the
APK by their original names. Expect a small gain, the native library is the big part. Test on a device.

Web: the script builds `bin/godot.web.template_release.wasm32.nothreads.zip` (name differs with `--web-threads`
and `--web-extensions`). Set it as Custom Template in the Web preset. Combine with `Godot Noa > Compress Download`
(see `EXPORT_SIZE.md`).

Measure the result with `tools/godot-noa/measure_export_size.py`.

Unknown until someone builds it: whether a minimal profile compiles for Android and Web (platform code such as the
Java class wrapper or the JavaScript bridge may reference classes that a profile disables). Run it and report
errors; `check_slim_build.py` only covers the Linux editor/template build so far.

## Template Size (Web presets)

The Web preset has the option `Godot Noa > Template Size`: **Auto**, **Full** or **Slim**.

- **Full** is the stock template, as before. Presets saved before the option existed are Full.
- **Slim** builds a template for this project during the export, the same way as the desktop option "Slim Template"
  (`GodotNoaSlimTemplate`, same cache folder `godot_noa_slim` in the editor cache, same engine source path setting or
  `GODOT_NOA_SOURCE`). The build takes minutes (about 6 on 4 cores here, with a warm object cache) and shows a progress
  box with a cancel button; it starts because you started the export, and the result is kept for the next export. It needs
  the engine source, Python with SCons, and Emscripten: start the editor from a shell where `emsdk_env.sh` was sourced.
  Without them the export stops and says what is missing.
- **Auto** (default for new presets) uses a slim template if one for the current project and preset is already in the
  cache, and otherwise the stock template with a one-line hint in the export log. It never builds and never downloads.
  Without source or Emscripten it says so in the same way and exports with the stock template.

C# projects always use the stock template (the scan cannot read C#). So do projects that export with WebGPU (experimental): Auto uses the full WebGPU template with a hint, Slim stops with a message, and a slim WebGL template (its manifest says `webgpu: false`) is refused for such a project even as a custom template. The editor builds with `lto=none`, no GDExtension
unless the preset has Extensions Support, and threads as the preset says. It leaves out classes, modules and build options
that the scan finds unused; the extra parts that `build_slim_template.py` drops by reading the project files (jpg, mbedtls,
gltf, tinyexr, advanced GUI) are not dropped by the editor, so a template from the editor is a few percent bigger than one
from the script (measured here: 18.0 MB against 16.1 MB of wasm for the same 2D project, 35.4 MB for the stock template).
Every slim template, from the editor or from the script, has the manifest below, and the export checks it. A cached
template without a manifest is not used.

## Slim web templates carry a manifest, and the export checks it

A slim template is built for one project. If another project, or the same project after a change, uses an engine class
that the template left out, the page fails in the browser, long after the export. Two real cases from the measurements:
a template built from a project without scenes failed with "No loader found for resource .scn" (`PackedScene` missing),
one built from another project with "Identifier JSON not declared".

Every slim web template zip therefore holds `godotn_template.json`, written by `build_slim_template.py` right after the
build: engine version, thread and extension support, the classes the profile disabled, the build options turned off, the
classes of the modules that SCons left out (SCons writes them to `bin/godotn_left_out_modules.json`), and the parts the
tool dropped on its own rules (jpg, mbedtls, gltf, tinyexr, advanced GUI, fallback text server) with the class names that
would keep each of them.

When the editor exports a Web preset it reads the manifest of the template it is going to use (the stock templates have
none and are not checked). It scans the project the way the build did and compares. If something does not fit, the export
stops before any file is written, with the names:

    The slim template "godot.web.template_release.wasm32.nothreads.zip" does not fit this project:
    - Engine classes that the project uses but the template does not have: JSON, PackedScene, ...
    - Engine features that the project needs but the template has turned off: 3D (disable_3d).
    - JPEG decoder (module jpg): art/hero.jpg may need it.
    Export with a full template, or build the slim template again for this project.

What is checked: engine version, Thread Support and Extensions Support against the preset, the classes, the build options,
each dropped part (same rules as `slim_parts_scan.py`, ported to C++; the checks read scripts, scenes, resources and the file
list), a complex script when the template has the fallback text server (translation files are read for characters, not for
language codes), C# code and GDExtensions (a slim template is refused for them). What is not known stays unknown: text,
classes and files the game gets at run time.

## Fallback text server (smaller web and Android templates)

The advanced text server (ICU, HarfBuzz, Graphite, Brotli) is a big part of the engine that a 2D game without right-to-left
or complex scripts does not need. `build_slim_template.py --fallback-text-server` builds the template with the fallback text
server instead (`module_text_server_adv_enabled=no`). It is **never switched on automatically**: without the advanced
server, Arabic, Hebrew, Indic scripts, Thai, Khmer, Myanmar and the like are drawn wrongly (no shaping, wrong direction).
CJK, Latin, Cyrillic and Greek are fine.

Before it builds, `tools/godot-noa/text_server_scan.py` reads the project's text files (translations, scenes, resources,
scripts, `project.godot`) and names every script that needs the advanced server, with the files where its characters or
its language code are found, for example `Arabic: ui/menu.tscn (12 characters), i18n/ar.po (language code 'ar')`. If it
finds any, the build stops; `--force-fallback-text-server` builds anyway. **Text that the game gets at run time (user
input, downloads, other files than the project's) cannot be known**: if it can be in such a script, keep the advanced
server.

Measured in the cloud (web template, `optimize=size lto=none`, no threads, emsdk 6.0.12, the 2D platformer demo, slim
profile): wasm 21.0 MB with the advanced text server, **19.4 MB with the fallback one** (-1.6 MB, -7.6 %); gzip -9
6.5 MB against 5.9 MB. The game starts and draws in Chromium with both. So it is a small gain compared with the slim
profile itself (see below), worth it only for projects that are sure to have no such text.

Web template sizes with identical flags (same machine, `optimize=size lto=none threads=no`): full template wasm 32.3 MB
(zip 9.85 MB); slim 2D 21.0 MB (zip 6.57 MB, -35 %); slim 3D (`truck_town`) 23.8 MB (zip 7.34 MB, -26 %).

See `SLIM_PARTS.md` for what each engine part costs in the web template and which ones are left out automatically.
