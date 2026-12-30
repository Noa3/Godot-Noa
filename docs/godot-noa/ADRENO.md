# Adreno 6xx phones (Galaxy A52 class): slow 3D scene start and ubershaders

The symptom reported on a Galaxy A52: building up a 3D scene takes very long. That is first-use cost of materials (shader code to SPIR-V, then the driver builds pipelines), not a crash. This page says what costs the time, what GodotN changes, and what comes next.

**Status: the gain on real Adreno hardware is not measured.** Nobody has run this on an Adreno phone yet. Everything measured here comes from a software Vulkan driver in the cloud (lavapipe), and the rule for the whole Adreno 6xx family is derived from upstream reports about the 650 and 660. The test list at the end is for the first time a phone is at hand.

## 3D scenes load slowly on Adreno 6xx? Do this

1. **New projects already have the fix.** A project created with GodotN (Forward+ or Mobile) gets `rendering/rendering_device/driver_quirks/ubershaders` = **Auto**. On Adreno 6xx phones the Mobile renderer then builds no ubershaders, which makes a 3D scene appear much sooner (cloud measurement below).
2. **Old projects keep Godot's behaviour** (setting **Upstream**, the default when the key is missing): only the one driver version upstream knows is handled. To switch an old project over, set the setting to **Auto** (Project Settings, Rendering, Rendering Device, Driver Quirks), or to **Off** to turn ubershaders off on every GPU, or **On** to never turn them off.
3. **Add the warm-up screen to the first level** (`ShaderWarmupScreen`, see SHADER_WARMUP.md). It draws a hidden copy of the listed scenes before the player sees anything, and the copy contains the scenes' own lights (one per kind and shadow setting), their environment (fog, glow, SSAO and so on), the camera's environment and fog volumes, so the pipelines for those states are built behind the loading screen.
4. **What gets worse.** Without ubershaders a change of scene state in the middle of the game waits for its pipelines: a shadowed light that only appears later, fog that is switched on by a script, a new screen effect. In the cloud test that was a hitch of 7 s instead of 0.5 s (on a software driver, the size on a phone is unknown). The warm-up does **not** cover states that only exist later at run time. Fix: list a scene that contains them (a hidden helper scene with that light and that environment is enough) in the warm-up, or set the setting back to **Upstream**.
5. **Not measured on a phone.** See the status above.

Phones such as the Samsung Galaxy A52 (Adreno 618 in the 4G model, Adreno 619 in the 5G model, Adreno 642L in the A52s; check your model) use Qualcomm's Vulkan driver. Several upstream reports show that this driver family has trouble with **ubershaders**. GodotN turns them off on these GPUs by itself and can detect a broken driver at run time.

## What an ubershader is

When a material is used the first time, the engine needs a pipeline (a driver-compiled shader program). To avoid a stall it first builds a general variant, the ubershader, which keeps all options as run-time branches. The fast, specialised variant is built in the background and replaces it later. Only the **Mobile** renderer uses this on Android by default.

Turning them off costs a hitch the first time a material is drawn (the engine waits for the specialised pipeline). It never changes how anything looks. The ShaderWarmup module (`docs/godot-noa/SHADER_WARMUP.md`) hides that hitch behind a loading screen.

## What "precompiled" can mean, and what applies

| Meaning | On Vulkan/Android | Verdict |
|---|---|---|
| Shader baker (export option) | Stores vendor-neutral SPIR-V. The phone driver still compiles it. No driver binaries, so it cannot be "refused" by one GPU. | Not the cause. It makes the ubershader pipelines start sooner, so it can bring a driver bug forward. |
| Ubershaders (ahead-of-time general variants) | Heavy for Adreno's compiler. See the sources below. | **Handled here.** |
| Vulkan pipeline cache (`user://vulkan/pipelines.*.cache`) | Checked against vendor, device, driver version, UUID and a hash before use. | No known Adreno bug found; left as it is. |
| Compatibility renderer program binaries (`glProgramBinary`) | A failed load recompiles from source. | No known Adreno bug found; left as it is. |

## What we found (sources)

* Upstream PR [#119639](https://github.com/godotengine/godot/pull/119639), merged: on Adreno 650 devices (Galaxy S20, Tab S7) with compiler `EV031.32.02.xx` the driver's shader compiler crashes (`libllvm-glnext.so`) while building an ubershader pipeline. Upstream turns ubershaders off for that compiler version only. The author calls the affected range unknown.
* The Vulkan driver in this repository already says that Adreno 660 fails ubershader pipelines with `VK_ERROR_UNKNOWN` ("expected to happen on this device with ubershaders"), and has a workaround for a crash on 6xx when compute follows draw (fixed in driver 512.503.0).
* Unity's issue tracker has "Adreno 619 and below produces visual artifacts and the app crashes" for Vulkan (page text not readable for us, only the title).
* Godot issue [#82525](https://github.com/godotengine/godot/issues/82525): a Snapdragon 720G (Adreno 618) crashed or showed black 3D with Vulkan Mobile in Godot 4.1.1. Fixed by 4.2 beta, before ubershaders existed, so it is a different problem.
* Godot issue [#126534](https://github.com/godotengine/godot/issues/126534) (open): Forward+ on Adreno 660 uses about 45 MB of driver memory per pipeline. Not an ubershader issue, and Forward+ is not what an A52 runs.

**What is not known.** We found no report that names Adreno 618 or 619 with ubershaders, and we have no such phone. The rule below for the whole 6xx family is derived from the 650/660 reports and from the fact that one compiler family builds all of them. It is not confirmed on a 618/619.

## What costs the time when a 3D scene appears (Mobile renderer)

1. **Shader code to SPIR-V** for every new material, on worker threads of the phone's CPU. Each material has ten variants in Mobile (five passes, each as normal and as ubershader), so this work is doubled by ubershaders. The shader baker moves it to the export.
2. **Pipelines.** For every surface the engine builds an ubershader pipeline (the draw waits for it) and the specialised pipeline (in the background). The driver's compiler does this work, and on Adreno 6xx it is slow.
3. **Waiting.** The Mobile renderer has no asynchronous mode (Hide/Placeholder exist only in Forward+ and Compatibility), so the render thread waits for the first of these, and the game looks frozen.
4. Not measured: texture loading and the pipeline cache. The cache is saved in `user://vulkan/` and accepted again at the next start only with the same GPU and driver, so the **second start is faster** (the first start after a driver update is not). In the cloud test the second start with the cache was 22 % faster than the first one without ubershaders.

### Measured in the cloud (not on a phone)

Test: Mobile renderer on lavapipe (software Vulkan, 4 CPU cores), 12 new spatial materials, a sun and an omni light with shadows, empty shader and pipeline caches. Time until the scene is drawn the first time (longest frame):

| | Ubershaders **on** | Ubershaders **off** |
| --- | --- | --- |
| Longest frame | 35.6 s | 8.0 s |
| SPIR-V variants compiled | 349 (17.4 s CPU) | 254 (10.0 s CPU) |
| Pipelines built | 39 | 24 |

Off is the smaller and faster column: 95 variants and 15 pipelines fewer (the ubershader ones), and the whole scene appeared 4.5 times sooner.

### The price: hitches later in the game

Without ubershaders, a combination of material and scene state that the engine has not seen has to wait for its specialised pipeline. With ubershaders the generic pipeline is used meanwhile. Same test, scene settled after 45 s, then one change every 12 s. Longest frame after each change:

| Change during play | Ubershaders on | Ubershaders off |
| --- | --- | --- |
| New spot light with shadow (16 materials in view) | 0.55 s | 7.0 s |
| Fog switched on | 0.6 s | 7.8 s |
| 4 new materials | 10.3 s | 2.9 s |
| Glow and SSAO switched on | 41.2 s | 10.2 s |

So off is much worse when the whole scene changes state (a light, fog) and better for new materials and new screen effects. On lavapipe, as before; the sizes on Adreno are not known. A level that has its lights, fog and effects from the start is covered by the warm-up screen (`ShaderWarmup` draws a copy of the scene with them). Without a warm-up, expect a hitch the first time a light or fog changes. The A52 test (below) repeats these four changes.

lavapipe is not Adreno: its compiler (LLVM) is slow on ubershaders in particular, so the factors on a phone will differ. The counts (variants and pipelines) do not depend on the GPU. The numbers need to be repeated on the A52, see the test list.

## What GodotN does

The setting `rendering/rendering_device/driver_quirks/ubershaders` has four values:

| Value | Used by | Behaviour |
| --- | --- | --- |
| **Upstream** (0) | Existing projects (no key) | Godot's own rule: ubershaders off for the Adreno compiler version `EV031.32.02.xx` only. Plus the safety nets below. |
| **On** (1) | Tests | Never turned off, no safety nets. |
| **Off** (2) | Developers who want it everywhere | Always off, no safety nets. |
| **Auto** (3) | New Forward+ and Mobile projects | As Upstream, and also off on every Qualcomm GPU whose name says Adreno 600 to 699 (Adreno 7xx and older, Mali, PowerVR, desktop GPUs and Mesa's open Turnip driver are not touched). |

Safety nets (Upstream and Auto):

1. **By failures.** If 8 ubershader pipelines fail to build on any GPU, they are turned off for the rest of the run and remembered for later runs.
2. **After dying during a build (Qualcomm only).** While an ubershader pipeline is being built, a small marker file `user://godot_noa_ubershader_guard` exists. Android ends background apps and players close a game that loads slowly, so one dead run proves nothing: ubershaders are turned off only after **three starts in a row** found the marker. A run whose builds finish resets the count to zero. Where Auto already builds no ubershaders (Adreno 6xx) this does nothing; it is for other Qualcomm GPUs (5xx, 7xx) that nobody has reported yet. `driver_quirks/crash_guard` (default on) switches it off.
3. **Fewer variants.** Whenever ubershaders are off, their shader variants are not compiled at all (they are never asked for). That is 95 of 349 variants in the test above.

The remembered state lives in `user://godot_noa_gpu_quirks.cfg`, per GPU, driver **and engine build** (an update tries again), and a "broken" verdict lapses after **14 days**, so a wrong verdict never lasts for good. Delete the file, or set the setting to On, to try again. The same file takes a player-side override of the project setting, which also lets a tester switch modes without a new build:

```
[override]
ubershaders=2
```

(0 Upstream, 1 On, 2 Off, 3 Auto.) The safety-net lines of a test project need the project to be in Upstream or Auto. The game prints a line at start (`GodotN: ubershaders are off on ...`) so the state is visible in `adb logcat`.

## Recommended order for the rest

1. This change (new projects only, the setting for old ones), and a measurement on a real phone when one is at hand (test list below).
2. **Shader warm-up behind a loading screen** (`ShaderWarmupScreen`, exists). It moves the whole cost out of the running game. It is a scene the developer adds, not a default.
3. **Shader baker for Android exports** (existing export option, off by default). It removes step 1 above from the phone. Not made a default: it was never tested on a phone by us, and upstream has an open report of a crash at the boot splash on a Galaxy A53 (Mali) with the baker ([#127025](https://github.com/godotengine/godot/issues/127025), title only read). Try it on the A52 as part of the test.
4. **Asynchronous modes (Hide/Placeholder) for the Mobile renderer.** This is the only way to stop the frozen look without a loading screen, but it does not make the total faster. It is a port of the Forward+ code (`render_forward_clustered.cpp`, about 300 lines of instance state plus `is_ready()` on the Mobile shader data, then tests) and needs its own pull request. Do it after step 1 shows how long the scene still takes on the phone.

Not done: the Forward+ renderer does not read the switch (it has no use on these phones), and the Compatibility renderer has no ubershaders.

## Test list for a real Galaxy A52

Use a debug APK of any 3D project with the Mobile renderer.

1. `adb logcat | grep -i godot`. Use a project in Auto mode. Look for `GodotN: ubershaders are off on "Adreno (TM) 61x"`. If it is missing the name did not match: send the GPU name from the log.
2. Open a 3D scene with several materials. Expected: it draws, with at most a short hitch on first use of a material.
3. Set `driver_quirks/ubershaders` to **On** (or put `[override]` `ubershaders=1` into `user://godot_noa_gpu_quirks.cfg`), run again. If the old problem returns, the cause was the ubershaders and this change is the fix. If not, the cause is elsewhere: send the first error line from logcat.
4. Restart the Auto build twice: the second start must not print the "earlier run failed" line unless something failed.
5. With the shader baker on, repeat step 2.
6. Time from tapping "start" to the first drawn 3D frame, three times: Auto, On, and Auto again (the second Auto start uses the saved pipeline cache). Send the three numbers.
