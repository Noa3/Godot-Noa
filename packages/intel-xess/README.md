# Intel XeSS package (Super Resolution) — Windows, untested

XeSS Super Resolution for Godot-Noa, as an optional package. It implements the engine's `UpscalerPlugin` interface
(see `docs/godot-noa/UPSCALER_PACKAGES.md`) on top of Intel's XeSS SDK, using Vulkan.

**This package has never been run.** It compiles against Intel's headers (checked on Linux with a syntax check), but the
Vulkan backend of XeSS is only published as `libxess.dll` for Windows, and there is no Windows machine for tests. Treat it
as a starting point until someone has run it.

Nothing from Intel is in this repository, in the editor or in your game unless you build and install this package.
Existing projects keep their look.

## What you need

* A Godot-Noa editor build with the upscaler interface and the Vulkan feature hook (`UpscalerPlugin._get_vulkan_device_features`).
* Windows 10/11 x64, Vulkan 1.1.
  * Intel Iris Xe or newer, or another vendor's GPU that supports `shaderStorageImageWriteWithoutFormat` and
    `VK_EXT_mutable_descriptor_type` (Intel says XeSS Super Resolution runs on other vendors' GPUs this way; on those it
    uses a slower generic path).
* `git`, `python`, `scons` and Visual Studio's C++ compiler.
* You accept Intel's licence: [Intel Simplified Software License](https://github.com/intel/xess/blob/main/LICENSE.txt)
  (a copy is in `XESS-LICENSE.txt`).

## Build

```sh
python build.py --godot C:\path\to\godot-noa-editor.exe --accept-intel-license --install C:\path\to\your\project
```

Without `--accept-intel-license` the script prints what the licence asks and stops. With it, the script

1. clones godot-cpp (a pinned commit),
2. dumps the API of your editor, so the package matches your engine,
3. downloads Intel's XeSS SDK from Intel's GitHub repository (about 80 MB; headers, `libxess.lib`, `libxess.dll` and the licence are kept in `build/`),
4. compiles the extension with scons,
5. copies the extension, `intel_xess.gdextension`, Intel's unmodified `libxess.dll` and `XESS-LICENSE.txt` to `addons/intel_xess/` of your project.

`build/` and `bin/` are in `.gitignore`.

## Use in a game

1. Install as above and restart the editor (the extension loads at start, before the graphics device exists).
2. Project Settings → Rendering → Scaling 3D → Mode: *Upscaler Package (Temporal)*, and set `rendering/scaling_3d/plugin` to `xess`.
   Set the scale, for example `0.67`. XeSS renders at one of its presets (AA, Ultra Quality Plus/Quality, Quality, Balanced,
   Performance, Ultra Performance); the package picks the closest one.
3. In your game, offer the setting only if `UpscalerRegistry.get_available_plugin_names()` contains `"xess"`. If the GPU or driver
   cannot run XeSS, the package reports itself as not available and the engine uses FSR 2.

Only Forward+ is supported.

## Before you ship (Intel's licence)

`XeSSPlugin._get_license_notice()` returns this text so tools can show it before an export:

* Reproduce Intel's copyright notice and the licence terms with the library (ship `XESS-LICENSE.txt`, for example in your credits).
* Do not use Intel's name to endorse or promote your game without permission.
* Do not modify, decompile or reverse engineer `libxess.dll`.

This is a summary, not legal advice. Read the licence.

## What is checked, what is not

* Syntax check of the source against XeSS SDK headers (as of 2026-12-26) and godot-cpp (4.8 bindings, this engine's API dump), on Linux.
* **Not checked**: building on Windows, linking, everything at run time: whether XeSS starts, whether the features and extensions it asks for
  are enough, the picture, the output image layout, motion vector sign and scale, jitter sign and range, depth convention.
* XeSS Frame Generation and Xe Low Latency are not done.
