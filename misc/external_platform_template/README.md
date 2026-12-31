# External platform template

A skeleton for a platform that lives **outside** this repository, for example a port to a device that needs a licensed
SDK. It contains no SDK, no header, no document and no name of any manufacturer. It builds on a Linux or BSD PC, runs
headless, and says clearly what is not implemented.

Purpose: check the build wiring (`detect.py`, `SCsub`, export plugin, API registration) and give a licensed developer a
starting point whose structure the engine already accepts.

Public information only. Anything that comes from a manufacturer's license (headers, libraries, documents, device
specific names) must not be added to this repository. Keep your port in a private repository.

## Use

1. Copy `externalstub/` to a new folder **outside** the engine checkout and rename it. The folder name is the platform
   name: lower case letters, digits, underscores (`platform=<name>`). Rename `externalstub` inside the files too
   (`register_<name>_exporter`, `register_<name>_exporter_types`, `register_<name>_api`, the include path in `detect.py`).
2. Check it: `python3 tools/godot-noa/link_external_platform.py check <folder>`
3. Link it into `platform/`: `python3 tools/godot-noa/link_external_platform.py add <folder>` (a symbolic link, a
   junction on Windows, or `--copy`). The link is added to `.git/info/exclude`, so it cannot be committed by accident.
4. Build: `scons platform=<name> target=template_debug` (add `target=editor` to get the export dialog entry).
5. `python3 tools/godot-noa/link_external_platform.py remove <name>` removes the link again.

The template itself can be tried without copying: `tools/godot-noa/test_external_platform_template.sh` links
`externalstub`, builds a small template, runs a script on it, and removes the link.

## What is in the folder

| File | What it is | What a port replaces |
| --- | --- | --- |
| `detect.py` | The build system's entry point: `can_build`, `get_opts`, `get_flags`, `configure`, doc classes. | Toolchain, flags, libraries, graphics API flags. |
| `SCsub` | Which sources make the program. | Source list, library type. |
| `platform_config.h` | Included by `core/typedefs.h` on every build. | Defines of the platform. |
| `godot_externalstub.cpp` | `main()`. | Start-up of the platform. |
| `os_externalstub.h/.cpp` | The OS class, built on `OS_Unix`. Every `PORT:` comment marks something to replace. | File system, time, threads, crash handler, audio, controllers, system events. |
| `export/` | Export platform shown in the export dialog; refuses to export with a clear message. | The platform's package format and template names. |
| `api/` | Registers classes that exist only on this platform. | Platform services class, if any. |
| `doc_classes/` | Class reference for the export platform. | |

## What the stub does not do

It has no display server, no rendering driver, no audio output, no controllers, no user accounts, no suspend/resume
and cannot export. It always runs `--headless`. A real port needs, at least, an `OS` subclass, a `DisplayServer`, a
`RenderingDeviceDriver` (or the OpenGL driver) and an export plugin. See `docs/godot-noa/CONSOLES.md`.

## Known wiring pitfalls (found while building this template)

- The engine finds `platform_config.h` only through the include path that `configure()` adds:
  `env.Prepend(CPPPATH=["#platform/<name>"])`. Without it nothing compiles.
- `core/SCsub` lists the platforms that get zstd's x86-64 assembly by name. A platform that is not on that list must
  define `ZSTD_DISABLE_ASM` (the template does), or the link fails.
- Template builds only load a project from the current directory with `disable_path_overrides=no`.
- `OS` has pure virtuals that a platform must implement (`initialize_joypads`, `get_entropy`, ...). The compiler lists them.
- Because the folder is linked, SCons puts object files under the real folder's path (`bin/obj/...`), not under `platform/`.
