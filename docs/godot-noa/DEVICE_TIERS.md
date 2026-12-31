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

## Stepping down when the frames are too slow

`rendering/quality/auto_level_step_down` (off; only with `auto_level` on; also `RenderQuality.auto_step_down`) lowers the level by one step, never up, when the frames stay below `rendering/quality/target_fps` (60, not the display's refresh rate) for about 2 seconds **because of the GPU**. At most 3 steps. Not judged: the first 3 seconds after start and after each step, frames of a window that is not focused or is minimised, frames in which pipelines were compiled, hitches over 250 ms. A frame limit (`Engine.max_fps`) below the target lowers the wanted frame time.

- With a GPU time from the driver, that time is compared with the target.
- Without one (some drivers; a first measurement of RADV on integrated graphics showed none, a later one on the Mobile renderer did report a GPU time) the frame time is compared, and the step is made only when the CPU time of the frame (process and physics time of the last second plus the render setup) is less than half of it. The CPU time is rounded up, so doubt means no step. Lowering graphics does not help a game that waits for its own code.
- The result is saved in `user://godot_noa_auto_quality.cfg` for the adapter, driver, renderer and engine version (`rendering/quality/auto_level_remember`, on) and used at the next start. `RenderQuality.reset_remembered_level()` deletes it. A script that calls `set_level()` takes control and ends the automatic level.

The same judgement replaces the missing GPU time in `DynamicResolution` (the scale only goes down, never up) and in the BBLight time budget (the ladder holds while the frames meet the target and goes down when the GPU limits them). GPUs that report a GPU time are not affected. Tested with simulated frame times (`modules/render_quality/tests/test_gpu_time_fallback.h`); not yet on a real GPU.

## Spending what is left (headroom)

`rendering/quality/auto_headroom` (off; only with `auto_level` on; also `RenderQuality.auto_headroom`) raises single effects of the chosen level to the values of the next level while the machine has measured room, and takes them back in the opposite order when it does not. It is the counterpart of the step down: the level is where the hardware tier starts, the headroom steps use what the tier left over. Existing projects are not changed. The developer chooses which effects may change (`rendering/quality/auto_headroom_effects`: shadow filtering, SSAO and SSIL, reflections and glow, volumetric fog, global illumination, texture filtering, mesh detail, anti-aliasing, render scale, shadow map size) and can cap the number of steps (`rendering/quality/auto_headroom_max_steps`, `RenderQuality.headroom_max_steps`) for a quiet, cool PC. A script that calls `set_level()` ends the option together with the automatic level.

How it decides (`modules/render_quality/headroom.h`, plain C++, tested with simulated frame times):

- **Three budgets, kept apart.** Every step spends one resource: GPU time, video memory or CPU time. Free video memory only raises steps that cost memory (the shadow maps); it never raises an effect that costs GPU time. A bigger shadow map also needs GPU room, so it waits for that as well.
- **A steady frame rate comes first.** Nothing is raised while more than 2 % of the frames of the last ten seconds missed the target, whatever the average says.
- **Slow up, quick down, no flicker.** A resource must stay under 75 % of its limit for 8 seconds (the target frame time, or half of it for the CPU) before the first step in the ladder order that fits is raised. The new step is on probation for 4 seconds: if the resource goes over its limit the step is undone at once and the next try for that resource waits twice as long (up to 128 s). Taking back needs 1.5 s over the limit (0.4 s when far over), and between "room" and "over" nothing happens. Only the resource that is under pressure gives steps back, the latest first.
- **Hitches only at scene changes.** Steps that switch on an effect, create buffers again or change the render scale are only raised in the 2 seconds after the current scene changed (or after `RenderQuality.notify_scene_change()`). Taking them back is allowed at any time.
- **Memory for other programs.** A memory step is only raised when the free memory stays above 15 % of the total (at least 1 GiB) afterwards, and it is taken back when the free memory falls under 60 % of that reserve.
- **What is not known is not used.** Without a GPU time from the driver the room on the GPU is only seen when the game is not held at the display's refresh rate (vsync or a frame limit at the target pin the frame time). Without a known video memory size, or on integrated graphics (shared system memory), no memory step is raised.
- **Not supported yet:** CPU steps (view distance, particles, animation rate) have no owner in the engine and are not part of the ladder; the controller supports them. The video memory comes from the Vulkan device size minus what the game uses, until the driver's own budget (#1102) is merged; the phone and battery mode (fixed frame target, resolution first, heat and battery) is a separate step.

### Phones and laptops on battery (the battery mode)

Spending spare power is wrong on a phone: it makes heat and drains the battery. With `power_mode` Automatic (`rendering/quality/power_mode`) the same option behaves differently on a phone or tablet and on a computer that runs on its battery (read every 5 s from sysfs on Linux and with `GetSystemPowerStatus` on Windows; on other systems a script calls `RenderQuality.set_on_battery()`). The player or the game can force `Performance` or `Efficient`.

- **A fixed frame target.** `efficient_target_fps` (30 by default; 30, 40 or 60) is moved to the nearest rate that divides the display's refresh rate (40 only on 120 Hz, 45 on 90 Hz), and the game is held at it with `Engine.max_fps` (a lower limit of the game stays, and is given back when the mode ends). The step-down and the controller judge against that target.
- **Quality only as high as the target allows, with reserve.** The game starts with the full chosen level and gives steps back when the frames miss the target: the **render scale first** (three steps down to 0.6 of the level's scale, never under 0.5), then the effects that the level has and the level below does not. A step comes back only after 20 s with 30 % of the frame time to spare, on probation, with a delay that doubles when the step had to be undone (up to 5 minutes). Nothing above the chosen level is ever raised: spare power stays unused.
- **Heat and battery.** `headroom_max_steps` lowers the quality further and can be set from a signal. The Thermal Kit package reacts to heat levels; setting this property is the way to connect it (a reaction for it is not written yet). There is no battery level reading in the engine yet.
- **Without a GPU time** (many drivers) the frame time is pinned to the target, so room on the GPU cannot be seen; the battery mode then tries a step after the long delay and undoes it when the frames miss the target afterwards.
- **Run with software Vulkan (lavapipe) in the cloud** (`tests/auto_headroom_battery`, made up frame times): with power mode Efficient and 40 fps requested (no known refresh rate: 30) the game was held at 30 (`Engine.max_fps`), started with every step on, gave the render scale back first (0.67, 0.60, 0.50) when the frames missed the target, brought the steps back one at a time only after the steady-frame gate and 20 s of room, and the performance mode gave the frame limit and the scale back. Level Low has only the render scale to give; the effect steps of a higher level were not run.
- **Android:** the engine reports no battery or thermal state itself. On a phone or tablet the automatic power mode is always the battery mode (no reading needed). The display's refresh rate comes from the Android display (`screen_get_refresh_rate`). Heat reaches the mode through the Thermal Kit: its Android source reads the system's thermal status and forecast, and the new `ThermalReactionHeadroom` reaction sets `headroom_max_steps` from a rule. A battery level or charging state is not read (it would need `BatteryManager` through the same route; not built). All of this is untested on a phone.
- **Not tested on a phone or on battery**: nobody has a phone for it. The Windows reading was only compiled (MinGW), the Linux reading is not run in cloud tests (no battery there); the frame target rule is tested in cloud (the rule with simulated refresh rates, the ladder and the controller with simulated frame times); the effect on heat and battery is not measured.

The ladder of a level is `RenderQuality.get_headroom_ladder(level)`; `get_headroom_steps()` lists what is on, and the signal `headroom_changed(step, raised)` tells a game. In the editor and in cloud tests the controller and the ladder are tested (`modules/render_quality/tests/test_headroom.h`, `test_headroom_ladder.h`). **Run with software Vulkan (lavapipe) in the cloud**, `tests/auto_headroom` with `GODOT_NOA_FAKE_HEADROOM` giving made up frame times (timing on lavapipe means nothing): the steps climbed one after the other (shadow filter, texture filtering, mesh detail, SSAO and SSIL, reflections and glow, fog, anti-aliasing, render scale 0.67 to 1.0; the environment's SSAO switched on, the viewport's anisotropic level, mesh LOD threshold and scale really changed), the steps that hitch waited for the scene change, and with a heavy scene they went back in the opposite order, render scale first, with no errors. The video memory step was not exercised (lavapipe is a CPU device; the memory source compiles with Vulkan). **Not tested on a real GPU:** the real GPU time, the real thresholds, the effect on picture and frame rate; the thresholds are first guesses.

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
