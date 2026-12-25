# Ray tracing and path tracing (Godot-Noa)

Godot-Noa integrates NVIDIA's path tracer from
[NVIDIA-RTX/godot](https://github.com/NVIDIA-RTX/godot) (branch `nvidia-pt-dlss`, MIT)
on top of the current Godot master. Status: **work in progress**, built on Linux,
not yet verified on a GPU.

## Three levels of "off"

| Level | How | Effect |
|---|---|---|
| Build | `scons raytracing=no` | The path tracer renderer, its shaders and tests are not compiled. The plain Forward+ renderer is used. |
| Export | Project setting `rendering/raytracing/enabled` is false | Build profile detection (`--detect-build-profile`) marks the `raytracing` option unused, so slim export templates leave it out. |
| Runtime | `RenderingServer.set_raytracing_mode(...)` | Player switch, only active when the developer enabled the project setting and the GPU supports ray tracing pipelines. |

`raytracing=yes` is the default for engine builds. The project setting defaults to **false**.

## Project settings

- `rendering/raytracing/enabled` (default false): developer master switch.
- `rendering/raytracing/allow_player_switch` (default true): hint for game UIs, query it with `RenderingServer.is_raytracing_player_switch_allowed()`.
- `rendering/raytracing/default_mode` (Off, Ray Tracing, Path Tracing; default Path Tracing).
- Per scene: `Environment.pathtracing_enabled` and per viewport `use_pathtracing` still apply (NVIDIA's own switches).

## Player switch API

```gdscript
if RenderingServer.is_raytracing_available():
    RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_RAYTRACED)  # or _PATHTRACED / _OFF
```

- `RAYTRACING_MODE_OFF`: plain rasterization.
- `RAYTRACING_MODE_RAYTRACED`: fast mode, one sample per pixel and at most one bounce.
- `RAYTRACING_MODE_PATHTRACED`: uses the sample and bounce counts of the `Environment`.

Note: NVIDIA's code has no separate hybrid raster-plus-ray-tracing renderer. The
"Ray Tracing" mode is the path tracer with cheap settings. A real hybrid mode would be new work.

## AMD and Intel GPUs

The path tracer uses Vulkan KHR ray tracing pipelines and works on any GPU that exposes them.
The only NVIDIA-specific part is the denoiser (DLSS Ray Reconstruction). On other GPUs it is
unavailable, so the image is noisier. NVIDIA announced a vendor-neutral denoiser without a date.

## DLSS / Streamline runtime files

Streamline support (`use_streamline`, default on) is only active on Windows. The Streamline
headers are in `thirdparty/streamline` (MIT). The runtime DLLs (`sl.interposer.dll`, DLSS models)
are **not** in this repository: they come from NVIDIA under NVIDIA's license. Download the SDK
from NVIDIA and run:

```
python tools/godot-noa/fetch_streamline_runtime.py --zip Streamline-SDK.zip --dest bin
```

Without the DLLs the engine runs normally, DLSS is simply unavailable.
