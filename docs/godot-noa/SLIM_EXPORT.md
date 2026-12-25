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
