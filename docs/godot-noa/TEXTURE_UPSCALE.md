# Texture upscaling (module `texture_upscale`)

`TextureUpscaler` is a node that enlarges textures while a game loads, so that a game can ship smaller textures.
It is off unless a scene contains the node; a project that never uses it gets it left out of slim export templates.

## What it does

```gdscript
var up = TextureUpscaler.new()
add_child(up)
up.progress_changed.connect(func(p, status): $ProgressBar.value = p * 100.0)
up.start(["res://textures/wall.png", "res://textures/floor.png"])
await up.finished
$Wall.material_override.albedo_texture = up.get_result("res://textures/wall.png")
```

Put it next to `ShaderWarmupScreen` in the loading screen: both report progress and both can be awaited.

- **Method:** the built-in method is a filter: Lanczos, an optional unsharp mask and optional fine grain whose size
  follows the texture's own finest detail. It needs no extra file and no model.
  - **CPU** (always there, the fallback): worker threads, 1024 x 1024 result in about 0.1 s (filter) to 0.35 s (with
    sharpening and grain) per thread.
  - **Graphics card** (`use_gpu`, default on, colour images with 3 or 4 channels): the same filter as compute shaders
    (`upscale_gpu.glsl`) on a rendering device of its own, created and used by one thread of its own, so the game's
    rendering is not touched and the CPU is free. Needs a rendering device (Vulkan, Metal, D3D12); with the
    Compatibility renderer it still works where the driver can create one, and falls back to the CPU otherwise.
    The result is read back, so the cache, mipmaps and compression work as for the CPU.
    GPU and CPU results differ by 0.1 to 0.2 levels on average and 2 levels at most (rounding), tested on a software
    Vulkan device. Speed on a real card is not measured yet.
- **Seamless:** with `tileable` (default) the edges wrap around, so a tiling texture stays seamless.
- **Exported smaller:** a texture that was exported at a lower resolution (export option "Lower Texture Resolution",
  `docs/godot-noa/TEXTURE_SCALE.md`) still reports its original size. With `restore_original_size` (default) the node
  uses the whole-number factor (2 to 8) that brings it back to that size instead of `scale`.
- **Kinds:** `KIND_COLOR` gets sharpening and grain. `KIND_DATA` (roughness, metallic, masks) and `KIND_NORMAL` get the plain
  filter; normals are made unit length again.
- **Memory:** the result has mipmaps and is compressed, so it needs a quarter (BC1) to a half (BC3, BC5) of what an
  uncompressed texture needs. How, in this order:
  - **On the graphics card, as the last compute step** (`compress`, desktop cards that read S3TC/BC): the shader
    `compress_gpu.glsl` builds the mipmaps and packs every level into BC1 (opaque colour and data, `FORMAT_DXT1`),
    BC3 (images with transparency, `FORMAT_DXT5`) or BC5 (normal maps, `FORMAT_RGTC_RG`). It is part of the module, so
    it works in exported games with the standard templates and needs neither `cvtt` nor Betsy. It is a fast encoder
    (principal colour axis per 4 x 4 block, nearest of 4 or 8 palette values), as good as the engine's own CPU encoder
    on the test texture (37.3 dB against 35.0 dB PSNR on lavapipe; not compared on photographs yet).
  - **On the CPU**, for phones and other cards: `Image.compress` with whatever this build has (`cvtt`, `etcpak` for
    ETC2, `astcenc` for ASTC). Betsy ships no ETC2 or ASTC shader, so these two stay on the CPU. Without a compressor
    the texture is stored uncompressed, which needs 4 times the memory of the original (`get_note(path)` says so).
  `get_result_bytes(path)` returns the memory a finished texture takes, for a budget.
- **Cache:** `user://texture_upscale_cache/`, key = SHA-256 of the pixels and all settings. The folder is cut below
  `cache_limit_mb` (default 512) after each run by deleting the oldest files.
- **Left alone, with a message through `texture_failed`:** pixel art and colour images with 256 colours or fewer, HDR images,
  results larger than `max_size` (default 4096).

## Not in this stage

- A neural model. `tools/godot-noa/upscale_compare/` compared the filter with two Real-ESRGAN models on 9 CC0 photo
  textures (512 to 1024, Noa's PC, results in the project files under `upscaling/foto-test/`). Means PSNR / SSIM:
  Lanczos 31.04 / 0.809, Lanczos + sharpen 30.68 / 0.824, x4plus 27.65 / 0.704, animevideov3-x2 29.65 / 0.767. The big
  model invents structure (denim turned into a building front), so no model is shipped. The interface stays open for one.
- Compression on the GPU for ETC2 and ASTC (phones). Only the three desktop formats are encoded on the card; on a
  phone the CPU compressors of the build are used, and exported games without one keep the result uncompressed.

## Upscaling in the background by camera distance (`TextureUpscaleQueue`)

Add the node to a 3D scene (it looks at the meshes of its parent, or at `scan_root`) and it keeps close-up textures sharp:

- Four times a second it walks the scene and, for every `BaseMaterial3D` texture (albedo, emission, normal, metallic,
  roughness, ambient occlusion) of a visible mesh in the camera's view, works out how many screen pixels one texel
  covers: pixels per world unit at the nearest point of the mesh's box, divided by texels per world unit (texture size
  times `uv1_scale`, over the mesh's longest side; triplanar textures repeat every unit). Orthogonal cameras work too.
- From 1.25 (`upscale_threshold`) the 2x version is made, from 2.5 the 4x version (`max_scale`). It is made by the
  `TextureUpscaler` the node owns (`get_upscaler()`), one texture at a time, the one blown up the most first, and put into
  the material when it is ready. Colour maps get the sharpening, normal maps are renormalised, data maps get the plain filter.
- When the camera moves away (below three quarters of what it took to get the version) and `release_delay` seconds have
  passed, the original goes back into the material and the enlarged copy is freed.
- **Memory.** The enlarged copies are a consumer of the shared memory budget (`MEMORY_BUDGET.md`, VRAM pool, name
  "texture upscale queue"). Which limit applies, in this order:
  1. `memory_budget_mb` of the node, if set (its own cap, nothing else is asked).
  2. The shared budget `godot_noa/memory/budget/vram_mb`, if set: the queue may use what the other consumers leave of
     half the budget (every consumer is guaranteed that half; texture streaming gets the rest).
  3. Otherwise `rendering/textures/streaming/memory_budget_mb` (512 if there is none).
  If a new copy does not fit, copies of textures that are blown up less than three quarters as much make room; otherwise it
  is not made and tried again a little later. When the registry finds the VRAM pool over budget it asks the queue at level
  `QUALITY` only, so only with `godot_noa/memory/budget/allow_quality_loss`: the copies that are blown up least go first,
  the originals come back into the materials, and the queue does not make them again for ten seconds. The queue reports
  when an enlarged texture was last still needed, so a consumer that was used longer ago is asked first.
- Large results are calculated on the graphics card in bands of about half a megapixel, each a short job with a pause
  (`TextureUpscaler.gpu_background`, which the queue switches on), so a 2048 x 2048 result does not hold up a frame. It
  costs some total time (a 600 -> 1200 texture: 0.4 s on a software Vulkan device).
- Only textures from files (`res://`, `user://`) are handled; generated textures, atlas textures and other material
  types are left alone. Textures that fail (pixel art, HDR, larger than `max_size`) are not tried again. The node does
  nothing in the editor. Removing the node puts every original back.

Textures exported smaller (`TEXTURE_SCALE.md`) are measured by the pixels that are really stored, read from the header
of the imported file (they report their original size), so a half-size texture is made sharp again as soon as the camera
comes close, which is the point of shipping it small. The 2x or 4x result is made from the stored pixels; it is as large as
the original or larger, with the filter's sharpness but not the original's detail.

Not done: no special handling of meshes with several UV scales or textures that
tile far more than `uv1_scale` says. The scan walks the whole tree: for scenes with many thousands of meshes raise
`scan_interval`.

## Compatibility renderer

The filter runs on a local `RenderingDevice` made with the Vulkan (or Metal) driver, next to OpenGL. This is on purpose:
the Compatibility renderer has no compute shaders of its own, but the card usually has Vulkan too. Where the local device
cannot be created (no Vulkan, the card is out of memory, `--headless`), `is_gpu_available()` is `false` and the CPU
filter is used without anything else changing; the same happens with `use_gpu = false`. Both are tested.

## Editor tool: Upscale Textures

In the editor (not in exported games), select picture files in the FileSystem dock and choose **Upscale Textures...** from
the right-click menu, or from **Project > Tools** (it uses the files selected in the dock). The dialog asks for the factor
(2x, 4x, 8x), what the pictures are (colour, data map, normal map), the filter (smooth only, sharpen, sharpen and fine
grain) and whether the edges must wrap around (seamless). The results are saved as `name_x2.png` next to the originals
(`name_x2_2.png` if that exists): nothing is overwritten, and the originals and their import settings are not touched.
A message says when the files are ready and lists the ones that could not be done (pixel art, HDR, a file that is
not a picture), and the FileSystem dock rescans.

- It works from the picture file itself (`TextureUpscaler.load_source_files`), not from the imported copy, which may
  have been compressed with loss.
- The same core and filters as in the game (`TextureUpscaleBatch`, editor builds only; the graphics card is used when there
  is one, the CPU otherwise). The class can be used from an editor script: `start(paths)`, `await finished`,
  `get_output_path(path)`, `get_error(path)`.
- Nothing of it is in an exported game, and without this module nothing in the editor changes either.

Tested: the batch class (`test_batch.tscn`, 11 checks: output names, 2x/4x sizes, no mipmaps, original unchanged, no overwriting, errors, empty list), and the real editor window under a virtual X server with real mouse clicks (xdotool): the entry in the FileSystem context menu of a png opens the dialog, Project > Tools > Upscale Textures... opens it too (with nothing selected it says to select pictures first), "Upscale" writes `name_x2.png`, and the finished message appears. Not tested: several files at once in the dock, a real graphics card (software Vulkan only).

## Quitting in the middle of the work

The module's rendering device lives on its own thread and is freed there, with all its shaders and the sampler, when the
module shuts down (`free_device()`), the same way Betsy does it; a device that is still alive when the program ends has
crashed NVIDIA's driver in another package. Jobs that are already queued finish first. Jobs that come after the shutdown
began (a worker thread of a `TextureUpscaler` that is still running) are refused at once, so they use the CPU or give up
instead of waiting for a thread that is gone. `test_quit.tscn` quits in the middle of an upscale, once with a
`TextureUpscaler` and once with a `TextureUpscaleQueue` (`-- upscaler` or `-- queue`, with a display and
`--rendering-driver vulkan`); the exit code must be 0 within a few seconds. Passed on a software Vulkan device; the NVIDIA
crash itself could not be reproduced here.

## Tests

`modules/texture_upscale/tests/project`. Run `godot --headless --path modules/texture_upscale/tests/project` for the 37
CPU checks, and with a display and `--rendering-driver vulkan` for 26 more that compare the graphics card with the CPU
and check the compressed results (BC1/BC3/BC5 format, mip count and data size, PSNR against the CPU encoder, alpha)
(63 in all). `test_batch.tscn` checks the editor tool's core (editor build only). `test_queue.tscn` (`godot --headless --path modules/texture_upscale/tests/project res://test_queue.tscn`)
checks the queue: far, behind the camera, 2x, 4x, restore, memory freed, a result that does not fit the budget, the
shared memory budget (no quality loss allowed: nothing taken; allowed: the enlarged texture is taken back),
a texture exported smaller (needs `make_fixture.gd` and `godot --headless --import` first, see the script; skipped
otherwise), removing the node. They cover the filter, seamless wrap, normal maps, alpha and greyscale, pixel-art refusal, the awaitable run,
cache hit and miss, `max_size`, cancel, an empty list, pruning, freeing a running node and textures exported smaller.
Run on a software Vulkan device (lavapipe) and the dummy display driver; not run on a real graphics card or in an
exported game.
