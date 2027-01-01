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
godot --rendering-driver vulkan --resolution 1920x1080 --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd
godot --rendering-driver vulkan --resolution 1920x1080 --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd -- ignore_alpha
```

The second run sets `rendering/pathtracing/debug/ignore_alpha_clip`: leaves become solid quads and the alpha test leaves the rays. The picture is wrong; the time difference is the most micromaps could save in that scene. Only build them if the difference is large (say 20% of the frame or more). Give the window size with `--resolution` (a script cannot resize the first window). Solid geometry for the shadow ray switch (PR 1152): `-- solid=20` adds 20 x 20 spheres, `-- solid=20 lights=24` adds 24 shadow casting point lights inside that grid (shadow rays through much solid geometry: the case PR 1152 is for), `-- solid=20 hw_opaque` sets `rendering/pathtracing/shadow_rays_hardware_opaque` too (compare the two). Dense foliage: `-- bushes=1500 quads=6`; 4K: `--resolution 3840x2160` and `size=3840x2160`. The script waits until the GPU time stops changing after path tracing is switched on (the hit shaders compile in the background), and prints `pt_active` from the GPU time, not from a flag.

First PC run (RTX 5090, 1080p, 400 bushes) gave 0.32 ms (26 %) for the alpha test, but it came from an older bench that did not switch path tracing on for the viewport and settled while the hit shaders were still compiling, so it is void. Corrected run: the alpha test costs about 14 % of the traced frame in a small scene and 23 % in a dense one at 1080p. Opacity micromaps could save at most that. The shadow ray switch of PR 1152 recovered none of it in the `solid=20` scene (never slower, picture unchanged); the `lights=24` scene is the one that decides whether it has any use.

## Shadow rays and the hardware opaque flag (not shipped)

Path tracer shadow rays use `NoOpaque`, so solid triangles also go through a shader. PR 1152 dropped that flag behind a switch (blended geometry flagged non-opaque, picture identical). On the RTX 5090 and the AMD iGPU it showed no measurable gain in any tested scene, including `solid=20 lights=24` and `bushes=1500 quads=6` (differences -2 % to +2 %, within noise, pictures byte-identical; the traced frame is only about 2 ms even dense). The PR was closed and the option is not exposed. Revisit only if a real workload proves a shadow ray bottleneck on solid geometry. The bench keeps `hw_opaque` only if the PR is ever reopened; without the setting it does nothing.

## Alpha test by distance (considered, dropped)

A coarser texture level for the alpha fetch of far foliage in the ray query and any-hit alpha tests would cut texture traffic, but it changes the look (thinner or thicker leaves at a distance) and the whole alpha test costs only 14-23 % of a path traced frame of about 2 ms on the RTX 5090, so the gain would be about 0.3 ms at best. Not built. Revisit only if a real workload shows the alpha test dominating the frame.
