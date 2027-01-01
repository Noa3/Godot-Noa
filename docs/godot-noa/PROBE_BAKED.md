# Baked reflection probes

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 2b.

## What it does

Godot captures a reflection probe when the scene loads (six faces of the scene, then a roughness filter over several frames). Unity can bake a probe in the editor and ship the result as a file. GodotN now can, too:

* New update mode **Baked** (`ReflectionProbe.UPDATE_BAKED`, `RenderingServer.REFLECTION_PROBE_UPDATE_BAKED`). Existing probes keep Once or Always; nothing changes until you pick Baked.
* New resource `ReflectionProbeData` (property `baked_data`). It holds the levels of the probe's reflection atlas layer **after** the roughness filter, one `Image` per level and per reflection atlas size (a bake covers the desktop size and the mobile override, see below), so nothing is captured or filtered when the scene loads. The renderer decodes the images and writes them into the atlas layer (`texture_update`), and the probe is ready in its first frame.
* Editor: select a reflection probe and press **Bake Reflection Probe** in the 3D toolbar (next to it: the compression and a status text). The data is saved as `<scene>.<probe name>_reflection.res` next to the scene, so the scene file stays small and the export ships the file. The mode is set to Baked.
* Script: `ReflectionProbe.bake(compression)` (async, signal `bake_finished`), `is_baked_data_outdated()`. The bake uses the normal capture and filter of the renderer, so what you see is what was baked.

## Formats

Levels are stored as HDR images. The compression is chosen at bake time (`ReflectionProbeData.Compression`), and `recompress()` converts later:

| Format | Bytes per pixel | File size (atlas 256, 8 levels, 768 px) | CPU decode at load (software timing) | Picture difference to the capture |
|---|---|---|---|---|
| None (RGBH) | 6 | 4.72 MB | about 0 | none (identical) |
| BC6H (default) | 1 | 789 KB | 7 ms | under 1 % (0.871 → 0.863, 1.000 → 0.991) |
| ASTC HDR 6x6 | about 0.45 | 352 KB | 51 ms | about 7 % on the rough sphere (0.871 → 0.930) |

The atlas in video memory does not change (it is the same RGBA16F array), so the file is the only thing that is smaller. The renderer decodes on the CPU, so every platform can read every format; "per platform" means that you can bake with ASTC for a phone project. Levels that are not a multiple of 6 use BC6H with ASTC (the ASTC encoder would resize them); that is every level of the 128 atlas.

## What it saves at load

Cloud test (`tests/probe_baked`, software Vulkan, small room, so the absolute numbers are only an indication; a real level has many more draw calls in the six faces):

| | Extra frame time over 14 frames | Longest frame |
|---|---|---|
| Capture + filter (Once) | +69 ms | 63 ms |
| Load baked, BC6H | +6 ms | 28 ms |
| Load baked, none | about 0 | 21 ms (steady frame: 19 ms) |
| Load baked, ASTC | +49 ms | 76 ms |

A capture costs in the first frame: the scene's draw calls, six times, plus one filter step per frame after that. A baked probe costs the decode and one upload of 6.3 MB. Baking takes about half a second here.

What it adds to the file size: with the default settings a bake holds two variants, atlas 256 for desktop and atlas 128 for phones: **1.14 MB per probe with BC6H** (0.79 MB + 0.35 MB; with ASTC 0.70 MB, because the 128 variant falls back to BC6H; uncompressed 6.8 MB). A project that uses one size for all platforms stores one variant (0.79 MB). The size of a variant scales with the atlas size squared.

## Things that are stored with the bake

* The **local light reference** of `match_local_light` (item 1): the ambient light around the probe measured at bake time, so a loaded probe dims its reflection in dark corners exactly like a captured one. Test: sphere with ambient occlusion 0.1, captured 0.102, baked and loaded in a new process 0.102 (reference 0.2826 stored). It is 0 when the setting was off at bake time; bake again after turning the setting on.
* The exposure of the capture (`exposure_normalization`), so the camera exposure of the running game corrects as before.
* The atlas size and the number of levels, plus a hash of the probe settings and of the scene content near the probe.

## Out-of-date hint

The editor compares the hashes of the bake with the scene and shows, in the toolbar and as a warning icon on the node, **"Baked data is out of date. Bake again."**. It notices a probe that was moved or resized, changed cull mask, interior, shadows, origin offset, max distance; and any mesh or light touching the probe's box that was moved, rotated, scaled, added, removed or hidden (lights: also energy, color, shadow). It does **not** notice changed materials, textures, environment or sky. Press Bake after those.

## Limits and fallbacks

* **Forward+ and Mobile can bake and load.** Mobile renders probes into a 10 bit buffer; a bake from either renderer loads in both (the levels are converted: HDR above 1 is clamped on Mobile). Compatibility cannot load baked data (no such atlas upload yet): a Baked probe captures itself once like Once, with no error. Baking in the editor needs Forward+ or Mobile.
* **One variant per atlas size.** `rendering/reflections/reflection_atlas/reflection_size` defaults to 256 and its override `.mobile` (phones and tablets) to 128. A bake captures the probe at both sizes (the editor resizes its reflection atlas for the second capture and sets it back, so every probe of the open scene captures again for a moment) and stores both in the file; the running game picks the variant that fits its atlas. If the project uses another size that has no variant (for example 64), the probe shows a warning once and captures itself; bake again after changing the settings. Measured (Mobile renderer, atlas 128, 256 + 128 bake, green ceiling): the red reflection of the file is shown with no capture; on Forward+ with atlas 128 too.
* `UPDATE_ALWAYS` probes cannot be baked (they use another atlas layout with 7 levels).
* Without data (or when it does not fit) a Baked probe behaves like Once.
* The bake reads the atlas layer back once (a stall of the renderer), which is fine in the editor; do not bake every frame in a game.
* Not measured: GPU cost on a real graphics card, and a scene with many draw calls.

## Checking

`tests/probe_baked` (`--mode=capture|bake|load`, `--comp=0|1|2`, `--green`, `--ao`, `--file=`, `--out`; see the comment at the top of `main.gd`). Bake, then load in a new process with a green ceiling: a red reflection proves that the file is shown and nothing was captured. `tests/probe_baked_editor` runs the editor, builds a scene, selects the probe, presses the button and checks file, mode and hint (`EDITORBAKE` lines). Quitting that editor prints leak reports (RIDs of the probe, meshes, material, "Leaked instance dependency"); they are the same when the button is never pressed, so they come from the test plugin quitting the editor while a scene with a probe is open, not from the bake code. A missing bake file in `--mode=load` is reported once ("could not load") and the test frees its probe; it does not leak.

Results in the cloud (software Vulkan): Forward+ bake and load: red ceiling 1.000 captured, 0.991 BC6H, identical uncompressed; loaded with a green ceiling: still red. Mobile: same. A Forward+ file loads in Mobile. Compatibility: falls back to the capture (green). Atlas size 64 (no variant): warning and capture; atlas 128 with the two-variant file: loaded in Forward+ and Mobile, no capture. Editor: button found, bake 786 KB, file written, hint "out of date" after the probe moved.
