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
- `rendering/raytracing/default_mode` (Off, Ray Tracing (preview), Path Tracing; default Path Tracing).
- Per scene: `Environment.pathtracing_enabled` and per viewport `use_pathtracing` still apply (NVIDIA's own switches).

## Player switch API

```gdscript
if RenderingServer.is_raytracing_available():
    RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_RAYTRACED)  # or _PATHTRACED / _OFF
```

- `RAYTRACING_MODE_OFF`: plain rasterization.
- `RAYTRACING_MODE_RAYTRACED` (**preview**): the path tracer with one sample per pixel and at most one bounce. This is not a real hybrid renderer, see stage 4 below.
- `RAYTRACING_MODE_PATHTRACED`: uses the sample and bounce counts of the `Environment`.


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

## Stage 4 (planned): hybrid ray tracing for weaker GPUs

Goal: the normal rasterizer plus ray-traced shadows, reflections and optionally ambient occlusion,
vendor-neutral on `VK_KHR_ray_query` so it also runs on AMD and Intel. Not started. Starts only after
the path tracer is verified on a GPU.

What exists already in the fork: Vulkan ray query feature detection (`SUPPORTS_RAY_QUERY`), BLAS/TLAS
creation and updates (`mesh_storage`, `RenderingDevice`), ray-queried shadows for volumetric fog and
lights (`raytracing_shadow_query_inc.glsl`, `volumetric_fog_ray_query_inc.glsl`).

Touch points and rough size:

| Part | Files | Size |
|---|---|---|
| Acceleration structure for the raster path (TLAS per frame without the full path tracer state) | `render_forward_clustered.cpp`, `mesh_storage.cpp`, reuse of `render_raytracing` BLAS code | medium, 800 to 1500 lines |
| Ray-traced shadows in the forward pass (replace shadow map lookup per light) | `scene_forward_clustered.glsl`, light UBO flags in `light_storage.cpp`, new include based on `raytracing_shadow_query_inc.glsl` | small to medium, 300 to 600 lines |
| Ray-traced reflections (compute pass after depth/normal, blended into SSR slot) | new effect in `renderer_rd/effects`, new shader, hook next to SSR in `render_forward_clustered.cpp` | medium, 800 to 1200 lines plus a denoise step |
| Optional ray-traced AO | new compute shader next to SSAO | small, 300 lines |
| Settings and mode wiring | `RAYTRACING_MODE_HYBRID`, environment properties, project settings, build option stays `raytracing` | small |

Open questions: how much of the path tracer's material evaluation (closest-hit shading for
reflections) can be reused with ray queries only, and a vendor-neutral denoiser for reflections.
Effort: several days of focused work plus GPU testing on AMD and NVIDIA.

## Build ohne Raytracing (`raytracing=no`)

Mit `scons raytracing=no` fehlen `RenderForwardClusteredPT`, `SceneShaderRaytracing`, `RenderRaytracing`
und alle Raytracing-Shader im Binary (geprüft mit `nm`: 0 Symbole). Die ClassDB-Eigenschaften
`Environment.pathtracing_*`, `Viewport.use_pathtracing`, `Light3D.shadow_renderers` und
`VisualInstance3D.rt_blas_update` werden dann nicht registriert.

Bewusst im Binary geblieben (klein, für Szenen-/API-Kompatibilität): die `RenderingServer`-API
(`set_raytracing_mode` usw., meldet dann `is_raytracing_available() == false`), die BLAS-Hooks und
Buffer-Flags im Mesh-Storage sowie die C++-Member von `Environment`, `Viewport` und `Light3D`.
Szenen, die diese Eigenschaften gespeichert haben, laden weiterhin; die Werte werden ignoriert.

## Async-Shaderkompilierung

`rendering/pathtracing/async_shader_compilation` ist jetzt standardmäßig `false`, damit Objekte nicht
verspätet erscheinen. Bei `true` bleiben Oberflächen aus dem TLAS, bis ihre Hit-Group kompiliert ist;
`RenderingServer.get_rendering_not_ready_reasons()` eignet sich dann für Ladebildschirme.

## Helligkeit

Der Path Tracer ist physikalisch plausibel: eine weiße Fläche unter Sonne (Energie 1, 40° Einfall)
liefert linear ca. 0,77. Der Raster-Renderer ist dunkler. Für Testszenen daher lieber mittelgrauen
Albedo verwenden.

## Testskripte

```
xvfb-run -a godot --rendering-driver vulkan --path <Projekt mit rendering/raytracing/enabled=true> \
  -s tools/godot-noa/raytracing_diag.gd      # Zähler + Screenshot (TRACE=1: pro Frame)
  -s tools/godot-noa/raytracing_modes_scene.gd  # Off / Ray Tracing / Path Tracing im Vergleich
```
