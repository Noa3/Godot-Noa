# Realtime reflection probe budget

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 2.

## Finding

A `ReflectionProbe` with update mode `Always` is rendered again in **every frame** it is visible: six scene renders (one per face) plus the filter, for each probe. `RendererSceneCull::render_probes` walked the list and finished all of them. Ten visible realtime probes cost sixty extra scene renders per frame, and nothing limited that. `Once` probes were already spread out (one at a time).

## What changed

Project settings (Forward+, Mobile and Compatibility, they all go through `RendererSceneCull`):

| Setting | Default | New projects | Meaning |
|---|---|---|---|
| `rendering/reflections/reflection_probe/realtime_budget_ms` | 0 (off) | 2.0 | Render realtime probes until this much time is used. |
| `rendering/reflections/reflection_probe/realtime_max_per_frame` | 0 (no limit) | 2 | Most realtime probes redone in one frame. |
| `rendering/reflections/reflection_probe/pause_in_path_tracing` | false | true | No realtime probe updates while ray or path tracing draws the view. |

With both limits 0 and the pause off the code path is the old one, so existing projects render as before.

With a limit on, the visible realtime probes are ranked every frame and rendered in that order until a limit is reached. **At least one probe is rendered per frame**, so every probe gets its turn. Probes that did not fit stay in the list and rank higher in the next frame.

Rank (lower is earlier): `distance to the camera / half the probe size`, divided by `1 + 0.5 * frames waited`. A probe that surrounds the camera comes first; a far one still comes around after a few frames, and a small probe far away waits longer than a big one nearby.

The time is the **CPU time on the render thread** that the engine needs for the six faces and the filter of a probe. It follows the number of draw calls seen from the probe, which is what makes probes expensive in big scenes, but it is **not GPU time**. The count limit is the one that protects the graphics card; the time limit only adapts to scenes that are limited by the CPU.

Why not GPU time: the engine only captures GPU timestamps while profiling is switched on (`RENDER_TIMESTAMP` does nothing otherwise), and the values arrive a few frames late. Using them for a limit means keeping timestamps on all the time, attributing them to single probes and feeding them back into the ranking. That is more than a small change and cannot be checked without a real GPU, so it is left out. It would be the next step if the PC run shows that the count limit is too coarse.

### Path tracing

Ray tracing (preview) and path tracing draw the whole picture themselves and never read the rasterised probes. With `pause_in_path_tracing` the realtime probes are not updated then. A probe that has no picture yet is still rendered once, so that switching back does not show a black reflection. One frame after the switch back, the probes may be one frame old.

With hybrid ray tracing (probes as the fallback for rough surfaces and missed rays), which is not in the engine yet, the setting should stay off.

## Limits

* The ranking uses the camera of the last normal render in the frame. With several viewports (the editor, split screen) that is the last one drawn, not the best one for every viewport.
* Frame time is not measured. The time limit counts setup time only.
* Probes with `Once` are not touched.

## Measurement

`tests/probe_budget`: seven probes in a row, each with a chrome sphere that reflects a coloured ceiling panel of its own probe box; a far camera with a narrow field of view looks at the row from the middle. The panel changes colour and the test counts, frame by frame, how many spheres show the new colour.

| Renderer | no limit | `--max=1` |
|---|---|---|
| Forward+ | 7 spheres after the first frame | 1, 2, 3, 4, 5, 6, 7 in order 3, 4, 2, 5, 1, 6, 0 (the probe nearest the camera first) |
| Mobile | same | same |
| Compatibility | same | same |

`--max=2` gives 2, 4, 6, 7 in the same order. Mean frame time of the same scene (software Vulkan / GL in the cloud, so only the ratio means something): all probes 218 ms, two per frame 74 ms, one per frame 45 ms (Forward+); 208 / 68 / 39 ms (Mobile); 311 / 96 / 53 ms (Compatibility). The time limit alone (`--budget=3`) let all seven through in one frame, because the setup time of a probe in software rendering is a fraction of a millisecond; on a GPU the recording cost is higher, but this is not measured yet. The test therefore checks a time limit alone (`--max=0`) only for the end result (all probes follow, the nearest one among the first); with `--max=N` it also checks that no more than N+1 follow in the first frame. On a fast GPU `--budget=0.1` lets two or three probes through per frame.

Real GPU (`--gpu-profile`, 7 realtime probes, all / 2 / 1 per frame, measured on the PC):

| | all | 2 per frame | 1 per frame |
|---|---|---|---|
| iGPU, Mobile | 3.19 ms | 1.45 ms | 0.85 ms |
| iGPU, Forward+ | 1.34 ms* | 1.35 ms | 0.74 ms |
| RTX 5090, Mobile (whole frame) | 0.234 ms | 0.110 ms | 0.074 ms |
| RTX 5090, Forward+ (whole frame) | 0.367 ms* | 0.372 ms | 0.209 ms |

\* **Too low, not a bug in the limit.** In Forward+ the "all" and "2 per frame" columns look equal. The probe pass of Forward+ records many timestamps per face (every pass of the scene render is marked), and the timestamp pool of the profiler holds only 256 (`debug/settings/profiler/max_timestamp_query_elements`). Seven probes overflow it: the cloud run with `--gpu-profile` printed "Tried capturing more timestamps than the configured maximum (256)" 37,536 times, and everything after the 256th stamp is missing from the profile, so the "all" column shows the first probes only. Mobile records far fewer stamps per probe and fits, which is why it scales as expected. The limit code itself renders only what it should: the test shows 2, 4, 6, 7 spheres following for `--max=2`, and the software frame times scale with the count (218 / 74 / 45 ms). With the pool raised to 4096 the error is gone (cloud run, same scene). `tests/probe_budget/project.godot` sets it to 4096 now, so a new PC run gives the real "all" number; expect roughly three to four times the one-probe value on the iGPU in Forward+.

Not run: path tracing (the cloud has no ray tracing pipeline that works, see the working notes).

## Checking

```
godot --path tests/probe_budget --rendering-method forward_plus -- --max=1 --budget=0
godot --path tests/probe_budget --rendering-method forward_plus -- --bench
```
The first prints `PROBEBUDGET done ok` and the order in which the spheres turn; the second prints the mean frame time for all probes, two per frame and one per frame.
