# Using each platform's hardware

What GodotN leaves unused on each platform, ranked by measured or published gain. The full table with sources and code places is in the project document "Hardware use per platform"; this page keeps the measurement recipes.

## Done or in progress

| Item | State | Doc |
|---|---|---|
| Embree AVX and AVX2 kernels (x86_64 desktop) | measured +18-27% rays, `embree_avx2=no` turns it off | [EMBREE_AVX2.md](EMBREE_AVX2.md) |
| Hardware summary lists Resizable BAR and driver features | `RenderQuality.get_hardware_summary()` | [DEVICE_TIERS.md](DEVICE_TIERS.md) |
| 16-bit switch for the Mobile renderer | `rendering/shading/forward_mobile/use_fp16`, for measuring | [DEVICE_TIERS.md](DEVICE_TIERS.md) |

## Already used

Dedicated transfer queue with transfer workers, shader execution reordering in the path tracer, transient and memoryless attachments, GPU video encoders in the recorder (NVENC, AMF, QuickSync), Resizable BAR for buffers with initial data and dynamic buffers.

## Opacity Micromaps: how much could they save?

Opacity Micromaps (NVIDIA RTX 40 and 50 in hardware) let the ray tracing unit decide alpha-clipped leaves and fences without running a shader. NVIDIA published 55% less time in one path-traced pass of a foliage scene. Whether GodotN gains anything is measured first, with an upper bound:

```
godot --rendering-driver vulkan --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd
godot --rendering-driver vulkan --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd -- ignore_alpha
```

The second run sets `rendering/pathtracing/debug/ignore_alpha_clip`: leaves become solid quads and the alpha test leaves the rays. The picture is wrong; the time difference is the most micromaps could save in that scene. Only build them if the difference is large (say 20% of the frame or more). The script was not run in the cloud (software Vulkan needs minutes just to start); its first run is on the PC.
