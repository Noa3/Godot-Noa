# Upscaler packages (DLSS, FSR 4, ...)

Vendor upscalers come as optional packages. The engine contains only a small interface; no NVIDIA or AMD
code or binary is in the repository, in the editor or in an exported game unless the developer installs a package.

## What is built in, what is a package

| Built into the engine | Package |
| --- | --- |
| Ray tracing, path tracing, our own denoiser | NVIDIA: DLSS upscaling, Ray Reconstruction, Frame Generation |
| FSR 1, FSR 2.2, FSR 3.1 (in progress), MetalFX | AMD: FSR 4 upscaling, FSR 4 Frame Generation |

## The interface

* `UpscalerPlugin` (class, `servers/rendering/upscaler_plugin.h`): a package implements it as a GDExtension.
  Virtual methods: `_get_name`, `_get_features`, `_initialize`, `_get_render_size`, `_create_context`,
  `_destroy_context`, `_evaluate`, `_is_ready`, `_get_vulkan_instance_extensions`, `_get_vulkan_device_extensions`, `_get_vulkan_device_features`,
  `_get_license_notice`, `_get_license_url`. See `doc/classes/UpscalerPlugin.xml`.
* `UpscalerRegistry` (singleton): packages register while their extension initializes at the `SERVERS` level.
  That is before the Vulkan instance and device exist, so a package can ask for the extra Vulkan extensions its
  vendor library needs (NVIDIA's NGX needs some). The game asks `get_available_plugin_names()` and shows only what
  runs on the player's GPU.
* New scaling mode `Viewport.SCALING_3D_MODE_PLUGIN` (8). The plugin comes from `UpscalerRegistry.set_active_plugin()`
  or the project setting `rendering/scaling_3d/plugin`. No package, or a package that does not run on this GPU:
  FSR 2 is used instead (with a warning).
* The renderer runs the upscaler inside the render graph (`driver_callback_add`), hands the plugin the native command
  buffer and the native image handles in a `Dictionary`, and runs the engine's motion vector decode pass first.
  Code: `servers/rendering/renderer_rd/effects/upscaler_plugin_effect.cpp`, branch `SCALE_3D_PLUGIN` in
  `RenderForwardClustered::_render_3d_upscaling`.

Packages can also ask for Vulkan device features by name (`_get_vulkan_device_features`): `mutable_descriptor_type`
(needed by Intel XeSS) and `shader_integer_dot_product`. The Vulkan driver enables the extension and the feature if the GPU
supports it and reports what it enabled as `enabled_features` in the device info that `_initialize` receives.
The device info also lists the Vulkan extensions the engine enabled (`enabled_instance_extensions`, `enabled_device_extensions`).

For debugging a package, `rendering/scaling_3d/debug/dump_plugin_inputs` takes a number: whenever it changes to a new value
(at run time, from a script), the inputs of the upscaler of the next frame (colour, depth, motion vectors and the guide buffers)
are written as pictures to `rendering/scaling_3d/debug/dump_plugin_inputs_path` and their value ranges are printed
(`UPSCALER DUMP ...`). Textures without the copy-from usage cannot be read back and are reported as such. The frame after a dump, the output of the plugin is written out too (`<id>_output.png`, values shown as they are): before the plugin ran,
the engine filled the output with a known colour, so the log line `UPSCALER DUMP <id> output verdict` says whether the plugin wrote
nothing (UNCHANGED), wrote zeros (BLACK), wrote values that are not numbers, or wrote a picture. The camera data of the frame
also has `view_to_clip` and `world_to_view` ([Projection]) for plugins that need the matrices the GPU uses. The dump exists only in editor and debug builds; it is compiled out of release export templates.

Only Forward+ supports upscaler packages.

## Licences

* NVIDIA's DLSS/NGX SDK is under the [NVIDIA RTX SDKs License](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt).
  It allows redistribution only as part of an application, requires the NVIDIA logo on the splash screen, in the about
  box and in the credits, a notice to NVIDIA before a commercial release, and terms at least as protective as NVIDIA's.
  Therefore the repository holds none of it. The NVIDIA package downloads the SDK from NVIDIA, and the developer accepts
  NVIDIA's licence there. The package shows these obligations before an export (`_get_license_notice`).
* Intel's XeSS SDK headers are MIT; `libxess.dll` is under the [Intel Simplified Software License](https://github.com/intel/xess/blob/main/LICENSE.txt),
  which allows redistributing the unmodified binary with Intel's copyright notice and licence text. The package still downloads the SDK from
  Intel (build.py, flag `--accept-intel-license`) and ships Intel's licence text next to the dll.
* AMD's FSR 4 upscaler is published only as prebuilt, signed DLLs. Check their licence in the SDK before shipping.

## Platforms

| | Windows | Linux |
| --- | --- | --- |
| DLSS upscaling (NGX) | planned | `packages/nvidia-dlss`, built on your machine (NVIDIA driver, Vulkan) |
| DLSS Ray Reconstruction (NGX) | experimental, off by default | in `packages/nvidia-dlss`; on an RTX 5090 DLSS writes zeros in every variant tried, see the package README |
| DLSS Frame Generation | Streamline only | not available |
| FSR 4 | planned, untested (no AMD card for tests) | not offered by AMD |
| Intel XeSS Super Resolution | `packages/intel-xess`, never run (no Windows machine) | not offered by Intel |

## The NVIDIA package

`packages/nvidia-dlss` holds the source of the DLSS package (a GDExtension with godot-cpp). It does not contain NVIDIA's SDK:
`build.py` downloads it from NVIDIA after you accept NVIDIA's licence, and builds on your machine. See its README.

## Later: a stage after upscaling (DLSS 5 neural rendering)

NVIDIA announced a neural rendering stage for DLSS 5 (RTX 50 only): one finished frame in, one frame out, with colour,
motion vectors and optional masks. There is no public SDK yet (as of 2026-12-26), so nothing of it is built. When NVIDIA
releases it, the interface can take it without breaking existing packages:

* a new `Feature` bit, for example `FEATURE_POST_UPSCALE`, and one new virtual (for example `_post_process(context, params)`)
  that runs after the upscaler on the target-sized image: same input and output size, optional mask, strength settings;
* the renderer would call it from the same render-graph callback mechanism, with its own context and the target-sized textures;
* packages that do not know the new bit and virtual keep working, because virtual methods are optional and `_get_features`
  is a bit field.

No unofficial re-implementation is planned.

## Order of work

1. Interface in the engine (this change).
2. NVIDIA package, upscaling through NGX (Linux first, can be tested on the RTX cards).
3. Ray Reconstruction.
4. FSR 4 package, then frame generation.
