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
| Materials | Height map self shadow (`BaseMaterial3D.heightmap_self_shadow`) is switched off for all materials at Low: the march is not compiled, cost = off | `rendering/textures/height_map/self_shadow_allowed` (on), `BaseMaterial3D.set_heightmap_self_shadow_allowed()` | [PARALLAX.md](PARALLAX.md) |

## Automatic level

`RenderQuality.get_recommended_level()` returns a level from what the engine knows about the device. It changes nothing by itself. The project setting `rendering/quality/auto_level` (off by default) applies it once at start; a script that calls `RenderQuality.set_level()` before the first frame (for example from a saved player choice) wins. `RenderQuality.get_hardware_summary()` returns the inputs and the reason as a dictionary for a log or a settings screen. On builds with a rendering device it also lists what the driver offers: `host_visible_video_memory` (Resizable BAR / Smart Access Memory on a desktop card, or the shared memory of an integrated GPU), `resizable_bar` (only a discrete card with such memory; an integrated GPU reports `false`), `shader_float16`, `attachment_vrs`, `ray_query`, `ray_tracing_pipeline`, `ray_reorder`, `subgroup_size` and `device_api`. These keys do not change the recommended level.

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

## Stepping down when the frames are too slow

`rendering/quality/auto_level_step_down` (off; only with `auto_level` on; also `RenderQuality.auto_step_down`) lowers the level by one step, never up, when the frames stay below `rendering/quality/target_fps` (60, not the display's refresh rate) for about 2 seconds **because of the GPU**. At most 3 steps. Not judged: the first 3 seconds after start and after each step, frames of a window that is not focused or is minimised, frames in which pipelines were compiled, hitches over 250 ms. A frame limit (`Engine.max_fps`) below the target lowers the wanted frame time.

- With a GPU time from the driver, that time is compared with the target.
- Without one (RADV on integrated graphics) the frame time is compared, and the step is made only when the CPU time of the frame (process and physics time of the last second plus the render setup) is less than half of it. The CPU time is rounded up, so doubt means no step. Lowering graphics does not help a game that waits for its own code.
- The result is saved in `user://godot_noa_auto_quality.cfg` for the adapter, driver, renderer and engine version (`rendering/quality/auto_level_remember`, on) and used at the next start. `RenderQuality.reset_remembered_level()` deletes it. A script that calls `set_level()` takes control and ends the automatic level.

The same judgement replaces the missing GPU time in `DynamicResolution` (the scale only goes down, never up) and in the BBLight time budget (the ladder holds while the frames meet the target and goes down when the GPU limits them). GPUs that report a GPU time are not affected. Tested with simulated frame times (`modules/render_quality/tests/test_gpu_time_fallback.h`); not yet on a real GPU.

## Measuring the levels

`tools/godot-noa/bench/frame_cost/run.py --godot <editor or template> --only levels --levels low,medium,high,ultra,auto --scenes outdoor,indoor --method forward_plus --res 1920x1080 --gpu-index <n>` runs the frame cost test once per level and writes `levels.md` (GPU and wall time, per pass). Run it per renderer (`--method forward_plus`, `--method mobile`) on the weak GPU and on a strong one. The line `FRAMECOST level ...` in the output shows what `auto` chose and why. The result decides where the limits above move and which effect to make cheaper next. To see what is left to save inside a level, run the ablation at that level: `--only ablation --ablate-level low --ablate shadows,sky,taa,fog` (the wall time still works when the driver reports no GPU timestamps; the frame cost table then shows `n/a` for the GPU columns).

## What is left to save inside Low

Measured on the weak iGPU (AMD, 2 compute units) of the 7950X3D, level Low, outdoor scene, 1500 objects, 1080p, wall time per frame in milliseconds (average, noise 0.1 to 0.2; no GPU timestamps on that driver). `run.py --only variants --level low` produced it.

| Variant | Forward+ stand | Forward+ turn | Mobile stand | Mobile turn |
|---|---|---|---|---|
| Low as it was | 12.94 | 12.29 | 8.24 | 7.54 |
| 2 sun cascades | 12.54 | 12.16 | 8.26 | 7.45 |
| 1 sun cascade | 12.68 | 12.27 | 8.48 | 7.57 |
| sun shadows to 100 m | 12.06 | 11.80 | 7.77 | 7.07 |
| sun shadows to 50 m | 11.86 | 11.66 | 7.52 | 7.00 |
| sun shadow map 1024 | 12.45 | 12.00 | 8.25 | 7.39 |
| 2 cascades and 100 m | 11.99 | 11.70 | 7.68 | 7.07 |
| sky radiance 64 | 12.46 | 11.99 | 8.32 | 7.60 |
| sky radiance 32 | 12.55 | 11.92 | 8.32 | 7.64 |
| plain panorama sky | 12.80 | 12.17 | 8.15 | 7.52 |
| incremental sky | 12.70 | 12.23 | 8.22 | 7.54 |

Only the shadow distance saves more than 0.3 ms in all four cases (0.5 to 0.9 ms), so only that is built: the Low level caps the sun's shadow distance at 100 m (`RenderQuality.shadow_distance_cap`, `RenderingServer.directional_shadow_set_max_distance_cap`). A light with a shorter distance keeps its own, the shadow fades out at the end of the shortened distance as usual, perspective cameras only, and a script can change or clear the cap after setting the level (`shadow_distance_cap = 0`). Every other level and Custom set it to 0, and nothing changes where no level is applied. Fewer cascades, a smaller map, a smaller sky radiance and a plain sky are not worth a visible change. The cached far cascades idea (#187) is not pursued.

## Not done

- Measurements on integrated graphics and phones (see above).
- Cores that wait on strong machines: automatic parallel animation, overlapping the main thread group with sub-thread groups, CPU particles in blocks, the Mobile renderer's render lists on workers. Each would be a switch, off by default, and needs a 32-thread measurement first ([MULTICORE.md](MULTICORE.md)).

## 16-bit math in the Mobile renderer

The Mobile renderer already compiles its lighting shaders with 16-bit floats on every device that supports them (AMD, Intel, Apple, Adreno, Mali; NVIDIA runs 16-bit at the 32-bit rate, so it gains nothing there). Forward+ does not. `rendering/shading/forward_mobile/use_fp16` (default on, today's behaviour) switches the Mobile shaders back to 32-bit. It is a diagnosis and fallback setting: it measures what 16-bit math is worth on a device, and it works around a driver that renders wrong with 16-bit math.

Measured on the AMD iGPU of the author's PC (RADV, Mobile, Low level, 1080p at 0.67 scale, 1500 objects, three alternating rounds), GPU time with 16-bit on / off: 6.05 / 5.98 ms standing still, 5.53 / 5.47 ms turning. That is no gain (about 1 % slower, inside the noise of a busy PC). So 16-bit math does not explain why Mobile Low costs about half of Forward+ Low on that GPU, and a 16-bit Forward+ variant is not worth building for desktop GPUs. Phones, where it should matter more, could not be measured.
