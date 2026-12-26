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
| DLSS upscaling, Ray Reconstruction (NGX) | planned | planned (NVIDIA driver, Vulkan) |
| DLSS Frame Generation | Streamline only | not available |
| FSR 4 | planned, untested (no AMD card for tests) | not offered by AMD |
| Intel XeSS Super Resolution | `packages/intel-xess`, never run (no Windows machine) | not offered by Intel |

## Order of work

1. Interface in the engine (this change).
2. NVIDIA package, upscaling through NGX (Linux first, can be tested on the RTX cards).
3. Ray Reconstruction.
4. FSR 4 package, then frame generation.
