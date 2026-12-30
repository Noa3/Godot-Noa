# Weak and strong devices

What GodotN already does for low-end and high-end hardware, what is missing, and how the automatic quality level works.
The measured numbers are in the linked documents; numbers that do not exist yet are marked as such.

## What exists

| Area | What | Switch | Doc |
|---|---|---|---|
| Quality | Levels Low to Ultra, switchable at run time | `rendering/quality/level` | [GRAFIK.md](GRAFIK.md) |
| Quality | Level follows the hardware | `rendering/quality/auto_level` (off) | this page |
| GPU time | Dynamic resolution that follows the GPU time | module, off | [DIFFERENCES](DIFFERENCES_FROM_GODOT_4_8.md) |
| GPU time | BBLight time budget (global illumination ladder) | `rendering/global_illumination/bblight/time_budget_ms` (0 = off) | [BBLIGHT.md](BBLIGHT.md) |
| Draw calls | Mobile and Compatibility merge runs of identical objects: 1300 objects, 1300 → 34 calls, same picture; without lights about −40 % CPU | `rendering/limits/forward_mobile/merge_identical_instances` (on), `rendering/limits/opengl/merge_identical_instances` (off) | [COMPAT_MERGE.md](COMPAT_MERGE.md) |
| CPU | Radix sort of the render lists; Forward+ fills them on worker threads from 10240 surfaces | on | [FRAME_REUSE.md](FRAME_REUSE.md) |
| Memory | Trim after scene change (740 → 159 MB after freeing 200k nodes), shared VRAM/RAM budget | `godot_noa/memory/*` | [MEMORY_BUDGET.md](MEMORY_BUDGET.md) |
| Load time | Async shader build, shader warm-up, texture streaming | options | [RUNTIME_PERF.md](RUNTIME_PERF.md) |
| Heat | Thermal Kit package lowers the scale cap of dynamic resolution | package | |

## Automatic level

`RenderQuality.get_recommended_level()` returns a level from what the engine knows about the device. It changes nothing by itself. The project setting `rendering/quality/auto_level` (off by default) applies it once at start; a script that calls `RenderQuality.set_level()` before the first frame (for example from a saved player choice) wins. `RenderQuality.get_hardware_summary()` returns the inputs and the reason as a dictionary for a log or a settings screen.

| Device | Level |
|---|---|
| Software rasterizer (llvmpipe, SwiftShader), virtual GPU | Low |
| Web export | Low |
| Phone (Android, iOS), Mobile renderer, 8 GB RAM or more and 8 cores or more | Medium |
| Phone, anything else | Low |
| Integrated graphics, Mobile renderer, 16 GB RAM or more and 8 cores or more | Medium |
| Integrated graphics, anything else (Forward+ always) | Low |
| Dedicated card, memory below 4 GB | Low |
| Dedicated card, 4 GB | Medium |
| Dedicated card, 8 GB | High |
| Dedicated card, 12 GB or more | Ultra |
| Dedicated card, memory not reported | Medium |
| Not reported (Compatibility renderer on a desktop) | Medium |

Then two caps: less than 4 GB RAM → Low; Mobile and Compatibility renderer → at most High (no screen-space effects or SDFGI there, so Ultra would only add cost). The Compatibility renderer reports no device type, so software rasterizers and Intel graphics (not Arc) are recognised by name.

**These limits are a first guess.** Nobody has measured the levels on integrated graphics or a phone yet. The device memory is the largest device-local heap that Vulkan reports; Direct3D 12 and Metal do not report it, so those cards are treated as "memory not reported" (Medium).

## Measuring the levels

`tools/godot-noa/bench/frame_cost/run.py --godot <editor or template> --only levels --levels low,medium,high,ultra,auto --scenes outdoor,indoor --method forward_plus --res 1920x1080 --gpu-index <n>` runs the frame cost test once per level and writes `levels.md` (GPU and wall time, per pass). Run it per renderer (`--method forward_plus`, `--method mobile`) on the weak GPU and on a strong one. The line `FRAMECOST level ...` in the output shows what `auto` chose and why. The result decides where the limits above move and which effect to make cheaper next. To see what is left to save inside a level, run the ablation at that level: `--only ablation --ablate-level low --ablate shadows,sky,taa,fog` (the wall time still works when the driver reports no GPU timestamps; the frame cost table then shows `n/a` for the GPU columns).

## Not done

- Measurements on integrated graphics and phones (see above).
- Cores that wait on strong machines: automatic parallel animation, overlapping the main thread group with sub-thread groups, CPU particles in blocks, the Mobile renderer's render lists on workers. Each would be a switch, off by default, and needs a 32-thread measurement first ([MULTICORE.md](MULTICORE.md)).
- A short measured calibration at first start (for example render a test scene for two seconds and move the level by the result). The dynamic resolution and the BBLight budget already follow the frame time during play.
