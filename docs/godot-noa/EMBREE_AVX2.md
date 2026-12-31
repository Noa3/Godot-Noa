# Embree with AVX2

The raycast module (occlusion culling and light baking on the CPU) uses Embree for its rays. Upstream builds only the SSE2 kernels. On x86_64 desktop builds GodotN also builds the AVX and AVX2 kernels, and Embree picks the widest set the CPU supports when the device is created. A CPU without AVX2 runs the SSE2 kernels exactly as before.

## Switch

`scons embree_avx2=no` builds without them (default: yes). They are not built for MSVC, web, mobile or ARM:

- MSVC: the per-file `/arch:AVX` and `/arch:AVX2` flags are untested.
- Web, mobile, ARM: no AVX.

## Measured

Cloud container, one thread, 16-wide ray packets like the occlusion buffer, boxes as occluders:

| Scene | SSE2 | AVX2 |
|---|---|---|
| 5000 boxes | 14.7 ms | 12.1 ms |
| 20000 boxes, 230k rays | 80-90 ms | 62-64 ms |
| Binary size | 58.06 MB | 61.77 MB (+3.7 MB) |

Building the BVH takes the same time or up to 10% longer. Only occlusion culling uses these rays here, so the gain on a frame is a fraction of the ray time. The test of this change (`[Raycast] Embree widest kernels agree with SSE2`, 20000 boxes and a million rays) shows 12% less time for build plus trace in a debug build.

## Results differ slightly between CPUs

The AVX2 kernels use fused multiply-add, so hit distances and normals differ from the SSE2 ones in the last bits (the PC run: the result hash of the AVX2 build differs from the SSE2 build in every scene, stable between runs, the hit counts match). A tool that compares ray results exactly between machines or builds must allow a small tolerance. In GodotN only occlusion culling uses these rays (light baking runs on the GPU), and occlusion culling is conservative, so the difference does not show in the picture. To get the same kernels on every machine, run with `--cpu-level baseline` (or `GODOT_CPU_LEVEL=baseline`): the Embree device is then created with `isa=sse2`. Without the AVX2 kernels in the binary (`embree_avx2=no`) the result is the SSE2 one as well.

## Result

The number of hits is the same. The AVX2 kernels use fused multiply-add, so a distance can differ in the last bit and a ray that grazes a triangle edge can flip. The unit test allows at most two flipped rays out of 4096 and a relative distance error below 1e-3. Occlusion culling is conservative, so a flipped edge ray does not change what is drawn in a visible way.

## Notes for upgrading Embree

`modules/raycast/godot_update_embree.py` also pulls the five extra source files (`bvh_intersector1_bvh8.cpp`, `bvh_intersector_hybrid4_bvh8.cpp`, `bvh_intersector_hybrid8_bvh4.cpp`, `bvh_intersector_hybrid8_bvh8.cpp`, `geometry/primitive8.cpp`). Embree reports build errors only by aborting in release builds; to debug, switch on the output in `kernels/common/rtcore.h`.
